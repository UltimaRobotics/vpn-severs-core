#include "ikev2_manager.h"
#include <iostream>
#include <fstream>
#include <sstream>
#include <filesystem>
#include <cstdlib>
#include <ctime>
#include <algorithm>
#include <regex>
#include <unistd.h>
#include <sys/stat.h>

#include "colors.h"


IKEv2Manager::IKEv2Manager(const std::string& base_directory) : base_dir(base_directory) {
    // Constructor
}

bool IKEv2Manager::file_exists(const std::string& path) {
    return std::filesystem::exists(path) && std::filesystem::is_regular_file(path);
}

bool IKEv2Manager::directory_exists(const std::string& path) {
    return std::filesystem::exists(path) && std::filesystem::is_directory(path);
}

std::string IKEv2Manager::read_file(const std::string& path) {
    std::ifstream file(path);
    if (!file.is_open()) {
        return "";
    }
    std::stringstream buffer;
    buffer << file.rdbuf();
    return buffer.str();
}

bool IKEv2Manager::write_file(const std::string& path, const std::string& content) {
    std::ofstream file(path);
    if (!file.is_open()) {
        return false;
    }
    file << content;
    return file.good();
}

std::vector<std::string> IKEv2Manager::split_string(const std::string& str, char delimiter) {
    std::vector<std::string> tokens;
    std::stringstream ss(str);
    std::string token;
    while (std::getline(ss, token, delimiter)) {
        if (!token.empty()) {
            tokens.push_back(token);
        }
    }
    return tokens;
}

std::string IKEv2Manager::execute_command(const std::string& command) {
    FILE* pipe = popen(command.c_str(), "r");
    if (!pipe) {
        return "";
    }
    char buffer[128];
    std::string result;
    while (fgets(buffer, sizeof(buffer), pipe) != nullptr) {
        result += buffer;
    }
    pclose(pipe);
    return result;
}

std::string IKEv2Manager::get_current_timestamp() {
    time_t now = time(0);
    char* dt = ctime(&now);
    std::string timestamp(dt);
    timestamp.pop_back(); // Remove newline
    return timestamp;
}

void IKEv2Manager::print_colored(const std::string& message, const std::string& color) {
    std::cout << color << message << COLOR_RESET << std::endl;
}

std::map<std::string, std::string> IKEv2Manager::parse_config_file(const std::string& config_path) {
    std::map<std::string, std::string> config;
    std::ifstream file(config_path);
    std::string line;
    while (std::getline(file, line)) {
        if (line.empty() || line[0] == '#') continue;
        size_t pos = line.find('=');
        if (pos != std::string::npos) {
            std::string key = line.substr(0, pos);
            std::string value = line.substr(pos + 1);
            config[key] = value;
        }
    }
    return config;
}

bool IKEv2Manager::is_containerized_environment() {
    return file_exists("/.dockerenv") || 
           execute_command("grep -q container /proc/1/cgroup 2>/dev/null").find("container") != std::string::npos;
}

bool IKEv2Manager::check_root_privileges() {
    return getuid() == 0;
}

bool IKEv2Manager::check_system_requirements() {
    if (!file_exists("/proc/net/pfkey")) {
        print_colored("IPSec kernel support not available. This is expected in containerized environments.", COLOR_YELLOW);
        print_colored("Configuration files will be generated, but the server may not start properly without IPSec support.", COLOR_YELLOW);
        return true;
    }
    return true;
}

bool IKEv2Manager::install_packages() {
    print_colored("Installing strongSwan IKEv2 packages...", COLOR_BLUE);

    if (system("apt update") != 0) {
        print_colored("Failed to update package repositories", COLOR_RED);
        return false;
    }

    std::string install_cmd = "DEBIAN_FRONTEND=noninteractive apt install -y "
                             "strongswan strongswan-pki strongswan-swanctl "
                             "strongswan-starter charon-systemd "
                             "openssl ca-certificates "
                             "iptables iptables-persistent netfilter-persistent "
                             "curl wget gnupg lsb-release "
                             "iproute2 net-tools";

    if (system(install_cmd.c_str()) != 0) {
        print_colored("Failed to install required packages", COLOR_RED);
        return false;
    }

    if (!is_containerized_environment()) {
        system("modprobe af_key 2>/dev/null || echo 'af_key module load failed - expected in containers'");
        system("modprobe esp4 2>/dev/null || echo 'esp4 module load failed - expected in containers'");
        system("modprobe ah4 2>/dev/null || echo 'ah4 module load failed - expected in containers'");

        system("mkdir -p /etc/modules-load.d");
        write_file("/etc/modules-load.d/ikev2.conf", "af_key\nesp4\nah4\n");
    } else {
        print_colored("Skipping kernel module loading in containerized environment", COLOR_YELLOW);
    }

    print_colored("strongSwan packages installed successfully", COLOR_GREEN);
    return true;
}

bool IKEv2Manager::create_server_structure(const IKEv2ServerConfig& config) {
    print_colored("Creating IKEv2 server directory structure...", COLOR_BLUE);

    std::string server_dir = base_dir + "/" + config.server_id;

    std::filesystem::create_directories(server_dir + "/config");
    std::filesystem::create_directories(server_dir + "/certs");
    std::filesystem::create_directories(server_dir + "/clients");
    std::filesystem::create_directories(server_dir + "/logs");
    std::filesystem::create_directories(server_dir + "/pki");

    chmod(server_dir.c_str(), 0700);
    chmod((server_dir + "/certs").c_str(), 0700);
    chmod((server_dir + "/clients").c_str(), 0700);
    chmod((server_dir + "/pki").c_str(), 0700);

    std::stringstream config_content;
    config_content << "SERVER_ID=" << config.server_id << "\n";
    config_content << "SERVER_IP=" << config.server_ip << "\n";
    config_content << "CLIENT_NET=" << config.client_net << "\n";
    config_content << "DNS_SERVER1=" << config.dns_server1 << "\n";
    config_content << "DNS_SERVER2=" << config.dns_server2 << "\n";
    config_content << "AUTH_METHOD=" << config.auth_method << "\n";
    config_content << "AUTO_START=" << (config.auto_start ? "true" : "false") << "\n";
    config_content << "ENABLE_MANAGEMENT=" << (config.enable_management ? "true" : "false") << "\n";

    write_file(server_dir + "/config.conf", config_content.str());

    print_colored("Server structure created", COLOR_GREEN);
    return true;
}

