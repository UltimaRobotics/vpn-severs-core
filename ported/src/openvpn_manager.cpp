#include "openvpn_manager.h"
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

OpenVPNManager::OpenVPNManager(const std::string& base_directory) : base_dir(base_directory) {
    // Constructor
}

bool OpenVPNManager::file_exists(const std::string& path) {
    return std::filesystem::exists(path) && std::filesystem::is_regular_file(path);
}

bool OpenVPNManager::directory_exists(const std::string& path) {
    return std::filesystem::exists(path) && std::filesystem::is_directory(path);
}

std::string OpenVPNManager::read_file(const std::string& path) {
    std::ifstream file(path);
    if (!file.is_open()) {
        return "";
    }

    std::stringstream buffer;
    buffer << file.rdbuf();
    return buffer.str();
}

bool OpenVPNManager::write_file(const std::string& path, const std::string& content) {
    std::ofstream file(path);
    if (!file.is_open()) {
        return false;
    }

    file << content;
    return file.good();
}

std::vector<std::string> OpenVPNManager::split_string(const std::string& str, char delimiter) {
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

std::string OpenVPNManager::execute_command(const std::string& command) {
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

std::string OpenVPNManager::get_current_timestamp() {
    time_t now = time(0);
    char* dt = ctime(&now);
    std::string timestamp(dt);
    timestamp.pop_back(); // Remove newline
    return timestamp;
}

void OpenVPNManager::print_colored(const std::string& message, const std::string& color) {
    std::cout << color << message << COLOR_RESET << std::endl;
}

std::map<std::string, std::string> OpenVPNManager::parse_config_file(const std::string& config_path) {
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

bool OpenVPNManager::is_containerized_environment() {
    // Check for common containerization indicators
    return file_exists("/.dockerenv") || 
           execute_command("grep -q container /proc/1/cgroup 2>/dev/null").find("container") != std::string::npos ||
           !file_exists("/dev/net/tun");
}

bool OpenVPNManager::check_root_privileges() {
    return getuid() == 0;
}

bool OpenVPNManager::check_system_requirements() {
    // Check if TUN/TAP is available
    if (!file_exists("/dev/net/tun")) {
        print_colored("TUN/TAP device not available. This is expected in containerized environments.", COLOR_YELLOW);
        print_colored("Configuration files will be generated, but the server may not start properly without TUN/TAP.", COLOR_YELLOW);
        // Don't fail in development environments - just warn
        return true;
    }

    return true;
}

bool OpenVPNManager::validate_port(int port) {
    if (port < 1 || port > 65535) {
        return false;
    }

    // Check for management port collision
    int mgmt_port = port + 1000;
    if (mgmt_port > 65535) {
        return false;
    }

    return true;
}

bool OpenVPNManager::check_port_conflict(int port, const std::string& exclude_server) {
    // Check if port is already in use by another OpenVPN server
    if (directory_exists(base_dir)) {
        for (const auto& entry : std::filesystem::directory_iterator(base_dir)) {
            if (entry.is_directory()) {
                std::string server_id = entry.path().filename().string();
                if (server_id == exclude_server) continue;

                std::string config_file = base_dir + "/" + server_id + "/config.conf";
                if (file_exists(config_file)) {
                    auto config = parse_config_file(config_file);
                    if (config.count("SERVER_PORT") && std::stoi(config["SERVER_PORT"]) == port) {
                        print_colored("Port " + std::to_string(port) + " is already used by server '" + server_id + "'", COLOR_RED);
                        return false;
                    }
                }
            }
        }
    }

    // Check if port is in use by other services using netstat
    std::string check_cmd = "netstat -tuln 2>/dev/null | grep -q ':" + std::to_string(port) + " '";
    if (system(check_cmd.c_str()) == 0) {
        print_colored("Port " + std::to_string(port) + " is already in use by another service", COLOR_RED);
        return false;
    }

    return true;
}

bool OpenVPNManager::install_packages() {
    print_colored("Installing OpenVPN packages...", COLOR_BLUE);

    // Update package repositories
    if (system("apt update") != 0) {
        print_colored("Failed to update package repositories", COLOR_RED);
        return false;
    }

    // Install core packages
    std::string install_cmd = "DEBIAN_FRONTEND=noninteractive apt install -y "
                             "openvpn easy-rsa openssl ca-certificates "
                             "iptables iptables-persistent netfilter-persistent "
                             "ufw iproute2 net-tools bridge-utils "
                             "curl wget gnupg lsb-release "
                             "liblz4-tool liblzo2-2";

    if (system(install_cmd.c_str()) != 0) {
        print_colored("Failed to install required packages", COLOR_RED);
        return false;
    }

    // Load kernel modules (may fail in containerized environments)
    if (!is_containerized_environment()) {
        system("modprobe tun 2>/dev/null || echo 'TUN module load failed - this is expected in containers'");
        system("modprobe ip_tables 2>/dev/null || echo 'iptables module load failed - this is expected in containers'");
        system("modprobe iptable_nat 2>/dev/null || echo 'iptable_nat module load failed - this is expected in containers'");

        // Make modules persistent
        system("mkdir -p /etc/modules-load.d");
        write_file("/etc/modules-load.d/openvpn.conf", "tun\nip_tables\niptable_nat\n");
    } else {
        print_colored("Skipping kernel module loading in containerized environment", COLOR_YELLOW);
    }

    print_colored("Packages installed successfully", COLOR_GREEN);
    return true;
}

bool OpenVPNManager::create_server_structure(const ServerConfig& config) {
    print_colored("Creating server directory structure...", COLOR_BLUE);

    std::string server_dir = base_dir + "/" + config.server_id;

    // Create directories
    std::filesystem::create_directories(server_dir + "/config");
    std::filesystem::create_directories(server_dir + "/certs");
    std::filesystem::create_directories(server_dir + "/clients");
    std::filesystem::create_directories(server_dir + "/logs");
    std::filesystem::create_directories(server_dir + "/backup");
    std::filesystem::create_directories(server_dir + "/pki");

    // Set permissions
    chmod(server_dir.c_str(), 0700);
    chmod((server_dir + "/certs").c_str(), 0700);
    chmod((server_dir + "/clients").c_str(), 0700);
    chmod((server_dir + "/pki").c_str(), 0700);

    // Create configuration file
    std::stringstream config_content;
    config_content << "SERVER_ID=" << config.server_id << "\n";
    config_content << "SERVER_IP=" << config.server_ip << "\n";
    config_content << "SERVER_PORT=" << config.server_port << "\n";
    config_content << "CLIENT_NET=" << config.client_net << "\n";
    config_content << "DNS_SERVER1=" << config.dns_server1 << "\n";
    config_content << "DNS_SERVER2=" << config.dns_server2 << "\n";
    config_content << "PROTOCOL=" << config.protocol << "\n";

    write_file(server_dir + "/config.conf", config_content.str());

    print_colored("Server structure created", COLOR_GREEN);
    return true;
}

bool OpenVPNManager::initialize_pki(const std::string& server_id) {
    print_colored("Initializing PKI for server '" + server_id + "'...", COLOR_BLUE);

    std::string pki_dir = base_dir + "/" + server_id + "/pki";
    std::string cert_dir = base_dir + "/" + server_id + "/certs";

    // Copy Easy-RSA files
    std::string copy_cmd = "cp -r /usr/share/easy-rsa/* " + pki_dir + "/";
    if (system(copy_cmd.c_str()) != 0) {
        print_colored("Failed to copy Easy-RSA files", COLOR_RED);
        return false;
    }

    // Change to PKI directory and initialize
    std::string old_cwd = std::filesystem::current_path();
    std::filesystem::current_path(pki_dir);

    // Set environment variables
    setenv("EASYRSA_BATCH", "1", 1);
    setenv("EASYRSA_PKI", (pki_dir + "/pki").c_str(), 1);
    setenv("EASYRSA_REQ_COUNTRY", "US", 1);
    setenv("EASYRSA_REQ_PROVINCE", "CA", 1);
    setenv("EASYRSA_REQ_CITY", "SanFrancisco", 1);
    setenv("EASYRSA_REQ_ORG", "OpenVPN-Server", 1);
    setenv("EASYRSA_REQ_EMAIL", "admin@openvpn-server.local", 1);
    setenv("EASYRSA_REQ_OU", "OpenVPN", 1);
    setenv("EASYRSA_REQ_CN", (server_id + "-CA").c_str(), 1);
    setenv("EASYRSA_KEY_SIZE", "2048", 1);
    setenv("EASYRSA_ALGO", "rsa", 1);
    setenv("EASYRSA_CA_EXPIRE", "3650", 1);
    setenv("EASYRSA_CERT_EXPIRE", "3650", 1);

    // Initialize PKI
    if (system("./easyrsa init-pki") != 0) {
        std::filesystem::current_path(old_cwd);
        return false;
    }

    if (system("./easyrsa build-ca nopass") != 0) {
        std::filesystem::current_path(old_cwd);
        return false;
    }

    if (system("./easyrsa gen-dh") != 0) {
        std::filesystem::current_path(old_cwd);
        return false;
    }

    std::string server_cert_cmd = "./easyrsa build-server-full " + server_id + "-server nopass";
    if (system(server_cert_cmd.c_str()) != 0) {
        std::filesystem::current_path(old_cwd);
        return false;
    }

    if (system("openvpn --genkey secret ta.key") != 0) {
        std::filesystem::current_path(old_cwd);
        return false;
    }

    if (system("./easyrsa gen-crl") != 0) {
        std::filesystem::current_path(old_cwd);
        return false;
    }

    // Copy certificates
    system(("cp pki/ca.crt " + cert_dir + "/").c_str());
    system(("cp pki/issued/" + server_id + "-server.crt " + cert_dir + "/server.crt").c_str());
    system(("cp pki/private/" + server_id + "-server.key " + cert_dir + "/server.key").c_str());
    system(("cp pki/dh.pem " + cert_dir + "/").c_str());
    system(("cp pki/crl.pem " + cert_dir + "/").c_str());
    system(("cp ta.key " + cert_dir + "/").c_str());

    std::filesystem::current_path(old_cwd);

    // Set permissions
    chmod((cert_dir + "/server.key").c_str(), 0600);
    chmod((cert_dir + "/ta.key").c_str(), 0600);

    print_colored("PKI initialized successfully", COLOR_GREEN);
    return true;
}

bool OpenVPNManager::create_server_config(const ServerConfig& config) {
    print_colored("Creating OpenVPN server configuration...", COLOR_BLUE);

    std::string config_dir = base_dir + "/" + config.server_id + "/config";
    std::string cert_dir = base_dir + "/" + config.server_id + "/certs";

    // Extract network and netmask from CLIENT_NET
    std::string network = config.client_net.substr(0, config.client_net.find('/'));
    std::string netmask = "255.255.255.0";  // Default to /24

    std::stringstream server_config;
    server_config << "# OpenVPN Server Configuration: " << config.server_id << "\n";
    server_config << "# Generated on " << get_current_timestamp() << "\n\n";
    server_config << "port " << config.server_port << "\n";
    server_config << "proto " << config.protocol << "\n";
    server_config << "dev tun-" << config.server_id << "\n\n";
    server_config << "ca " << cert_dir << "/ca.crt\n";
    server_config << "cert " << cert_dir << "/server.crt\n";
    server_config << "key " << cert_dir << "/server.key\n";
    server_config << "dh " << cert_dir << "/dh.pem\n\n";
    server_config << "topology subnet\n";
    server_config << "server " << network << " " << netmask << "\n";
    server_config << "ifconfig-pool-persist " << base_dir << "/" << config.server_id << "/logs/ipp.txt\n\n";
    server_config << "push \"redirect-gateway def1 bypass-dhcp\"\n";
    server_config << "push \"dhcp-option DNS " << config.dns_server1 << "\"\n";
    server_config << "push \"dhcp-option DNS " << config.dns_server2 << "\"\n\n";
    server_config << "keepalive 10 120\n";
    server_config << "tls-crypt " << cert_dir << "/ta.key\n";
    server_config << "cipher AES-256-GCM\n";
    server_config << "data-ciphers AES-256-GCM:AES-128-GCM:AES-256-CBC\n";
    server_config << "auth SHA256\n";
    server_config << "compress lz4-v2\n";
    server_config << "push \"compress lz4-v2\"\n";
    server_config << "max-clients 100\n";
    server_config << "user nobody\n";
    server_config << "group nogroup\n";
    server_config << "persist-key\n";
    server_config << "persist-tun\n";
    server_config << "status " << base_dir << "/" << config.server_id << "/logs/openvpn-status.log\n";
    server_config << "log-append " << base_dir << "/" << config.server_id << "/logs/openvpn.log\n";
    server_config << "verb 3\n";
    server_config << "mute 20\n";
    server_config << "client-config-dir " << base_dir << "/" << config.server_id << "/clients\n";
    server_config << "crl-verify " << cert_dir << "/crl.pem\n";
    server_config << "remote-cert-tls client\n";
    server_config << "management 127.0.0.1 " << (config.server_port + 1000) << "\n";
    server_config << "tls-version-min 1.2\n";
    server_config << "explicit-exit-notify 1\n";

    write_file(config_dir + "/server.conf", server_config.str());

    print_colored("Server configuration created", COLOR_GREEN);
    return true;
}

bool OpenVPNManager::configure_firewall(const ServerConfig& config) {
    print_colored("Configuring firewall...", COLOR_BLUE);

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

    // Add firewall rules
    std::string protocol_lower = config.protocol;
    std::transform(protocol_lower.begin(), protocol_lower.end(), protocol_lower.begin(), ::tolower);

    std::string allow_port = "iptables -I INPUT -p " + protocol_lower + " --dport " + std::to_string(config.server_port) + " -j ACCEPT";
    system(allow_port.c_str());

    system("iptables -I FORWARD -i tun+ -j ACCEPT");
    system(("iptables -I FORWARD -i tun+ -o " + default_iface + " -m state --state RELATED,ESTABLISHED -j ACCEPT").c_str());
    system(("iptables -I FORWARD -i " + default_iface + " -o tun+ -m state --state RELATED,ESTABLISHED -j ACCEPT").c_str());
    system(("iptables -t nat -I POSTROUTING -s " + config.client_net + " -o " + default_iface + " -j MASQUERADE").c_str());

    // Save rules
    system("mkdir -p /etc/iptables");
    system("iptables-save > /etc/iptables/rules.v4");

    print_colored("Firewall configured", COLOR_GREEN);
    return true;
}

bool OpenVPNManager::create_management_scripts(const std::string& server_id) {
    std::string script_dir = base_dir + "/" + server_id;
    std::string pid_file = "/var/run/openvpn/openvpn-" + server_id + ".pid";

    // Create start script
    std::string start_script = "#!/bin/bash\n"
                               "SERVER_CONFIG=\"" + base_dir + "/" + server_id + "/config/server.conf\"\n"
                               "PID_FILE=\"" + pid_file + "\"\n"
                               "mkdir -p /var/run/openvpn\n"
                               "if [ -f \"$PID_FILE\" ] && kill -0 $(cat \"$PID_FILE\") 2>/dev/null; then\n"
                               "    echo \"Server '" + server_id + "' is already running\"\n"
                               "    exit 1\n"
                               "fi\n"
                               "echo \"Starting OpenVPN server: " + server_id + "\"\n"
                               "openvpn --config \"$SERVER_CONFIG\" --daemon \"openvpn-" + server_id + "\" --writepid \"$PID_FILE\"\n";

    write_file(script_dir + "/start.sh", start_script);
    chmod((script_dir + "/start.sh").c_str(), 0755);

    return true;
}

bool OpenVPNManager::create_systemd_service(const std::string& server_id) {
    std::string service_content = "[Unit]\n"
                                  "Description=OpenVPN Server " + server_id + "\n"
                                  "After=network.target\n"
                                  "Wants=network.target\n\n"
                                  "[Service]\n"
                                  "Type=notify\n"
                                  "ExecStart=/usr/sbin/openvpn --config " + base_dir + "/" + server_id + "/config/server.conf\n"
                                  "ExecReload=/bin/kill -HUP $MAINPID\n"
                                  "KillMode=process\n"
                                  "Restart=on-failure\n"
                                  "RestartSec=5\n"
                                  "User=root\n"
                                  "Group=root\n"
                                  "PIDFile=/var/run/openvpn/openvpn-" + server_id + ".pid\n\n"
                                  "[Install]\n"
                                  "WantedBy=multi-user.target\n";

    write_file("/etc/systemd/system/openvpn-server-" + server_id + ".service", service_content);

    system("systemctl daemon-reload");
    system(("systemctl enable openvpn-server-" + server_id + ".service").c_str());

    return true;
}

bool OpenVPNManager::stop_server_processes(const std::string& server_id) {
    print_colored("Stopping server processes...", COLOR_BLUE);

    // Stop systemd service
    system(("systemctl stop openvpn-server-" + server_id).c_str());

    // Kill any remaining processes
    std::string pid_file = "/var/run/openvpn/openvpn-" + server_id + ".pid";
    if (file_exists(pid_file)) {
        std::string pid = read_file(pid_file);
        if (!pid.empty()) {
            system(("kill " + pid).c_str());
            std::filesystem::remove(pid_file);
        }
    }

    system(("pkill -f 'openvpn.*" + server_id + "'").c_str());

    return true;
}

bool OpenVPNManager::remove_systemd_service(const std::string& server_id) {
    print_colored("Removing systemd service...", COLOR_BLUE);

    std::string service_file = "/etc/systemd/system/openvpn-server-" + server_id + ".service";

    system(("systemctl disable openvpn-server-" + server_id).c_str());
    system(("systemctl stop openvpn-server-" + server_id).c_str());

    if (file_exists(service_file)) {
        std::filesystem::remove(service_file);
    }

    system("systemctl daemon-reload");

    return true;
}

bool OpenVPNManager::remove_firewall_rules(const std::string& server_id) {
    print_colored("Removing firewall rules...", COLOR_BLUE);

    // Load server configuration to get port and client network
    std::string config_file = base_dir + "/" + server_id + "/config.conf";
    if (file_exists(config_file)) {
        auto config = parse_config_file(config_file);

        if (config.count("SERVER_PORT")) {
            int port = std::stoi(config["SERVER_PORT"]);
            system(("iptables -D INPUT -p udp --dport " + std::to_string(port) + " -j ACCEPT").c_str());
            system(("iptables -D INPUT -p tcp --dport " + std::to_string(port) + " -j ACCEPT").c_str());
        }

        if (config.count("CLIENT_NET")) {
            std::string default_iface = execute_command("ip route | grep default | awk '{print $5}' | head -1");
            default_iface.erase(default_iface.find_last_not_of(" \n\r\t") + 1);

            if (!default_iface.empty()) {
                system(("iptables -t nat -D POSTROUTING -s " + config["CLIENT_NET"] + " -o " + default_iface + " -j MASQUERADE").c_str());
            }
        }
    }

    return true;
}

bool OpenVPNManager::remove_server_network_config(const std::string& server_id) {
    // Remove network interface configurations
    system(("rm -f /etc/systemd/network/tun" + server_id + ".network").c_str());
    system(("rm -f /etc/network/interfaces.d/tun" + server_id).c_str());

    return true;
}

bool OpenVPNManager::remove_server_directory(const std::string& server_id) {
    print_colored("Removing server directory...", COLOR_BLUE);

    std::string server_dir = base_dir + "/" + server_id;

    if (directory_exists(server_dir)) {
        // Create backup
        std::string backup_dir = "/tmp/openvpn-backup-" + server_id + "-" + std::to_string(time(nullptr));
        system(("cp -r " + server_dir + " " + backup_dir).c_str());
        print_colored("Backup created at: " + backup_dir, COLOR_YELLOW);

        // Remove directory
        std::filesystem::remove_all(server_dir);
        print_colored("Server directory removed", COLOR_GREEN);
    }

    return true;
}

bool OpenVPNManager::cleanup_kernel_modules() {
    if (!directory_exists(base_dir) || std::filesystem::is_empty(base_dir)) {
        if (file_exists("/etc/modules-load.d/openvpn.conf")) {
            std::filesystem::remove("/etc/modules-load.d/openvpn.conf");
        }
    }

    return true;
}

bool OpenVPNManager::validate_server_config(const ServerConfig& config) {
    if (config.server_id.empty() || config.server_ip.empty() || config.client_net.empty()) {
        return false;
    }

    if (!validate_port(config.server_port)) {
        return false;
    }

    // Validate protocol
    if (config.protocol != "udp" && config.protocol != "tcp") {
        return false;
    }

    return true;
}

ServerConfig OpenVPNManager::load_server_config_from_file(const std::string& config_file) {
    ServerConfig config;

    if (!file_exists(config_file)) {
        return config;
    }

    auto config_map = parse_config_file(config_file);

    config.server_id = config_map.count("SERVER_ID") ? config_map["SERVER_ID"] : "";
    config.server_ip = config_map.count("SERVER_IP") ? config_map["SERVER_IP"] : "";
    config.server_port = config_map.count("SERVER_PORT") ? std::stoi(config_map["SERVER_PORT"]) : 1194;
    config.client_net = config_map.count("CLIENT_NET") ? config_map["CLIENT_NET"] : "";
    config.dns_server1 = config_map.count("DNS_SERVER1") ? config_map["DNS_SERVER1"] : "8.8.8.8";
    config.dns_server2 = config_map.count("DNS_SERVER2") ? config_map["DNS_SERVER2"] : "8.8.4.4";
    config.protocol = config_map.count("PROTOCOL") ? config_map["PROTOCOL"] : "udp";

    return config;
}

bool OpenVPNManager::install_server(const ServerConfig& config) {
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

    if (!check_port_conflict(config.server_port)) {
        return false;
    }

    print_colored("Installing OpenVPN server '" + config.server_id + "'...", COLOR_GREEN);

    if (!install_packages()) return false;
    if (!create_server_structure(config)) return false;
    if (!initialize_pki(config.server_id)) return false;
    if (!create_server_config(config)) return false;
    if (!configure_firewall(config)) return false;
    if (!create_management_scripts(config.server_id)) return false;
    if (!create_systemd_service(config.server_id)) return false;

    print_colored("Server '" + config.server_id + "' installed successfully!", COLOR_GREEN);
    return true;
}

bool OpenVPNManager::remove_server(const std::string& server_id, bool force) {
    if (!check_root_privileges()) {
        print_colored("This operation requires root privileges", COLOR_RED);
        return false;
    }

    if (!server_exists(server_id)) {
        print_colored("Server '" + server_id + "' does not exist", COLOR_RED);
        return false;
    }

    if (!force) {
        std::cout << COLOR_YELLOW << "This will completely remove OpenVPN server '" << server_id << "' and all its data." << COLOR_RESET << std::endl;
        std::cout << "Are you sure? [y/N]: ";
        std::string response;
        std::getline(std::cin, response);
        if (response != "y" && response != "Y") {
            print_colored("Operation cancelled", COLOR_YELLOW);
            return false;
        }
    }

    print_colored("Removing OpenVPN server '" + server_id + "'...", COLOR_GREEN);

    stop_server_processes(server_id);
    remove_systemd_service(server_id);
    remove_firewall_rules(server_id);
    remove_server_network_config(server_id);
    remove_server_directory(server_id);

    print_colored("Server '" + server_id + "' removed successfully", COLOR_GREEN);
    return true;
}

bool OpenVPNManager::purge_all_servers(bool force) {
    if (!check_root_privileges()) {
        print_colored("This operation requires root privileges", COLOR_RED);
        return false;
    }

    auto servers = list_servers();

    if (!force) {
        std::cout << COLOR_YELLOW << "This will remove ALL OpenVPN servers (" << servers.size() << " found) and related services." << COLOR_RESET << std::endl;
        std::cout << "Are you sure? [y/N]: ";
        std::string response;
        std::getline(std::cin, response);
        if (response != "y" && response != "Y") {
            print_colored("Operation cancelled", COLOR_YELLOW);
            return false;
        }
    }

    print_colored("Purging all OpenVPN servers...", COLOR_GREEN);

    for (const auto& server : servers) {
        remove_server(server.server_id, true);
    }

    cleanup_kernel_modules();

    if (directory_exists(base_dir)) {
        std::filesystem::remove_all(base_dir);
    }

    print_colored("All OpenVPN servers purged successfully", COLOR_GREEN);
    return true;
}

// Existing methods from the original code
std::vector<ServerInfo> OpenVPNManager::list_servers() {
    std::vector<ServerInfo> servers;

    if (!directory_exists(base_dir)) {
        return servers;
    }

    for (const auto& entry : std::filesystem::directory_iterator(base_dir)) {
        if (entry.is_directory()) {
            std::string server_id = entry.path().filename().string();
            std::string config_file = base_dir + "/" + server_id + "/config.conf";

            if (file_exists(config_file)) {
                ServerInfo server;
                auto config = parse_config_file(config_file);

                server.server_id = server_id;
                server.server_ip = config["SERVER_IP"];
                server.server_port = std::stoi(config.count("SERVER_PORT") ? config["SERVER_PORT"] : "1194");
                server.client_net = config["CLIENT_NET"];
                server.protocol = config.count("PROTOCOL") ? config["PROTOCOL"] : "udp";
                server.dns_server1 = config.count("DNS_SERVER1") ? config["DNS_SERVER1"] : "8.8.8.8";
                server.dns_server2 = config.count("DNS_SERVER2") ? config["DNS_SERVER2"] : "8.8.4.4";

                // Check if server is running
                std::string pid_file = "/var/run/openvpn/openvpn-" + server_id + ".pid";
                if (file_exists(pid_file)) {
                    std::string pid = read_file(pid_file);
                    if (!pid.empty()) {
                        std::string check_cmd = "kill -0 " + pid + " 2>/dev/null";
                        server.is_running = (system(check_cmd.c_str()) == 0);
                    } else {
                        server.is_running = false;
                    }
                } else {
                    server.is_running = false;
                }

                servers.push_back(server);
            }
        }
    }

    return servers;
}

bool OpenVPNManager::server_exists(const std::string& server_id) {
    std::string server_dir = base_dir + "/" + server_id;
    std::string config_file = server_dir + "/config.conf";
    return directory_exists(server_dir) && file_exists(config_file);
}

ServerInfo OpenVPNManager::get_server_info(const std::string& server_id) {
    ServerInfo server;
    if (!server_exists(server_id)) {
        return server;
    }

    std::string config_file = base_dir + "/" + server_id + "/config.conf";
    auto config = parse_config_file(config_file);

    server.server_id = server_id;
    server.server_ip = config["SERVER_IP"];
    server.server_port = std::stoi(config.count("SERVER_PORT") ? config["SERVER_PORT"] : "1194");
    server.client_net = config["CLIENT_NET"];
    server.protocol = config.count("PROTOCOL") ? config["PROTOCOL"] : "udp";
    server.dns_server1 = config.count("DNS_SERVER1") ? config["DNS_SERVER1"] : "8.8.8.8";
    server.dns_server2 = config.count("DNS_SERVER2") ? config["DNS_SERVER2"] : "8.8.4.4";

    // Check if server is running
    std::string pid_file = "/var/run/openvpn/openvpn-" + server_id + ".pid";
    if (file_exists(pid_file)) {
        std::string pid = read_file(pid_file);
        if (!pid.empty()) {
            std::string check_cmd = "kill -0 " + pid + " 2>/dev/null";
            server.is_running = (system(check_cmd.c_str()) == 0);
        }
    }

    return server;
}

std::vector<ClientInfo> OpenVPNManager::list_clients(const std::string& server_id) {
    std::vector<ClientInfo> clients;

    if (!server_exists(server_id)) {
        return clients;
    }

    // Read from client list file
    std::string client_list_file = base_dir + "/" + server_id + "/clients/client_list.txt";
    if (file_exists(client_list_file)) {
        std::ifstream file(client_list_file);
        std::string line;

        while (std::getline(file, line)) {
            if (line.empty()) continue;

            std::istringstream iss(line);
            ClientInfo client;

            if (iss >> client.client_name) {
                // Read the rest as creation date
                std::string date_part;
                std::getline(iss, date_part);
                client.created_date = date_part.empty() ? "Unknown" : date_part.substr(1); // Remove leading space

                // Check certificate status
                std::string cert_file = base_dir + "/" + server_id + "/pki/pki/issued/" + client.client_name + ".crt";
                std::string key_file = base_dir + "/" + server_id + "/pki/pki/private/" + client.client_name + ".key";

                if (file_exists(cert_file) && file_exists(key_file)) {
                    client.cert_status = "Valid";
                } else {
                    client.cert_status = "Invalid";
                }

                clients.push_back(client);
            }
        }
    }

    return clients;
}

bool OpenVPNManager::client_exists(const std::string& server_id, const std::string& client_name) {
    std::string key_file = base_dir + "/" + server_id + "/pki/pki/private/" + client_name + ".key";
    return file_exists(key_file);
}

bool OpenVPNManager::validate_client_name(const std::string& client_name) {
    if (client_name.empty()) return false;

    // Check for valid characters (alphanumeric, dash, underscore)
    std::regex valid_pattern("^[a-zA-Z0-9_-]+$");
    return std::regex_match(client_name, valid_pattern);
}

std::string OpenVPNManager::generate_unique_tunnel_name(const std::string& server_id) {
    // Generate a random 6-character suffix using current time and random seed
    srand(time(nullptr));
    std::string chars = "0123456789abcdef";
    std::string random_suffix;

    for (int i = 0; i < 6; i++) {
        random_suffix += chars[rand() % chars.length()];
    }

    return "tun-" + server_id + "-" + random_suffix;
}

bool OpenVPNManager::generate_client_certificate(const std::string& server_id, const std::string& client_name) {
    std::string pki_dir = base_dir + "/" + server_id + "/pki";

    if (!directory_exists(pki_dir)) {
        return false;
    }

    // Set environment variables for Easy-RSA
    setenv("EASYRSA_BATCH", "1", 1);
    std::string easyrsa_pki = pki_dir + "/pki";
    setenv("EASYRSA_PKI", easyrsa_pki.c_str(), 1);
    setenv("EASYRSA_REQ_COUNTRY", "US", 1);
    setenv("EASYRSA_REQ_PROVINCE", "CA", 1);
    setenv("EASYRSA_REQ_CITY", "SanFrancisco", 1);
    setenv("EASYRSA_REQ_ORG", "OpenVPN-Server", 1);
    setenv("EASYRSA_REQ_EMAIL", "admin@openvpn-server.local", 1);
    setenv("EASYRSA_REQ_OU", "OpenVPN", 1);
    setenv("EASYRSA_REQ_CN", client_name.c_str(), 1);
    setenv("EASYRSA_KEY_SIZE", "2048", 1);
    setenv("EASYRSA_ALGO", "rsa", 1);
    setenv("EASYRSA_CA_EXPIRE", "3650", 1);
    setenv("EASYRSA_CERT_EXPIRE", "3650", 1);

    // Change to PKI directory and generate certificate
    std::string old_cwd = std::filesystem::current_path();
    std::filesystem::current_path(pki_dir);

    std::string command = "./easyrsa build-client-full " + client_name + " nopass";
    int result = system(command.c_str());

    std::filesystem::current_path(old_cwd);

    return result == 0;
}

bool OpenVPNManager::create_client_ovpn_file(const std::string& server_id, const std::string& client_name) {
    // Load server configuration
    std::string config_file = base_dir + "/" + server_id + "/config.conf";
    auto config = parse_config_file(config_file);

    std::string client_dir = base_dir + "/" + server_id + "/clients/" + client_name;
    std::filesystem::create_directories(client_dir);

    // Read certificate files
    std::string cert_dir = base_dir + "/" + server_id + "/certs";
    std::string pki_dir = base_dir + "/" + server_id + "/pki";

    std::string ca_cert = read_file(cert_dir + "/ca.crt");
    std::string client_cert = read_file(pki_dir + "/pki/issued/" + client_name + ".crt");
    std::string client_key = read_file(pki_dir + "/pki/private/" + client_name + ".key");
    std::string ta_key = read_file(cert_dir + "/ta.key");

    if (ca_cert.empty() || client_cert.empty() || client_key.empty() || ta_key.empty()) {
        return false;
    }

    // Create .ovpn configuration
    std::stringstream ovpn_config;
    ovpn_config << "# OpenVPN Client Configuration for " << client_name << "\n";
    ovpn_config << "# Server: " << server_id << "\n";
    ovpn_config << "# Generated on " << get_current_timestamp() << "\n\n";
    ovpn_config << "client\n";
    ovpn_config << "dev " << generate_unique_tunnel_name(server_id) << "\n"; // Use unique tunnel name
    ovpn_config << "proto " << config["PROTOCOL"] << "\n";
    ovpn_config << "remote " << config["SERVER_IP"] << " " << config["SERVER_PORT"] << "\n";
    ovpn_config << "resolv-retry infinite\n";
    ovpn_config << "nobind\n\n";
    ovpn_config << "# Security settings\n";
    ovpn_config << "cipher AES-256-GCM\n";
    ovpn_config << "data-ciphers AES-256-GCM:AES-128-GCM:AES-256-CBC\n";
    ovpn_config << "auth SHA256\n\n";
    ovpn_config << "# Compression\n";
    ovpn_config << "compress lz4-v2\n\n";
    ovpn_config << "# TLS version requirements\n";
    ovpn_config << "tls-version-min 1.2\n\n";
    ovpn_config << "# Verification\n";
    ovpn_config << "remote-cert-tls server\n\n";
    ovpn_config << "# Privileges\n";
    ovpn_config << "user nobody\n";
    ovpn_config << "group nogroup\n\n";
    ovpn_config << "# Persistence\n";
    ovpn_config << "persist-key\n";
    ovpn_config << "persist-tun\n\n";
    ovpn_config << "# Logging\n";
    ovpn_config << "verb 3\n";
    ovpn_config << "mute 20\n\n";
    ovpn_config << "# Embedded certificates and keys\n";
    ovpn_config << "<ca>\n" << ca_cert << "</ca>\n\n";
    ovpn_config << "<cert>\n" << client_cert << "</cert>\n\n";
    ovpn_config << "<key>\n" << client_key << "</key>\n\n";
    ovpn_config << "<tls-crypt>\n" << ta_key << "</tls-crypt>\n";

    std::string ovpn_file = client_dir + "/" + client_name + ".ovpn";
    return write_file(ovpn_file, ovpn_config.str());
}

bool OpenVPNManager::create_client_conf_file(const std::string& server_id, const std::string& client_name) {
    // Load server configuration
    std::string config_file = base_dir + "/" + server_id + "/config.conf";
    auto config = parse_config_file(config_file);

    std::string client_dir = base_dir + "/" + server_id + "/clients/" + client_name;

    // Create separate certificate files
    std::string cert_dir = base_dir + "/" + server_id + "/certs";
    std::string pki_dir = base_dir + "/" + server_id + "/pki";

    std::string ca_cert = read_file(cert_dir + "/ca.crt");
    std::string client_cert = read_file(pki_dir + "/pki/issued/" + client_name + ".crt");
    std::string client_key = read_file(pki_dir + "/pki/private/" + client_name + ".key");
    std::string ta_key = read_file(cert_dir + "/ta.key");

    // Write separate files
    write_file(client_dir + "/ca.crt", ca_cert);
    write_file(client_dir + "/" + client_name + ".crt", client_cert);
    write_file(client_dir + "/" + client_name + ".key", client_key);
    write_file(client_dir + "/ta.key", ta_key);

    // Set permissions
    chmod((client_dir + "/" + client_name + ".key").c_str(), 0600);
    chmod((client_dir + "/ta.key").c_str(), 0600);

    // Create .conf configuration
    std::stringstream conf_config;
    conf_config << "# OpenVPN Client Configuration for " << client_name << "\n";
    conf_config << "# Server: " << server_id << "\n";
    conf_config << "# Generated on " << get_current_timestamp() << "\n\n";
    conf_config << "client\n";
    conf_config << "dev " << generate_unique_tunnel_name(server_id) << "\n"; // Use unique tunnel name
    conf_config << "proto " << config["PROTOCOL"] << "\n";
    conf_config << "remote " << config["SERVER_IP"] << " " << config["SERVER_PORT"] << "\n";
    conf_config << "resolv-retry infinite\n";
    conf_config << "nobind\n\n";
    conf_config << "# Security settings\n";
    conf_config << "cipher AES-256-GCM\n";
    conf_config << "data-ciphers AES-256-GCM:AES-128-GCM:AES-256-CBC\n";
    conf_config << "auth SHA256\n\n";
    conf_config << "# Compression\n";
    conf_config << "compress lz4-v2\n\n";
    conf_config << "# TLS version requirements\n";
    conf_config << "tls-version-min 1.2\n\n";
    conf_config << "# Certificates\n";
    conf_config << "ca ca.crt\n";
    conf_config << "cert " << client_name << ".crt\n";
    conf_config << "key " << client_name << ".key\n";
    conf_config << "tls-crypt ta.key\n\n";
    conf_config << "# Verification\n";
    conf_config << "remote-cert-tls server\n\n";
    conf_config << "# Privileges\n";
    conf_config << "user nobody\n";
    conf_config << "group nogroup\n\n";
    conf_config << "# Persistence\n";
    conf_config << "persist-key\n";
    conf_config << "persist-tun\n\n";
    conf_config << "# Logging\n";
    conf_config << "verb 3\n";
    conf_config << "mute 20\n";

    std::string conf_file = client_dir + "/" + client_name + ".conf";
    return write_file(conf_file, conf_config.str());
}

bool OpenVPNManager::create_readme_file(const std::string& server_id, const std::string& client_name) {
    // Load server configuration
    std::string config_file = base_dir + "/" + server_id + "/config.conf";
    auto config = parse_config_file(config_file);

    std::string client_dir = base_dir + "/" + server_id + "/clients/" + client_name;

    std::stringstream readme;
    readme << "OpenVPN Client Configuration: " << client_name << "\n";
    readme << "Server: " << server_id << "\n";
    readme << "=============================================\n\n";
    readme << "Server IP: " << config["SERVER_IP"] << "\n";
    readme << "Server Port: " << config["SERVER_PORT"] << "\n";
    readme << "Protocol: " << config["PROTOCOL"] << "\n";
    readme << "Client Network: " << config["CLIENT_NET"] << "\n\n";
    readme << "FILES PROVIDED:\n";
    readme << "- " << client_name << ".ovpn: Complete client configuration (recommended)\n";
    readme << "- " << client_name << ".conf: Basic configuration file\n";
    readme << "- ca.crt: CA certificate\n";
    readme << "- " << client_name << ".crt: Client certificate\n";
    readme << "- " << client_name << ".key: Client private key\n";
    readme << "- ta.key: TLS-Crypt authentication key\n\n";
    readme << "SETUP INSTRUCTIONS:\n\n";
    readme << "WINDOWS/MAC/MOBILE (OpenVPN Connect):\n";
    readme << "1. Install OpenVPN Connect client\n";
    readme << "2. Import the " << client_name << ".ovpn file\n";
    readme << "3. Connect to the VPN\n\n";
    readme << "LINUX (OpenVPN):\n";
    readme << "1. Install OpenVPN: sudo apt install openvpn\n";
    readme << "2. Copy all files to /etc/openvpn/client/\n";
    readme << "3. Connect with: sudo openvpn --config " << client_name << ".conf\n";
    readme << "   OR use the .ovpn file: sudo openvpn --config " << client_name << ".ovpn\n\n";
    readme << "SECURITY NOTES:\n";
    readme << "- This configuration uses AES-256-GCM encryption\n";
    readme << "- TLS-Crypt provides additional authentication\n";
    readme << "- Minimum TLS version 1.2 is enforced\n";
    readme << "- All certificates use 2048-bit RSA keys\n";
    readme << "- Unique tunnel device names prevent conflicts\n";

    std::string readme_file = client_dir + "/README.txt";
    return write_file(readme_file, readme.str());
}

void OpenVPNManager::update_client_list(const std::string& server_id, const std::string& client_name) {
    std::string client_list_file = base_dir + "/" + server_id + "/clients/client_list.txt";
    std::string client_dir = base_dir + "/" + server_id + "/clients";

    std::filesystem::create_directories(client_dir);

    std::ofstream file(client_list_file, std::ios::app);
    if (file.is_open()) {
        file << client_name << " " << get_current_timestamp() << "\n";
    }
}

void OpenVPNManager::remove_from_client_list(const std::string& server_id, const std::string& client_name) {
    std::string client_list_file = base_dir + "/" + server_id + "/clients/client_list.txt";
    std::string temp_file = client_list_file + ".tmp";

    std::ifstream input(client_list_file);
    std::ofstream output(temp_file);

    std::string line;
    while (std::getline(input, line)) {
        if (line.find(client_name + " ") != 0) {
            output << line << "\n";
        }
    }

    input.close();
    output.close();

    std::filesystem::rename(temp_file, client_list_file);
}

bool OpenVPNManager::create_client(const std::string& server_id, const std::string& client_name) {
    if (!server_exists(server_id)) {
        print_colored("Error: Server '" + server_id + "' not found", COLOR_RED);
        return false;
    }

    if (!validate_client_name(client_name)) {
        print_colored("Error: Invalid client name. Use only alphanumeric characters, dashes, and underscores", COLOR_RED);
        return false;
    }

    if (client_exists(server_id, client_name)) {
        print_colored("Error: Client '" + client_name + "' already exists for server '" + server_id + "'", COLOR_RED);
        return false;
    }

    print_colored("Generating certificate for client '" + client_name + "' on server '" + server_id + "'...", COLOR_BLUE);

    if (!generate_client_certificate(server_id, client_name)) {
        print_colored("Error: Failed to generate certificate", COLOR_RED);
        return false;
    }

    print_colored("Creating client configuration files...", COLOR_BLUE);

    if (!create_client_ovpn_file(server_id, client_name)) {
        print_colored("Error: Failed to create .ovpn file", COLOR_RED);
        return false;
    }

    if (!create_client_conf_file(server_id, client_name)) {
        print_colored("Error: Failed to create .conf file", COLOR_RED);
        return false;
    }

    if (!create_readme_file(server_id, client_name)) {
        print_colored("Warning: Failed to create README file", COLOR_YELLOW);
    }

    update_client_list(server_id, client_name);

    print_colored("Client '" + client_name + "' created successfully for server '" + server_id + "'", COLOR_GREEN);
    return true;
}

bool OpenVPNManager::revoke_client_certificate(const std::string& server_id, const std::string& client_name) {
    std::string pki_dir = base_dir + "/" + server_id + "/pki";

    if (!directory_exists(pki_dir)) {
        return false;
    }

    // Set environment variables for Easy-RSA
    setenv("EASYRSA_BATCH", "1", 1);
    std::string easyrsa_pki = pki_dir + "/pki";
    setenv("EASYRSA_PKI", easyrsa_pki.c_str(), 1);

    // Change to PKI directory and revoke certificate
    std::string old_cwd = std::filesystem::current_path();
    std::filesystem::current_path(pki_dir);

    std::string revoke_command = "./easyrsa revoke " + client_name;
    std::string crl_command = "./easyrsa gen-crl";

    int revoke_result = system(revoke_command.c_str());
    int crl_result = system(crl_command.c_str());

    // Copy updated CRL to certs directory
    std::string crl_copy = "cp pki/crl.pem ../certs/";
    system(crl_copy.c_str());

    std::filesystem::current_path(old_cwd);

    return (revoke_result == 0 && crl_result == 0);
}

bool OpenVPNManager::revoke_client(const std::string& server_id, const std::string& client_name) {
    if (!server_exists(server_id)) {
        print_colored("Error: Server '" + server_id + "' not found", COLOR_RED);
        return false;
    }

    if (!client_exists(server_id, client_name)) {
        print_colored("Error: Client '" + client_name + "' not found for server '" + server_id + "'", COLOR_RED);
        return false;
    }

    print_colored("Revoking certificate for client '" + client_name + "' on server '" + server_id + "'...", COLOR_BLUE);

    if (!revoke_client_certificate(server_id, client_name)) {
        print_colored("Error: Failed to revoke certificate", COLOR_RED);
        return false;
    }

    // Remove client configuration directory
    std::string client_dir = base_dir + "/" + server_id + "/clients/" + client_name;
    if (directory_exists(client_dir)) {
        std::filesystem::remove_all(client_dir);
    }

    // Remove from client list
    remove_from_client_list(server_id, client_name);

    print_colored("Client '" + client_name + "' revoked successfully from server '" + server_id + "'", COLOR_GREEN);
    return true;
}

void OpenVPNManager::print_server_summary(const ServerInfo& server) {
    std::cout << "  Server ID: " << server.server_id << std::endl;
    std::cout << "    IP: " << server.server_ip << std::endl;
    std::cout << "    Port: " << server.server_port << std::endl;
    std::cout << "    Protocol: " << server.protocol << std::endl;
    std::cout << "    Client Network: " << server.client_net << std::endl;
    std::cout << "    DNS Servers: " << server.dns_server1 << ", " << server.dns_server2 << std::endl;
    std::cout << "    Status: " << (server.is_running ? COLOR_GREEN + "Running" + COLOR_RESET : COLOR_RED + "Stopped" + COLOR_RESET) << std::endl;
    std::cout << std::endl;
}

void OpenVPNManager::print_client_summary(const ClientInfo& client) {
    std::cout << "  - " << client.client_name << " (created: " << client.created_date << ", status: " << client.cert_status << ")" << std::endl;
}

// Server control operations
bool OpenVPNManager::start_server(const std::string& server_id) {
    if (!server_exists(server_id)) {
        print_colored("Server '" + server_id + "' not found", COLOR_RED);
        return false;
    }

    if (is_server_running(server_id)) {
        print_colored("Server '" + server_id + "' is already running", COLOR_YELLOW);
        return true;
    }

    print_colored("Starting server '" + server_id + "'...", COLOR_BLUE);

    std::string start_cmd = "systemctl start openvpn-server-" + server_id;
    int result = system(start_cmd.c_str());

    if (result == 0) {
        // Wait a moment for the server to start
        sleep(2);
        if (is_server_running(server_id)) {
            print_colored("Server '" + server_id + "' started successfully", COLOR_GREEN);
            return true;
        }
    }

    print_colored("Failed to start server '" + server_id + "'", COLOR_RED);
    return false;
}

bool OpenVPNManager::stop_server(const std::string& server_id) {
    if (!server_exists(server_id)) {
        print_colored("Server '" + server_id + "' not found", COLOR_RED);
        return false;
    }

    if (!is_server_running(server_id)) {
        print_colored("Server '" + server_id + "' is already stopped", COLOR_YELLOW);
        return true;
    }

    print_colored("Stopping server '" + server_id + "'...", COLOR_BLUE);

    std::string stop_cmd = "systemctl stop openvpn-server-" + server_id;
    int result = system(stop_cmd.c_str());

    if (result == 0) {
        print_colored("Server '" + server_id + "' stopped successfully", COLOR_GREEN);
        return true;
    }

    print_colored("Failed to stop server '" + server_id + "'", COLOR_RED);
    return false;
}

bool OpenVPNManager::restart_server(const std::string& server_id) {
    if (!server_exists(server_id)) {
        print_colored("Server '" + server_id + "' not found", COLOR_RED);
        return false;
    }

    print_colored("Restarting server '" + server_id + "'...", COLOR_BLUE);

    std::string restart_cmd = "systemctl restart openvpn-server-" + server_id;
    int result = system(restart_cmd.c_str());

    if (result == 0) {
        // Wait a moment for the server to restart
        sleep(3);
        if (is_server_running(server_id)) {
            print_colored("Server '" + server_id + "' restarted successfully", COLOR_GREEN);
            return true;
        }
    }

    print_colored("Failed to restart server '" + server_id + "'", COLOR_RED);
    return false;
}

bool OpenVPNManager::is_server_running(const std::string& server_id) {
    std::string pid_file = "/var/run/openvpn/openvpn-" + server_id + ".pid";

    if (!file_exists(pid_file)) {
        return false;
    }

    std::string pid = read_file(pid_file);
    if (pid.empty()) {
        return false;
    }

    // Remove newline
    pid.erase(pid.find_last_not_of(" \n\r\t") + 1);

    std::string check_cmd = "kill -0 " + pid + " 2>/dev/null";
    return (system(check_cmd.c_str()) == 0);
}

// Management interface operations
bool OpenVPNManager::enable_management_interface(const std::string& server_id) {
    if (!server_exists(server_id)) {
        print_colored("Server '" + server_id + "' not found", COLOR_RED);
        return false;
    }

    std::string config_file = base_dir + "/" + server_id + "/config/server.conf";
    std::string content = read_file(config_file);

    if (content.empty()) {
        return false;
    }

    // Check if management interface is already enabled
    if (content.find("management ") != std::string::npos) {
        return true; // Already enabled
    }

    // Load server configuration to get port
    std::string server_config_file = base_dir + "/" + server_id + "/config.conf";
    auto config = parse_config_file(server_config_file);
    int server_port = std::stoi(config.count("SERVER_PORT") ? config["SERVER_PORT"] : "1194");
    int mgmt_port = server_port + 1000;

    // Add management interface configuration
    content += "\n# Management Interface\n";
    content += "management 127.0.0.1 " + std::to_string(mgmt_port) + "\n";
    content += "management-log-cache 100\n";

    return write_file(config_file, content);
}

bool OpenVPNManager::disable_management_interface(const std::string& server_id) {
    if (!server_exists(server_id)) {
        print_colored("Server '" + server_id + "' not found", COLOR_RED);
        return false;
    }

    std::string config_file = base_dir + "/" + server_id + "/config/server.conf";
    std::string content = read_file(config_file);

    if (content.empty()) {
        return false;
    }

    // Remove management interface lines
    std::stringstream ss(content);
    std::string line;
    std::stringstream new_content;

    while (std::getline(ss, line)) {
        if (line.find("management ") == std::string::npos && 
            line.find("management-log-cache") == std::string::npos) {
            new_content << line << "\n";
        }
    }

    return write_file(config_file, new_content.str());
}

std::string OpenVPNManager::send_management_command(const std::string& server_id, const std::string& command) {
    if (!server_exists(server_id) || !is_server_running(server_id)) {
        return "";
    }

    // Load server configuration to get management port
    std::string server_config_file = base_dir + "/" + server_id + "/config.conf";
    auto config = parse_config_file(server_config_file);
    int server_port = std::stoi(config.count("SERVER_PORT") ? config["SERVER_PORT"] : "1194");
    int mgmt_port = server_port + 1000;

    // Send command via telnet to management interface
    std::string cmd = "echo '" + command + "' | timeout 5 telnet 127.0.0.1 " + std::to_string(mgmt_port) + " 2>/dev/null | tail -n +2";
    return execute_command(cmd);
}

// Monitoring operations
std::vector<std::string> OpenVPNManager::get_connected_clients(const std::string& server_id) {
    std::vector<std::string> clients;

    if (!is_server_running(server_id)) {
        return clients;
    }

    std::string status = send_management_command(server_id, "status 2");
    if (status.empty()) {
        return clients;
    }

    std::istringstream ss(status);
    std::string line;
    bool in_client_list = false;

    while (std::getline(ss, line)) {
        if (line.find("CLIENT_LIST") != std::string::npos) {
            in_client_list = true;
            continue;
        }

        if (in_client_list && line.find("ROUTING_TABLE") != std::string::npos) {
            break;
        }

        if (in_client_list && !line.empty() && line != "END") {
            // Parse client info: CLIENT_LIST,name,real_address,virtual_address,bytes_received,bytes_sent,connected_since
            auto parts = split_string(line, ',');
            if (parts.size() > 1) {
                clients.push_back(parts[1]); // Client name
            }
        }
    }

    return clients;
}

std::map<std::string, std::string> OpenVPNManager::get_server_status(const std::string& server_id) {
    std::map<std::string, std::string> status;

    if (!server_exists(server_id)) {
        status["error"] = "Server not found";
        return status;
    }

    status["server_id"] = server_id;
    status["running"] = is_server_running(server_id) ? "yes" : "no";

    if (!is_server_running(server_id)) {
        return status;
    }

    // Get basic info from management interface
    std::string version = send_management_command(server_id, "version");
    std::string state = send_management_command(server_id, "state");
    std::string clients_status = send_management_command(server_id, "status 2");

    status["version"] = version;
    status["state"] = state;

    // Count connected clients
    auto clients = get_connected_clients(server_id);
    status["connected_clients"] = std::to_string(clients.size());

    return status;
}

std::string OpenVPNManager::get_server_logs(const std::string& server_id, int lines) {
    if (!server_exists(server_id)) {
        return "";
    }

    std::string log_file = base_dir + "/" + server_id + "/logs/openvpn.log";
    if (!file_exists(log_file)) {
        return "";
    }

    std::string cmd = "tail -n " + std::to_string(lines) + " " + log_file;
    return execute_command(cmd);
}

bool OpenVPNManager::monitor_server_events(const std::string& server_id) {
    if (!server_exists(server_id) || !is_server_running(server_id)) {
        print_colored("Server '" + server_id + "' not found or not running", COLOR_RED);
        return false;
    }

    print_colored("Monitoring events for server '" + server_id + "' (Press Ctrl+C to stop)...", COLOR_GREEN);

    std::string log_file = base_dir + "/" + server_id + "/logs/openvpn.log";
    if (!file_exists(log_file)) {
        print_colored("Log file not found", COLOR_RED);
        return false;
    }

    // Use tail -f to monitor the log file in real-time
    std::string cmd = "tail -f " + log_file;
    system(cmd.c_str());

    return true;
}