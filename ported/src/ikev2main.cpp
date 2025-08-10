
#include <iostream>
#include <string>
#include <vector>
#include <unistd.h>
#include "ikev2_manager.h"
#include "colors.h"

void print_usage(const std::string& program_name) {
    std::cout << "IKEv2 strongSwan Manager CLI - Complete Server and Client Management\n";
    std::cout << "================================================================\n\n";
    std::cout << "Usage: " << program_name << " [OPTIONS] COMMAND [ARGS]\n\n";
    std::cout << "Server Management Commands:\n";
    std::cout << "  install-server <config_file>           Install new IKEv2 server from config\n";
    std::cout << "  remove-server <server_id> [--force]    Remove IKEv2 server\n";
    std::cout << "  purge-all [--force]                    Remove all IKEv2 servers\n";
    std::cout << "  list-servers                           List all available IKEv2 servers\n\n";
    std::cout << "Server Control Commands:\n";
    std::cout << "  start-server <server_id>               Start IKEv2 server\n";
    std::cout << "  stop-server <server_id>                Stop IKEv2 server\n";
    std::cout << "  restart-server <server_id>             Restart IKEv2 server\n";
    std::cout << "  status-server <server_id>              Show server status and connected clients\n\n";
    std::cout << "Server Monitoring Commands:\n";
    std::cout << "  monitor-server <server_id>             Monitor server events in real-time\n";
    std::cout << "  show-clients <server_id>               Show currently connected clients\n";
    std::cout << "  show-logs <server_id> [lines]          Show server logs (default: 100 lines)\n\n";
    std::cout << "Client Management Commands:\n";
    std::cout << "  list-clients <server_id>               List clients for specified server\n";
    std::cout << "  create-client <server_id> <client_name> Create new client configuration\n";
    std::cout << "  revoke-client <server_id> <client_name> Revoke client certificate\n\n";
    std::cout << "General Commands:\n";
    std::cout << "  help                                   Show this help message\n\n";
    std::cout << "Configuration File Format (.conf):\n";
    std::cout << "  SERVER_ID=ikev2-server1\n";
    std::cout << "  SERVER_IP=192.168.1.100\n";
    std::cout << "  CLIENT_NET=10.10.0.0/24\n";
    std::cout << "  DNS_SERVER1=8.8.8.8\n";
    std::cout << "  DNS_SERVER2=8.8.4.4\n";
    std::cout << "  AUTH_METHOD=eap-mschapv2               # psk, cert, or eap-mschapv2\n";
    std::cout << "  AUTO_START=true                       # Auto-start server after installation\n";
    std::cout << "  ENABLE_MANAGEMENT=true                # Enable management interface\n\n";
    std::cout << "Examples:\n";
    std::cout << "  " << program_name << " install-server ikev2-server1.conf\n";
    std::cout << "  " << program_name << " list-servers\n";
    std::cout << "  " << program_name << " start-server ikev2-server1\n";
    std::cout << "  " << program_name << " status-server ikev2-server1\n";
    std::cout << "  " << program_name << " monitor-server ikev2-server1\n";
    std::cout << "  " << program_name << " show-clients ikev2-server1\n";
    std::cout << "  " << program_name << " list-clients ikev2-server1\n";
    std::cout << "  " << program_name << " create-client ikev2-server1 john-phone\n";
    std::cout << "  " << program_name << " revoke-client ikev2-server1 john-phone\n";
    std::cout << "  " << program_name << " remove-server ikev2-server1\n";
    std::cout << "  " << program_name << " purge-all --force\n\n";
    std::cout << "Note: Server management commands must be run as root.\n";
    std::cout << "IKEv2 uses strongSwan IPSec implementation with certificate-based authentication.\n";
}

void check_root_privileges() {
    if (getuid() != 0) {
        std::cout << COLOR_RED << "[ERROR]" << COLOR_RESET << " This program must be run as root\n";
        std::cout << "Please run with sudo or as the root user.\n";
        exit(1);
    }
}