bool IKEv2Manager::initialize_pki(const std::string& server_id) {
    print_colored("Initializing PKI for IKEv2 server '" + server_id + "'...", COLOR_BLUE);

    std::string pki_dir = base_dir + "/" + server_id + "/pki";
    std::string cert_dir = base_dir + "/" + server_id + "/certs";

    std::string old_cwd = std::filesystem::current_path();
    std::filesystem::current_path(pki_dir);

    // Generate CA private key
    if (system("pki --gen --type rsa --size 4096 --outform pem > ca-key.pem") != 0) {
        std::filesystem::current_path(old_cwd);
        return false;
    }

    // Generate CA certificate
    std::string ca_cmd = "pki --self --ca --lifetime 3650 --in ca-key.pem --type rsa "
                        "--dn \"CN=" + server_id + "-CA\" --outform pem > ca-cert.pem";
    if (system(ca_cmd.c_str()) != 0) {
        std::filesystem::current_path(old_cwd);
        return false;
    }

    // Generate server private key
    if (system("pki --gen --type rsa --size 2048 --outform pem > server-key.pem") != 0) {
        std::filesystem::current_path(old_cwd);
        return false;
    }

    std::filesystem::current_path(old_cwd);

    if (!generate_server_certificate(server_id)) {
        return false;
    }

    // Copy certificates to certs directory
    system(("cp " + pki_dir + "/ca-cert.pem " + cert_dir + "/ca-cert.pem").c_str());
    system(("cp " + pki_dir + "/server-cert.pem " + cert_dir + "/server-cert.pem").c_str());
    system(("cp " + pki_dir + "/server-key.pem " + cert_dir + "/server-key.pem").c_str());

    // Set permissions
    chmod((cert_dir + "/server-key.pem").c_str(), 0600);
    chmod((pki_dir + "/ca-key.pem").c_str(), 0600);
    chmod((pki_dir + "/server-key.pem").c_str(), 0600);

    print_colored("PKI initialized successfully", COLOR_GREEN);
    return true;
}

bool IKEv2Manager::generate_server_certificate(const std::string& server_id) {
    std::string pki_dir = base_dir + "/" + server_id + "/pki";
    std::string server_config_file = base_dir + "/" + server_id + "/config.conf";
    auto config = parse_config_file(server_config_file);
    std::string server_ip = config["SERVER_IP"];

    std::string old_cwd = std::filesystem::current_path();
    std::filesystem::current_path(pki_dir);

    // Generate server certificate
    std::string cert_cmd = "pki --pub --in server-key.pem --type rsa | "
                          "pki --issue --lifetime 1825 --cacert ca-cert.pem --cakey ca-key.pem "
                          "--dn \"CN=" + server_ip + "\" --san " + server_ip + " "
                          "--flag serverAuth --flag ikeIntermediate --outform pem > server-cert.pem";

    int result = system(cert_cmd.c_str());
    std::filesystem::current_path(old_cwd);

    return result == 0;
}

bool IKEv2Manager::create_server_config(const IKEv2ServerConfig& config) {
    print_colored("Creating strongSwan server configuration...", COLOR_BLUE);

    std::string config_dir = base_dir + "/" + config.server_id + "/config";
    std::string cert_dir = base_dir + "/" + config.server_id + "/certs";

    // Create strongswan.conf
    std::stringstream strongswan_conf;
    strongswan_conf << "# strongSwan configuration for " << config.server_id << "\n";
    strongswan_conf << "charon {\n";
    strongswan_conf << "    load_modular = yes\n";
    strongswan_conf << "    plugins {\n";
    strongswan_conf << "        include strongswan.d/charon/*.conf\n";
    strongswan_conf << "    }\n";
    strongswan_conf << "    filelog {\n";
    strongswan_conf << "        " << base_dir << "/" << config.server_id << "/logs/charon.log {\n";
    strongswan_conf << "            time_format = %b %e %T\n";
    strongswan_conf << "            ike_name = yes\n";
    strongswan_conf << "            append = no\n";
    strongswan_conf << "            default = 1\n";
    strongswan_conf << "            flush_line = yes\n";
    strongswan_conf << "        }\n";
    strongswan_conf << "    }\n";
    strongswan_conf << "}\n";

    write_file(config_dir + "/strongswan.conf", strongswan_conf.str());

    // Create ipsec.conf
    std::stringstream ipsec_conf;
    ipsec_conf << "# IPSec configuration for " << config.server_id << "\n";
    ipsec_conf << "config setup\n";
    ipsec_conf << "    charondebug=\"ike 1, knl 1, cfg 0\"\n";
    ipsec_conf << "    uniqueids=no\n\n";
    ipsec_conf << "conn ikev2-vpn-" << config.server_id << "\n";
    ipsec_conf << "    auto=add\n";
    ipsec_conf << "    compress=no\n";
    ipsec_conf << "    type=tunnel\n";
    ipsec_conf << "    keyexchange=ikev2\n";
    ipsec_conf << "    fragmentation=yes\n";
    ipsec_conf << "    forceencaps=yes\n";
    ipsec_conf << "    dpdaction=clear\n";
    ipsec_conf << "    dpddelay=300s\n";
    ipsec_conf << "    rekey=no\n";
    ipsec_conf << "    left=" << config.server_ip << "\n";
    ipsec_conf << "    leftid=" << config.server_ip << "\n";
    ipsec_conf << "    leftcert=" << cert_dir << "/server-cert.pem\n";
    ipsec_conf << "    leftsendcert=always\n";
    ipsec_conf << "    leftsubnet=0.0.0.0/0\n";
    ipsec_conf << "    right=%any\n";
    ipsec_conf << "    rightid=%any\n";
    ipsec_conf << "    rightauth=eap-mschapv2\n";
    ipsec_conf << "    rightsourceip=" << config.client_net << "\n";
    ipsec_conf << "    rightdns=" << config.dns_server1 << "," << config.dns_server2 << "\n";
    ipsec_conf << "    rightsendcert=never\n";
    ipsec_conf << "    eap_identity=%identity\n";
    ipsec_conf << "    ike=aes256-sha1-modp1024,3des-sha1-modp1024!\n";
    ipsec_conf << "    esp=aes256-sha1,3des-sha1!\n";

    write_file(config_dir + "/ipsec.conf", ipsec_conf.str());

    // Create ipsec.secrets
    std::stringstream ipsec_secrets;
    ipsec_secrets << "# IPSec secrets for " << config.server_id << "\n";
    ipsec_secrets << ": RSA " << cert_dir << "/server-key.pem\n";

    write_file(config_dir + "/ipsec.secrets", ipsec_secrets.str());
    chmod((config_dir + "/ipsec.secrets").c_str(), 0600);

    print_colored("Server configuration created", COLOR_GREEN);
    return true;
}

bool IKEv2Manager::configure_firewall(const IKEv2ServerConfig& config) {
    print_colored("Configuring firewall for IKEv2...", COLOR_BLUE);

    if (is_containerized_environment()) {
        print_colored("Running in containerized environment - firewall rules may not apply", COLOR_YELLOW);
    }

    // Enable IP forwarding
    system("echo 1 > /proc/sys/net/ipv4/ip_forward 2>/dev/null || echo 'IP forwarding setup failed - expected in containers'");
    if (!file_exists("/etc/sysctl.conf") || read_file("/etc/sysctl.conf").find("net.ipv4.ip_forward=1") == std::string::npos) {
        system("echo 'net.ipv4.ip_forward=1' >> /etc/sysctl.conf 2>/dev/null || echo 'sysctl.conf update failed - expected in containers'");
    }

    // Get default interface
    std::string default_iface = execute_command("ip route | grep default | awk '{print $5}' | head -1");
    if (default_iface.empty()) {
        default_iface = "eth0";
    }
    default_iface.erase(default_iface.find_last_not_of(" \n\r\t") + 1);

    // IKEv2 firewall rules
    system("iptables -I INPUT -p udp --dport 500 -j ACCEPT");
    system("iptables -I INPUT -p udp --dport 4500 -j ACCEPT");
    system(("iptables -I FORWARD -s " + config.client_net + " -j ACCEPT").c_str());
    system(("iptables -I FORWARD -d " + config.client_net + " -j ACCEPT").c_str());
    system(("iptables -t nat -I POSTROUTING -s " + config.client_net + " -o " + default_iface + " -j MASQUERADE").c_str());

    // Save rules
    system("mkdir -p /etc/iptables");
    system("iptables-save > /etc/iptables/rules.v4");

    print_colored("Firewall configured", COLOR_GREEN);
    return true;
}

bool IKEv2Manager::create_management_scripts(const std::string& server_id) {
    std::string script_dir = base_dir + "/" + server_id;
    std::string config_dir = base_dir + "/" + server_id + "/config";

    // Create start script
    std::string start_script = "#!/bin/bash\n"
                               "SERVER_ID=\"" + server_id + "\"\n"
                               "CONFIG_DIR=\"" + config_dir + "\"\n"
                               "if pgrep -f \"ipsec.*" + server_id + "\" > /dev/null; then\n"
                               "    echo \"IKEv2 server '$SERVER_ID' is already running\"\n"
                               "    exit 1\n"
                               "fi\n"
                               "echo \"Starting IKEv2 server: $SERVER_ID\"\n"
                               "ipsec start --conf \"$CONFIG_DIR/strongswan.conf\"\n"
                               "sleep 2\n"
                               "ipsec reload --conf \"$CONFIG_DIR/ipsec.conf\"\n";

    write_file(script_dir + "/start.sh", start_script);
    chmod((script_dir + "/start.sh").c_str(), 0755);

    return true;
}

bool IKEv2Manager::create_systemd_service(const std::string& server_id) {
    std::string config_dir = base_dir + "/" + server_id + "/config";

    std::string service_content = "[Unit]\n"
                                  "Description=strongSwan IKEv2 VPN Server " + server_id + "\n"
                                  "After=network.target\n"
                                  "Wants=network.target\n\n"
                                  "[Service]\n"
                                  "Type=notify\n"
                                  "ExecStart=/usr/sbin/ipsec start --nofork --conf " + config_dir + "/strongswan.conf\n"
                                  "ExecStartPost=/usr/sbin/ipsec reload --conf " + config_dir + "/ipsec.conf\n"
                                  "ExecReload=/usr/sbin/ipsec reload\n"
                                  "ExecStop=/usr/sbin/ipsec stop\n"
                                  "Restart=on-failure\n"
                                  "RestartSec=5\n"
                                  "User=root\n"
                                  "Group=root\n\n"
                                  "[Install]\n"
                                  "WantedBy=multi-user.target\n";

    write_file("/etc/systemd/system/ikev2-server-" + server_id + ".service", service_content);

    system("systemctl daemon-reload");
    system(("systemctl enable ikev2-server-" + server_id + ".service").c_str());

    return true;
}

bool IKEv2Manager::validate_server_config(const IKEv2ServerConfig& config) {
    if (config.server_id.empty() || config.server_ip.empty() || config.client_net.empty()) {
        return false;
    }

    if (config.auth_method != "psk" && config.auth_method != "cert" && config.auth_method != "eap-mschapv2") {
        return false;
    }

    return true;
}