void install_server_command(IKEv2Manager& manager, const std::string& config_file) {
    check_root_privileges();
    
    std::cout << COLOR_GREEN << "[INFO]" << COLOR_RESET << " Installing IKEv2 server from: " << config_file << "\n\n";
    
    IKEv2ServerConfig config = manager.load_server_config_from_file(config_file);
    
    if (config.server_id.empty()) {
        std::cout << COLOR_RED << "[ERROR]" << COLOR_RESET << " Failed to load configuration from: " << config_file << "\n";
        return;
    }
    
    bool success = manager.install_server(config);
    
    if (success) {
        std::cout << "\n" << COLOR_GREEN << "[SUCCESS]" << COLOR_RESET << " IKEv2 server installed successfully!\n\n";
        
        std::cout << "===============================================\n";
        std::cout << "IKEv2 Server Installation Summary:\n";
        std::cout << "===============================================\n";
        std::cout << "Server ID: " << config.server_id << "\n";
        std::cout << "Server IP: " << config.server_ip << "\n";
        std::cout << "Client Network: " << config.client_net << "\n";
        std::cout << "Authentication: " << config.auth_method << "\n";
        std::cout << "DNS Servers: " << config.dns_server1 << ", " << config.dns_server2 << "\n\n";
        
        std::cout << "Management Commands:\n";
        std::cout << "  Start:   systemctl start ikev2-server-" << config.server_id << "\n";
        std::cout << "  Stop:    systemctl stop ikev2-server-" << config.server_id << "\n";
        std::cout << "  Status:  systemctl status ikev2-server-" << config.server_id << "\n";
        std::cout << "  Enable:  systemctl enable ikev2-server-" << config.server_id << "\n\n";
        
        std::cout << "Next Steps:\n";
        std::cout << "1. Server should be " << (config.auto_start ? "already running" : "ready to start") << "\n";
        std::cout << "2. Create clients: ikev2-manager create-client " << config.server_id << " <client_name>\n";
        std::cout << "3. Monitor logs: tail -f /etc/ikev2-servers/" << config.server_id << "/logs/charon.log\n";
        std::cout << "4. Check IPSec status: ipsec status\n";
    } else {
        std::cout << "\n" << COLOR_RED << "[FAILED]" << COLOR_RESET << " Failed to install IKEv2 server.\n";
    }
}

void list_servers_command(IKEv2Manager& manager) {
    std::cout << COLOR_GREEN << "[INFO]" << COLOR_RESET << " Listing available IKEv2 servers...\n\n";
    
    std::vector<IKEv2ServerInfo> servers = manager.list_servers();
    
    if (servers.empty()) {
        std::cout << "No IKEv2 servers found.\n";
        std::cout << "Use 'install-server <config_file>' to create servers first.\n";
        return;
    }
    
    std::cout << "Available IKEv2 Servers:\n";
    std::cout << "========================\n";
    
    for (const auto& server : servers) {
        manager.print_server_summary(server);
    }
    
    std::cout << "Total servers: " << servers.size() << "\n";
}

void start_server_command(IKEv2Manager& manager, const std::string& server_id) {
    check_root_privileges();
    std::cout << COLOR_GREEN << "[INFO]" << COLOR_RESET << " Starting IKEv2 server '" << server_id << "'...\n\n";
    
    bool success = manager.start_server(server_id);
    
    if (success) {
        std::cout << "\n" << COLOR_GREEN << "[SUCCESS]" << COLOR_RESET << " Server '" << server_id << "' started successfully!\n";
        std::cout << "Check status with: systemctl status ikev2-server-" << server_id << "\n";
        std::cout << "View IPSec connections: ipsec status\n";
    } else {
        std::cout << "\n" << COLOR_RED << "[FAILED]" << COLOR_RESET << " Failed to start server.\n";
    }
}

void stop_server_command(IKEv2Manager& manager, const std::string& server_id) {
    check_root_privileges();
    std::cout << COLOR_GREEN << "[INFO]" << COLOR_RESET << " Stopping IKEv2 server '" << server_id << "'...\n\n";
    
    bool success = manager.stop_server(server_id);
    
    if (success) {
        std::cout << "\n" << COLOR_GREEN << "[SUCCESS]" << COLOR_RESET << " Server '" << server_id << "' stopped successfully!\n";
    } else {
        std::cout << "\n" << COLOR_RED << "[FAILED]" << COLOR_RESET << " Failed to stop server.\n";
    }
}