IKEv2ServerConfig IKEv2Manager::load_server_config_from_file(const std::string& config_file) {
    IKEv2ServerConfig config;

    if (!file_exists(config_file)) {
        return config;
    }

    auto config_map = parse_config_file(config_file);

    config.server_id = config_map.count("SERVER_ID") ? config_map["SERVER_ID"] : "";
    config.server_ip = config_map.count("SERVER_IP") ? config_map["SERVER_IP"] : "";
    config.client_net = config_map.count("CLIENT_NET") ? config_map["CLIENT_NET"] : "10.10.0.0/24";
    config.dns_server1 = config_map.count("DNS_SERVER1") ? config_map["DNS_SERVER1"] : "8.8.8.8";
    config.dns_server2 = config_map.count("DNS_SERVER2") ? config_map["DNS_SERVER2"] : "8.8.4.4";
    config.auth_method = config_map.count("AUTH_METHOD") ? config_map["AUTH_METHOD"] : "eap-mschapv2";
    config.auto_start = config_map.count("AUTO_START") ? (config_map["AUTO_START"] == "true") : true;
    config.enable_management = config_map.count("ENABLE_MANAGEMENT") ? (config_map["ENABLE_MANAGEMENT"] == "true") : true;

    return config;
}

bool IKEv2Manager::install_server(const IKEv2ServerConfig& config) {
    if (!check_root_privileges()) {
        print_colored("This operation requires root privileges", COLOR_RED);
        return false;
    }

    if (!check_system_requirements()) {
        return false;
    }

    if (!validate_server_config(config)) {
        print_colored("Invalid server configuration", COLOR_RED);
        return false;
    }

    if (server_exists(config.server_id)) {
        print_colored("Server '" + config.server_id + "' already exists", COLOR_RED);
        return false;
    }

    print_colored("Installing IKEv2 server '" + config.server_id + "'...", COLOR_GREEN);

    if (!install_packages()) return false;
    if (!create_server_structure(config)) return false;
    if (!initialize_pki(config.server_id)) return false;
    if (!create_server_config(config)) return false;
    if (!configure_firewall(config)) return false;
    if (!create_management_scripts(config.server_id)) return false;
    if (!create_systemd_service(config.server_id)) return false;

    // Auto-start server if configured
    if (config.auto_start) {
        print_colored("Auto-starting server...", COLOR_BLUE);
        start_server(config.server_id);
    }

    print_colored("IKEv2 server '" + config.server_id + "' installed successfully!", COLOR_GREEN);
    return true;
}

std::vector<IKEv2ServerInfo> IKEv2Manager::list_servers() {
    std::vector<IKEv2ServerInfo> servers;

    if (!directory_exists(base_dir)) {
        return servers;
    }

    for (const auto& entry : std::filesystem::directory_iterator(base_dir)) {
        if (entry.is_directory()) {
            std::string server_id = entry.path().filename().string();
            std::string config_file = base_dir + "/" + server_id + "/config.conf";

            if (file_exists(config_file)) {
                IKEv2ServerInfo server;
                auto config = parse_config_file(config_file);

                server.server_id = server_id;
                server.server_ip = config["SERVER_IP"];
                server.client_net = config.count("CLIENT_NET") ? config["CLIENT_NET"] : "10.10.0.0/24";
                server.auth_method = config.count("AUTH_METHOD") ? config["AUTH_METHOD"] : "eap-mschapv2";
                server.dns_server1 = config.count("DNS_SERVER1") ? config["DNS_SERVER1"] : "8.8.8.8";
                server.dns_server2 = config.count("DNS_SERVER2") ? config["DNS_SERVER2"] : "8.8.4.4";
                server.is_running = is_server_running(server_id);

                servers.push_back(server);
            }
        }
    }

    return servers;
}

bool IKEv2Manager::server_exists(const std::string& server_id) {
    std::string server_dir = base_dir + "/" + server_id;
    std::string config_file = server_dir + "/config.conf";
    return directory_exists(server_dir) && file_exists(config_file);
}

bool IKEv2Manager::is_server_running(const std::string& server_id) {
    std::string check_cmd = "systemctl is-active ikev2-server-" + server_id + " 2>/dev/null";
    std::string result = execute_command(check_cmd);
    return result.find("active") != std::string::npos;
}

bool IKEv2Manager::start_server(const std::string& server_id) {
    if (!server_exists(server_id)) {
        print_colored("Server '" + server_id + "' not found", COLOR_RED);
        return false;
    }

    if (is_server_running(server_id)) {
        print_colored("Server '" + server_id + "' is already running", COLOR_YELLOW);
        return true;
    }

    print_colored("Starting IKEv2 server '" + server_id + "'...", COLOR_BLUE);

    std::string start_cmd = "systemctl start ikev2-server-" + server_id;
    int result = system(start_cmd.c_str());

    if (result == 0) {
        sleep(3);
        if (is_server_running(server_id)) {
            print_colored("Server '" + server_id + "' started successfully", COLOR_GREEN);
            return true;
        }
    }

    print_colored("Failed to start server '" + server_id + "'", COLOR_RED);
    return false;
}

bool IKEv2Manager::stop_server(const std::string& server_id) {
    if (!server_exists(server_id)) {
        print_colored("Server '" + server_id + "' not found", COLOR_RED);
        return false;
    }

    print_colored("Stopping IKEv2 server '" + server_id + "'...", COLOR_BLUE);

    std::string stop_cmd = "systemctl stop ikev2-server-" + server_id;
    int result = system(stop_cmd.c_str());

    if (result == 0) {
        print_colored("Server '" + server_id + "' stopped successfully", COLOR_GREEN);
        return true;
    }

    print_colored("Failed to stop server '" + server_id + "'", COLOR_RED);
    return false;
}

bool IKEv2Manager::restart_server(const std::string& server_id) {
    if (!server_exists(server_id)) {
        print_colored("Server '" + server_id + "' not found", COLOR_RED);
        return false;
    }

    print_colored("Restarting IKEv2 server '" + server_id + "'...", COLOR_BLUE);

    std::string restart_cmd = "systemctl restart ikev2-server-" + server_id;
    int result = system(restart_cmd.c_str());

    if (result == 0) {
        sleep(3);
        if (is_server_running(server_id)) {
            print_colored("Server '" + server_id + "' restarted successfully", COLOR_GREEN);
            return true;
        }
    }

    print_colored("Failed to restart server '" + server_id + "'", COLOR_RED);
    return false;
}

// Implement remaining methods with similar structure...
// [Client management, monitoring, etc. methods would follow similar patterns]

bool IKEv2Manager::generate_client_certificate(const std::string& server_id, const std::string& client_name) {
    std::string pki_dir = base_dir + "/" + server_id + "/pki";
    std::string old_cwd = std::filesystem::current_path();
    std::filesystem::current_path(pki_dir);

    // Generate client private key
    std::string key_cmd = "pki --gen --type rsa --size 2048 --outform pem > " + client_name + "-key.pem";
    if (system(key_cmd.c_str()) != 0) {
        std::filesystem::current_path(old_cwd);
        return false;
    }

    // Generate client certificate
    std::string cert_cmd = "pki --pub --in " + client_name + "-key.pem --type rsa | "
                          "pki --issue --lifetime 1825 --cacert ca-cert.pem --cakey ca-key.pem "
                          "--dn \"CN=" + client_name + "\" --san " + client_name + " "
                          "--outform pem > " + client_name + "-cert.pem";

    int result = system(cert_cmd.c_str());
    std::filesystem::current_path(old_cwd);

    return result == 0;
}

bool IKEv2Manager::create_client(const std::string& server_id, const std::string& client_name) {
    if (!server_exists(server_id)) {
        print_colored("Error: Server '" + server_id + "' not found", COLOR_RED);
        return false;
    }

    if (!validate_client_name(client_name)) {
        print_colored("Error: Invalid client name", COLOR_RED);
        return false;
    }

    if (client_exists(server_id, client_name)) {
        print_colored("Error: Client '" + client_name + "' already exists", COLOR_RED);
        return false;
    }

    print_colored("Creating IKEv2 client '" + client_name + "' for server '" + server_id + "'...", COLOR_BLUE);

    if (!generate_client_certificate(server_id, client_name)) {
        print_colored("Error: Failed to generate certificate", COLOR_RED);
        return false;
    }

    if (!create_client_config_files(server_id, client_name)) {
        print_colored("Error: Failed to create client configuration", COLOR_RED);
        return false;
    }

    update_client_list(server_id, client_name);

    print_colored("Client '" + client_name + "' created successfully", COLOR_GREEN);
    return true;
}

bool IKEv2Manager::create_client_config_files(const std::string& server_id, const std::string& client_name) {
    // Create directory structure
    std::string client_dir = base_dir + "/" + server_id + "/clients/" + client_name;
    std::filesystem::create_directories(client_dir);

    // Create P12 certificate bundle
    create_client_p12_file(server_id, client_name);

    // Create mobile config for iOS/macOS
    create_client_mobileconfig(server_id, client_name);

    // Create README
    create_readme_file(server_id, client_name);

    return true;
}

// Additional implementation methods would continue...
// [The rest of the implementation follows similar patterns to OpenVPN manager]

void IKEv2Manager::print_server_summary(const IKEv2ServerInfo& server) {
    std::cout << "  Server ID: " << server.server_id << std::endl;
    std::cout << "    IP: " << server.server_ip << std::endl;
    std::cout << "    Auth Method: " << server.auth_method << std::endl;
    std::cout << "    Client Network: " << server.client_net << std::endl;
    std::cout << "    DNS Servers: " << server.dns_server1 << ", " << server.dns_server2 << std::endl;
    std::cout << "    Status: " << (server.is_running ? COLOR_GREEN + "Running" + COLOR_RESET : COLOR_RED + "Stopped" + COLOR_RESET) << std::endl;
    std::cout << std::endl;
}

// Real implementations for client management
std::vector<IKEv2ClientInfo> IKEv2Manager::list_clients(const std::string& server_id) {
    std::vector<IKEv2ClientInfo> clients;

    if (!server_exists(server_id)) {
        return clients;
    }

    std::string clients_dir = base_dir + "/" + server_id + "/clients";
    if (!directory_exists(clients_dir)) {
        return clients;
    }

    for (const auto& entry : std::filesystem::directory_iterator(clients_dir)) {
        if (entry.is_directory()) {
            std::string client_name = entry.path().filename().string();
            IKEv2ClientInfo client;
            client.client_name = client_name;
            client.auth_method = "cert";
            client.status = "active";

            // Check if certificate files exist
            std::string cert_file = entry.path() / (client_name + "-cert.pem");
            if (file_exists(cert_file)) {
                // Get creation date from file system
                auto ftime = std::filesystem::last_write_time(cert_file);
                auto sctp = std::chrono::time_point_cast<std::chrono::system_clock::duration>(
                    ftime - std::filesystem::file_time_type::clock::now() + std::chrono::system_clock::now());
                std::time_t tt = std::chrono::system_clock::to_time_t(sctp);
                client.created_date = std::ctime(&tt);
                client.created_date.pop_back(); // Remove newline
            } else {
                client.created_date = "Unknown";
            }

            clients.push_back(client);
        }
    }

    return clients;
}

bool IKEv2Manager::client_exists(const std::string& server_id, const std::string& client_name) {
    if (!server_exists(server_id)) {
        return false;
    }

    std::string client_dir = base_dir + "/" + server_id + "/clients/" + client_name;
    std::string cert_file = base_dir + "/" + server_id + "/pki/" + client_name + "-cert.pem";

    return directory_exists(client_dir) && file_exists(cert_file);
}