void restart_server_command(IKEv2Manager& manager, const std::string& server_id) {
    check_root_privileges();
    std::cout << COLOR_GREEN << "[INFO]" << COLOR_RESET << " Restarting IKEv2 server '" << server_id << "'...\n\n";
    
    bool success = manager.restart_server(server_id);
    
    if (success) {
        std::cout << "\n" << COLOR_GREEN << "[SUCCESS]" << COLOR_RESET << " Server '" << server_id << "' restarted successfully!\n";
    } else {
        std::cout << "\n" << COLOR_RED << "[FAILED]" << COLOR_RESET << " Failed to restart server.\n";
    }
}

void status_server_command(IKEv2Manager& manager, const std::string& server_id) {
    std::cout << COLOR_GREEN << "[INFO]" << COLOR_RESET << " Getting status for IKEv2 server '" << server_id << "'...\n\n";
    
    auto status = manager.get_server_status(server_id);
    
    if (status.count("error")) {
        std::cout << COLOR_RED << "[ERROR]" << COLOR_RESET << " " << status["error"] << "\n";
        return;
    }
    
    std::cout << "IKEv2 Server Status for '" << server_id << "':\n";
    std::cout << "====================================\n";
    std::cout << "Running: " << (status["running"] == "yes" ? COLOR_GREEN + "Yes" + COLOR_RESET : COLOR_RED + "No" + COLOR_RESET) << "\n";
    
    if (status["running"] == "yes") {
        std::cout << "Connected Clients: " << status["connected_clients"] << "\n";
        std::cout << "strongSwan Version: " << status["version"] << "\n";
        std::cout << "IPSec State: " << status["state"] << "\n";
    }
    std::cout << "\n";
    
    // Show systemd status
    std::string systemctl_cmd = "systemctl status ikev2-server-" + server_id + " --no-pager -l";
    std::cout << "systemd Service Status:\n";
    std::cout << "=======================\n";
    system(systemctl_cmd.c_str());
}

void create_client_command(IKEv2Manager& manager, const std::string& server_id, const std::string& client_name) {
    std::cout << COLOR_GREEN << "[INFO]" << COLOR_RESET << " Creating IKEv2 client '" << client_name << "' for server '" << server_id << "'...\n\n";
    
    bool success = manager.create_client(server_id, client_name);
    
    if (success) {
        std::cout << "\n" << COLOR_GREEN << "[SUCCESS]" << COLOR_RESET << " IKEv2 client configuration created successfully!\n\n";
        
        IKEv2ServerInfo server = manager.get_server_info(server_id);
        std::string client_dir = "/etc/ikev2-servers/" + server_id + "/clients/" + client_name;
        
        std::cout << "===============================================\n";
        std::cout << "IKEv2 Client Configuration Summary:\n";
        std::cout << "===============================================\n";
        std::cout << "Server ID: " << server.server_id << "\n";
        std::cout << "Server IP: " << server.server_ip << "\n";
        std::cout << "Client Name: " << client_name << "\n";
        std::cout << "Client Network: " << server.client_net << "\n";
        std::cout << "Authentication: " << server.auth_method << "\n\n";
        
        std::cout << "Security Features:\n";
        std::cout << "  - Protocol: IKEv2 with IPSec\n";
        std::cout << "  - Encryption: AES-256\n";
        std::cout << "  - Authentication: RSA certificates\n";
        std::cout << "  - Perfect Forward Secrecy: Yes\n";
        std::cout << "  - Key Exchange: DH Group 14+\n\n";
        
        std::cout << "Files created in " << client_dir << "/:\n";
        std::cout << "  - " << client_name << ".p12 (Certificate bundle for most devices)\n";
        std::cout << "  - " << client_name << ".mobileconfig (iOS/macOS profile)\n";
        std::cout << "  - " << client_name << "-cert.pem (Client certificate)\n";
        std::cout << "  - " << client_name << "-key.pem (Client private key)\n";
        std::cout << "  - ca-cert.pem (CA certificate)\n";
        std::cout << "  - README.txt (Setup instructions)\n\n";
        
        std::cout << "Platform Instructions:\n";
        std::cout << "  iOS/macOS: Import .mobileconfig file\n";
        std::cout << "  Android: Import .p12 certificate bundle\n";
        std::cout << "  Windows: Import .p12 certificate bundle\n";
        std::cout << "  Linux: Use strongSwan with certificate files\n\n";
        
        std::cout << COLOR_YELLOW << "[WARNING]" << COLOR_RESET << " Keep the private key secure and never share it!\n";
        std::cout << COLOR_GREEN << "[INFO]" << COLOR_RESET << " Client can now connect to IKEv2 server '" << server_id << "'!\n";
    } else {
        std::cout << "\n" << COLOR_RED << "[FAILED]" << COLOR_RESET << " Failed to create client configuration.\n";
    }
}