bool IKEv2Manager::revoke_client(const std::string& server_id, const std::string& client_name) {
    if (!server_exists(server_id)) {
        print_colored("Server '" + server_id + "' not found", COLOR_RED);
        return false;
    }

    if (!client_exists(server_id, client_name)) {
        print_colored("Client '" + client_name + "' not found", COLOR_RED);
        return false;
    }

    print_colored("Revoking client certificate for '" + client_name + "'...", COLOR_BLUE);

    // Revoke certificate using strongSwan PKI
    if (!revoke_client_certificate(server_id, client_name)) {
        return false;
    }

    // Remove client directory
    std::string client_dir = base_dir + "/" + server_id + "/clients/" + client_name;
    system(("rm -rf " + client_dir).c_str());

    // Remove from client list
    remove_from_client_list(server_id, client_name);

    print_colored("Client '" + client_name + "' revoked successfully", COLOR_GREEN);
    return true;
}

std::vector<std::string> IKEv2Manager::get_connected_clients(const std::string& server_id) {
    std::vector<std::string> connected_clients;

    if (!server_exists(server_id) || !is_server_running(server_id)) {
        return connected_clients;
    }

    // Use ipsec statusall to get connected clients
    std::string status_cmd = "ipsec statusall 2>/dev/null | grep 'ESTABLISHED' | awk '{print $1}'";
    std::string result = execute_command(status_cmd);

    if (!result.empty()) {
        std::vector<std::string> lines = split_string(result, '\n');
        for (const auto& line : lines) {
            if (!line.empty() && line.find("ikev2-vpn-" + server_id) != std::string::npos) {
                // Extract client IP or identifier
                std::string client_info_cmd = "ipsec statusall 2>/dev/null | grep '" + line + "' | awk '{print $3}'";
                std::string client_info = execute_command(client_info_cmd);
                if (!client_info.empty()) {
                    client_info.erase(client_info.find_last_not_of(" \n\r\t") + 1);
                    connected_clients.push_back(client_info);
                }
            }
        }
    }

    return connected_clients;
}

std::map<std::string, std::string> IKEv2Manager::get_server_status(const std::string& server_id) {
    std::map<std::string, std::string> status;

    if (!server_exists(server_id)) {
        status["error"] = "Server '" + server_id + "' not found";
        return status;
    }

    status["running"] = is_server_running(server_id) ? "yes" : "no";

    if (status["running"] == "yes") {
        // Get strongSwan version
        std::string version_cmd = "ipsec version 2>/dev/null | head -1";
        std::string version = execute_command(version_cmd);
        status["version"] = version.empty() ? "Unknown" : version;

        // Get IPSec status
        std::string state_cmd = "ipsec status 2>/dev/null | head -1";
        std::string state = execute_command(state_cmd);
        status["state"] = state.empty() ? "Unknown" : state;

        // Count connected clients
        auto clients = get_connected_clients(server_id);
        status["connected_clients"] = std::to_string(clients.size());

        // Get uptime from systemd
        std::string uptime_cmd = "systemctl show ikev2-server-" + server_id + " --property=ActiveEnterTimestamp --value 2>/dev/null";
        std::string uptime = execute_command(uptime_cmd);
        status["uptime"] = uptime.empty() ? "Unknown" : uptime;
    }

    return status;
}

std::string IKEv2Manager::get_server_logs(const std::string& server_id, int lines) {
    if (!server_exists(server_id)) {
        return "Error: Server '" + server_id + "' not found";
    }

    std::string log_file = base_dir + "/" + server_id + "/logs/charon.log";

    if (file_exists(log_file)) {
        std::string cmd = "tail -n " + std::to_string(lines) + " " + log_file;
        return execute_command(cmd);
    }

    // Fallback to systemd journal
    std::string journal_cmd = "journalctl -u ikev2-server-" + server_id + " -n " + std::to_string(lines) + " --no-pager";
    return execute_command(journal_cmd);
}

bool IKEv2Manager::monitor_server_events(const std::string& server_id) {
    if (!server_exists(server_id)) {
        print_colored("Server '" + server_id + "' not found", COLOR_RED);
        return false;
    }

    std::string log_file = base_dir + "/" + server_id + "/logs/charon.log";

    if (file_exists(log_file)) {
        std::string monitor_cmd = "tail -f " + log_file;
        system(monitor_cmd.c_str());
    } else {
        std::string journal_cmd = "journalctl -u ikev2-server-" + server_id + " -f";
        system(journal_cmd.c_str());
    }

    return true;
}

bool IKEv2Manager::remove_server(const std::string& server_id, bool force) {
    if (!server_exists(server_id)) {
        print_colored("Server '" + server_id + "' not found", COLOR_RED);
        return false;
    }

    if (!force && is_server_running(server_id)) {
        print_colored("Server '" + server_id + "' is running. Use --force to remove running server.", COLOR_RED);
        return false;
    }

    print_colored("Removing IKEv2 server '" + server_id + "'...", COLOR_BLUE);

    // Stop server processes
    stop_server_processes(server_id);

    // Remove systemd service
    remove_systemd_service(server_id);

    // Remove firewall rules
    remove_firewall_rules(server_id);

    // Remove server directory
    remove_server_directory(server_id);

    print_colored("Server '" + server_id + "' removed successfully", COLOR_GREEN);
    return true;
}

bool IKEv2Manager::purge_all_servers(bool force) {
    auto servers = list_servers();

    if (servers.empty()) {
        print_colored("No IKEv2 servers found to purge", COLOR_YELLOW);
        return true;
    }

    print_colored("Purging all IKEv2 servers...", COLOR_BLUE);

    bool success = true;
    for (const auto& server : servers) {
        if (!remove_server(server.server_id, force)) {
            success = false;
        }
    }

    // Clean up kernel modules
    cleanup_kernel_modules();

    if (success) {
        print_colored("All servers purged successfully", COLOR_GREEN);
    } else {
        print_colored("Some servers failed to be removed", COLOR_YELLOW);
    }

    return success;
}

IKEv2ServerInfo IKEv2Manager::get_server_info(const std::string& server_id) {
    IKEv2ServerInfo server;

    if (!server_exists(server_id)) {
        return server;
    }

    std::string config_file = base_dir + "/" + server_id + "/config.conf";
    auto config = parse_config_file(config_file);

    server.server_id = server_id;
    server.server_ip = config["SERVER_IP"];
    server.client_net = config.count("CLIENT_NET") ? config["CLIENT_NET"] : "10.10.0.0/24";
    server.auth_method = config.count("AUTH_METHOD") ? config["AUTH_METHOD"] : "eap-mschapv2";
    server.dns_server1 = config.count("DNS_SERVER1") ? config["DNS_SERVER1"] : "8.8.8.8";
    server.dns_server2 = config.count("DNS_SERVER2") ? config["DNS_SERVER2"] : "8.8.4.4";
    server.is_running = is_server_running(server_id);

    return server;
}

std::string IKEv2Manager::send_management_command(const std::string& server_id, const std::string& command) {
    if (!server_exists(server_id) || !is_server_running(server_id)) {
        return "Error: Server not found or not running";
    }

    // Send command to strongSwan via ipsec
    std::string cmd = "ipsec " + command + " 2>&1";
    return execute_command(cmd);
}

void IKEv2Manager::print_client_summary(const IKEv2ClientInfo& client) {
    std::cout << "  Client: " << client.client_name << std::endl;
    std::cout << "    Created: " << client.created_date << std::endl;
    std::cout << "    Auth Method: " << client.auth_method << std::endl;
    std::cout << "    Status: " << (client.status == "active" ? COLOR_GREEN + "Active" + COLOR_RESET : COLOR_RED + "Revoked" + COLOR_RESET) << std::endl;
    std::cout << std::endl;
}

bool IKEv2Manager::validate_client_name(const std::string& client_name) {
    if (client_name.empty() || client_name.length() > 64) {
        return false;
    }

    // Check for valid characters (alphanumeric, hyphens, underscores)
    std::regex valid_pattern("^[a-zA-Z0-9_-]+$");
    return std::regex_match(client_name, valid_pattern);
}

bool IKEv2Manager::revoke_client_certificate(const std::string& server_id, const std::string& client_name) {
    std::string pki_dir = base_dir + "/" + server_id + "/pki";
    std::string old_cwd = std::filesystem::current_path();
    std::filesystem::current_path(pki_dir);

    // Create CRL if it doesn't exist
    if (!file_exists("crl.pem")) {
        system("pki --signcrl --cacert ca-cert.pem --cakey ca-key.pem --lifetime 1825 > crl.pem");
    }

    // Revoke the certificate
    std::string revoke_cmd = "pki --signcrl --cacert ca-cert.pem --cakey ca-key.pem --lifetime 1825 --revoke " + client_name + "-cert.pem > crl.pem";
    int result = system(revoke_cmd.c_str());

    // Remove certificate files
    system(("rm -f " + client_name + "-cert.pem " + client_name + "-key.pem").c_str());

    std::filesystem::current_path(old_cwd);
    return result == 0;
}

bool IKEv2Manager::create_client_p12_file(const std::string& server_id, const std::string& client_name) {
    std::string pki_dir = base_dir + "/" + server_id + "/pki";
    std::string client_dir = base_dir + "/" + server_id + "/clients/" + client_name;

    // Create PKCS#12 bundle
    std::string p12_cmd = "openssl pkcs12 -export -out " + client_dir + "/" + client_name + ".p12 "
                         "-inkey " + pki_dir + "/" + client_name + "-key.pem "
                         "-in " + pki_dir + "/" + client_name + "-cert.pem "
                         "-certfile " + pki_dir + "/ca-cert.pem "
                         "-passout pass:";

    return system(p12_cmd.c_str()) == 0;
}

bool IKEv2Manager::create_client_mobileconfig(const std::string& server_id, const std::string& client_name) {
    std::string client_dir = base_dir + "/" + server_id + "/clients/" + client_name;
    std::string pki_dir = base_dir + "/" + server_id + "/pki";

    IKEv2ServerInfo server = get_server_info(server_id);

    // Read certificates
    std::string ca_cert = read_file(pki_dir + "/ca-cert.pem");
    std::string client_cert = read_file(pki_dir + "/" + client_name + "-cert.pem");
    std::string client_key = read_file(pki_dir + "/" + client_name + "-key.pem");

    // Create mobileconfig content
    std::stringstream mobileconfig;
    mobileconfig << "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n";
    mobileconfig << "<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" \"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">\n";
    mobileconfig << "<plist version=\"1.0\">\n<dict>\n";
    mobileconfig << "  <key>PayloadDisplayName</key>\n";
    mobileconfig << "  <string>IKEv2 VPN (" << server_id << ")</string>\n";
    mobileconfig << "  <key>PayloadIdentifier</key>\n";
    mobileconfig << "  <string>com.strongswan.ikev2." << server_id << "</string>\n";
    mobileconfig << "  <key>PayloadType</key>\n";
    mobileconfig << "  <string>Configuration</string>\n";
    mobileconfig << "  <key>PayloadUUID</key>\n";
    mobileconfig << "  <string>" << server_id << "-" << client_name << "</string>\n";
    mobileconfig << "  <key>PayloadVersion</key>\n";
    mobileconfig << "  <integer>1</integer>\n";
    mobileconfig << "  <key>PayloadContent</key>\n";
    mobileconfig << "  <array>\n";
    mobileconfig << "    <dict>\n";
    mobileconfig << "      <key>PayloadType</key>\n";
    mobileconfig << "      <string>com.apple.vpn.managed</string>\n";
    mobileconfig << "      <key>PayloadIdentifier</key>\n";
    mobileconfig << "      <string>com.strongswan.ikev2." << server_id << ".vpn</string>\n";
    mobileconfig << "      <key>UserDefinedName</key>\n";
    mobileconfig << "      <string>" << server_id << " IKEv2</string>\n";
    mobileconfig << "      <key>VPNType</key>\n";
    mobileconfig << "      <string>IKEv2</string>\n";
    mobileconfig << "      <key>IKEv2</key>\n";
    mobileconfig << "      <dict>\n";
    mobileconfig << "        <key>RemoteAddress</key>\n";
    mobileconfig << "        <string>" << server.server_ip << "</string>\n";
    mobileconfig << "        <key>LocalIdentifier</key>\n";
    mobileconfig << "        <string>" << client_name << "</string>\n";
    mobileconfig << "        <key>RemoteIdentifier</key>\n";
    mobileconfig << "        <string>" << server.server_ip << "</string>\n";
    mobileconfig << "        <key>AuthenticationMethod</key>\n";
    mobileconfig << "        <string>Certificate</string>\n";
    mobileconfig << "        <key>PayloadCertificateUUID</key>\n";
    mobileconfig << "        <string>" << client_name << "-cert</string>\n";
    mobileconfig << "      </dict>\n";
    mobileconfig << "    </dict>\n";
    mobileconfig << "  </array>\n";
    mobileconfig << "</dict>\n</plist>\n";

    return write_file(client_dir + "/" + client_name + ".mobileconfig", mobileconfig.str());
}