void monitor_server_command(IKEv2Manager& manager, const std::string& server_id) {
    std::cout << COLOR_GREEN << "[INFO]" << COLOR_RESET << " Starting real-time monitoring for IKEv2 server '" << server_id << "'...\n\n";
    std::cout << "Press Ctrl+C to stop monitoring.\n";
    std::cout << "================================\n\n";
    
    manager.monitor_server_events(server_id);
}

int main(int argc, char* argv[]) {
    std::string program_name = argv[0];
    
    if (argc < 2) {
        print_usage(program_name);
        return 1;
    }
    
    std::string command = argv[1];
    
    if (command == "help" || command == "--help" || command == "-h") {
        print_usage(program_name);
        return 0;
    }
    
    IKEv2Manager manager;
    
    try {
        if (command == "install-server") {
            if (argc != 3) {
                std::cout << COLOR_RED << "[ERROR]" << COLOR_RESET << " Missing config file argument\n";
                std::cout << "Usage: " << program_name << " install-server <config_file>\n";
                return 1;
            }
            install_server_command(manager, argv[2]);
        }
        else if (command == "remove-server") {
            if (argc < 3) {
                std::cout << COLOR_RED << "[ERROR]" << COLOR_RESET << " Missing server_id argument\n";
                std::cout << "Usage: " << program_name << " remove-server <server_id> [--force]\n";
                return 1;
            }
            bool force = (argc > 3 && std::string(argv[3]) == "--force");
            check_root_privileges();
            bool success = manager.remove_server(argv[2], force);
            if (success) {
                std::cout << COLOR_GREEN << "[SUCCESS]" << COLOR_RESET << " Server removed successfully!\n";
            } else {
                std::cout << COLOR_RED << "[FAILED]" << COLOR_RESET << " Failed to remove server.\n";
            }
        }
        else if (command == "purge-all") {
            bool force = (argc > 2 && std::string(argv[2]) == "--force");
            check_root_privileges();
            bool success = manager.purge_all_servers(force);
            if (success) {
                std::cout << COLOR_GREEN << "[SUCCESS]" << COLOR_RESET << " All servers purged!\n";
            } else {
                std::cout << COLOR_RED << "[FAILED]" << COLOR_RESET << " Failed to purge servers.\n";
            }
        }
        else if (command == "list-servers") {
            list_servers_command(manager);
        }
        else if (command == "list-clients") {
            if (argc != 3) {
                std::cout << COLOR_RED << "[ERROR]" << COLOR_RESET << " Missing server_id argument\n";
                std::cout << "Usage: " << program_name << " list-clients <server_id>\n";
                return 1;
            }
            // Implementation for list_clients_command would go here
            std::cout << COLOR_BLUE << "[INFO]" << COLOR_RESET << " Listing clients for server '" << argv[2] << "'...\n";
            auto clients = manager.list_clients(argv[2]);
            std::cout << "Total clients: " << clients.size() << "\n";
        }
        else if (command == "create-client") {
            if (argc != 4) {
                std::cout << COLOR_RED << "[ERROR]" << COLOR_RESET << " Missing arguments\n";
                std::cout << "Usage: " << program_name << " create-client <server_id> <client_name>\n";
                return 1;
            }
            create_client_command(manager, argv[2], argv[3]);
        }
        else if (command == "revoke-client") {
            if (argc != 4) {
                std::cout << COLOR_RED << "[ERROR]" << COLOR_RESET << " Missing arguments\n";
                std::cout << "Usage: " << program_name << " revoke-client <server_id> <client_name>\n";
                return 1;
            }
            std::cout << COLOR_GREEN << "[INFO]" << COLOR_RESET << " Revoking client '" << argv[3] << "' from server '" << argv[2] << "'...\n";
            bool success = manager.revoke_client(argv[2], argv[3]);
            if (success) {
                std::cout << COLOR_GREEN << "[SUCCESS]" << COLOR_RESET << " Client revoked successfully!\n";
            } else {
                std::cout << COLOR_RED << "[FAILED]" << COLOR_RESET << " Failed to revoke client.\n";
            }
        }
        else if (command == "start-server") {
            if (argc != 3) {
                std::cout << COLOR_RED << "[ERROR]" << COLOR_RESET << " Missing server_id argument\n";
                std::cout << "Usage: " << program_name << " start-server <server_id>\n";
                return 1;
            }
            start_server_command(manager, argv[2]);
        }
        else if (command == "stop-server") {
            if (argc != 3) {
                std::cout << COLOR_RED << "[ERROR]" << COLOR_RESET << " Missing server_id argument\n";
                std::cout << "Usage: " << program_name << " stop-server <server_id>\n";
                return 1;
            }
            stop_server_command(manager, argv[2]);
        }
        else if (command == "restart-server") {
            if (argc != 3) {
                std::cout << COLOR_RED << "[ERROR]" << COLOR_RESET << " Missing server_id argument\n";
                std::cout << "Usage: " << program_name << " restart-server <server_id>\n";
                return 1;
            }
            restart_server_command(manager, argv[2]);
        }
        else if (command == "status-server") {
            if (argc != 3) {
                std::cout << COLOR_RED << "[ERROR]" << COLOR_RESET << " Missing server_id argument\n";
                std::cout << "Usage: " << program_name << " status-server <server_id>\n";
                return 1;
            }
            status_server_command(manager, argv[2]);
        }
        else if (command == "monitor-server") {
            if (argc != 3) {
                std::cout << COLOR_RED << "[ERROR]" << COLOR_RESET << " Missing server_id argument\n";
                std::cout << "Usage: " << program_name << " monitor-server <server_id>\n";
                return 1;
            }
            monitor_server_command(manager, argv[2]);
        }
        else if (command == "show-clients") {
            if (argc != 3) {
                std::cout << COLOR_RED << "[ERROR]" << COLOR_RESET << " Missing server_id argument\n";
                std::cout << "Usage: " << program_name << " show-clients <server_id>\n";
                return 1;
            }
            auto clients = manager.get_connected_clients(argv[2]);
            std::cout << "Connected clients: " << clients.size() << "\n";
            for (const auto& client : clients) {
                std::cout << "  - " << client << "\n";
            }
        }
        else if (command == "show-logs") {
            if (argc < 3) {
                std::cout << COLOR_RED << "[ERROR]" << COLOR_RESET << " Missing server_id argument\n";
                std::cout << "Usage: " << program_name << " show-logs <server_id> [lines]\n";
                return 1;
            }
            int lines = (argc > 3) ? std::atoi(argv[3]) : 100;
            std::string logs = manager.get_server_logs(argv[2], lines);
            std::cout << "Server Logs (last " << lines << " lines):\n";
            std::cout << "=====================================\n";
            std::cout << logs << "\n";
        }
        else {
            std::cout << COLOR_RED << "[ERROR]" << COLOR_RESET << " Unknown command: " << command << "\n\n";
            print_usage(program_name);
            return 1;
        }
    }
    catch (const std::exception& e) {
        std::cout << COLOR_RED << "[ERROR]" << COLOR_RESET << " An error occurred: " << e.what() << "\n";
        return 1;
    }
    
    return 0;
}