bool IKEv2Manager::create_readme_file(const std::string& server_id, const std::string& client_name) {
    std::string client_dir = base_dir + "/" + server_id + "/clients/" + client_name;
    IKEv2ServerInfo server = get_server_info(server_id);

    std::stringstream readme;
    readme << "IKEv2 VPN Client Configuration\n";
    readme << "===============================\n\n";
    readme << "Server: " << server.server_id << "\n";
    readme << "Client: " << client_name << "\n";
    readme << "Server IP: " << server.server_ip << "\n";
    readme << "Authentication: Certificate-based\n\n";
    readme << "Setup Instructions:\n\n";
    readme << "iOS/macOS:\n";
    readme << "  1. Transfer " << client_name << ".mobileconfig to your device\n";
    readme << "  2. Open the file and follow the installation prompts\n";
    readme << "  3. Go to Settings > VPN and connect\n\n";
    readme << "Android:\n";
    readme << "  1. Install strongSwan VPN client from Play Store\n";
    readme << "  2. Import " << client_name << ".p12 certificate bundle\n";
    readme << "  3. Configure connection with server IP: " << server.server_ip << "\n\n";
    readme << "Windows:\n";
    readme << "  1. Import " << client_name << ".p12 into certificate store\n";
    readme << "  2. Create IKEv2 VPN connection\n";
    readme << "  3. Use certificate authentication\n\n";
    readme << "Linux (strongSwan):\n";
    readme << "  1. Copy certificates to /etc/ipsec.d/\n";
    readme << "  2. Configure ipsec.conf and ipsec.secrets\n";
    readme << "  3. Start connection with: ipsec up <connection_name>\n\n";
    readme << "Security Note:\n";
    readme << "Keep your private key (" << client_name << "-key.pem) secure!\n";
    readme << "Never share it with anyone.\n";

    return write_file(client_dir + "/README.txt", readme.str());
}

void IKEv2Manager::update_client_list(const std::string& server_id, const std::string& client_name) {
    std::string client_list_file = base_dir + "/" + server_id + "/clients.txt";
    std::string entry = client_name + ":" + get_current_timestamp() + ":active\n";

    std::ofstream file(client_list_file, std::ios::app);
    if (file.is_open()) {
        file << entry;
    }
}

void IKEv2Manager::remove_from_client_list(const std::string& server_id, const std::string& client_name) {
    std::string client_list_file = base_dir + "/" + server_id + "/clients.txt";

    if (!file_exists(client_list_file)) {
        return;
    }

    std::string content = read_file(client_list_file);
    std::vector<std::string> lines = split_string(content, '\n');

    std::stringstream new_content;
    for (const auto& line : lines) {
        if (!line.empty() && line.find(client_name + ":") != 0) {
            new_content << line << "\n";
        }
    }

    write_file(client_list_file, new_content.str());
}

bool IKEv2Manager::stop_server_processes(const std::string& server_id) {
    std::string stop_cmd = "systemctl stop ikev2-server-" + server_id;
    system(stop_cmd.c_str());

    // Force kill any remaining processes
    std::string kill_cmd = "pkill -f ikev2-server-" + server_id;
    system(kill_cmd.c_str());

    return true;
}

bool IKEv2Manager::remove_systemd_service(const std::string& server_id) {
    std::string service_file = "/etc/systemd/system/ikev2-server-" + server_id + ".service";

    system(("systemctl disable ikev2-server-" + server_id + " 2>/dev/null").c_str());
    system(("rm -f " + service_file).c_str());
    system("systemctl daemon-reload");

    return true;
}

bool IKEv2Manager::remove_firewall_rules(const std::string& server_id) {
    IKEv2ServerInfo server = get_server_info(server_id);

    // Remove IKEv2 specific rules
    system("iptables -D INPUT -p udp --dport 500 -j ACCEPT 2>/dev/null");
    system("iptables -D INPUT -p udp --dport 4500 -j ACCEPT 2>/dev/null");
    system(("iptables -D FORWARD -s " + server.client_net + " -j ACCEPT 2>/dev/null").c_str());
    system(("iptables -D FORWARD -d " + server.client_net + " -j ACCEPT 2>/dev/null").c_str());

    // Remove NAT rules
    std::string default_iface = execute_command("ip route | grep default | awk '{print $5}' | head -1");
    if (!default_iface.empty()) {
        default_iface.erase(default_iface.find_last_not_of(" \n\r\t") + 1);
        system(("iptables -t nat -D POSTROUTING -s " + server.client_net + " -o " + default_iface + " -j MASQUERADE 2>/dev/null").c_str());
    }

    // Save rules
    system("iptables-save > /etc/iptables/rules.v4 2>/dev/null");

    return true;
}

bool IKEv2Manager::remove_server_directory(const std::string& server_id) {
    std::string server_dir = base_dir + "/" + server_id;

    std::string remove_cmd = "rm -rf " + server_dir;
    return system(remove_cmd.c_str()) == 0;
}

bool IKEv2Manager::cleanup_kernel_modules() {
    if (!is_containerized_environment()) {
        system("rm -f /etc/modules-load.d/ikev2.conf 2>/dev/null");
    }
    return true;
}