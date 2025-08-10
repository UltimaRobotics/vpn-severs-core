
#include <iostream>
#include <string>
#include <vector>
#include <unistd.h>
#include "openvpn_manager.h"

void print_usage(const std::string& program_name) {
    std::cout << "OpenVPN Manager CLI - Complete Server and Client Management\n";
    std::cout << "=========================================================\n\n";
    std::cout << "Usage: " << program_name << " [OPTIONS] COMMAND [ARGS]\n\n";
    std::cout << "Server Management Commands:\n";
    std::cout << "  install-server <config_file>           Install new OpenVPN server from config\n";
    std::cout << "  remove-server <server_id> [--force]    Remove OpenVPN server\n";
    std::cout << "  purge-all [--force]                    Remove all OpenVPN servers\n";
    std::cout << "  list-servers                           List all available OpenVPN servers\n\n";
    std::cout << "Server Control Commands:\n";
    std::cout << "  start-server <server_id>               Start OpenVPN server\n";
    std::cout << "  stop-server <server_id>                Stop OpenVPN server\n";
    std::cout << "  restart-server <server_id>             Restart OpenVPN server\n";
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
    std::cout << "  SERVER_ID=server1\n";
    std::cout << "  SERVER_IP=192.168.1.100\n";
    std::cout << "  SERVER_PORT=1194\n";
    std::cout << "  CLIENT_NET=10.8.1.0/24\n";
    std::cout << "  DNS_SERVER1=8.8.8.8\n";
    std::cout << "  DNS_SERVER2=8.8.4.4\n";
    std::cout << "  PROTOCOL=udp\n";
    std::cout << "  AUTO_START=true                       # Auto-start server after installation\n";
    std::cout << "  ENABLE_MANAGEMENT=true                # Enable management interface\n\n";
    std::cout << "Examples:\n";
    std::cout << "  " << program_name << " install-server server1.conf\n";
    std::cout << "  " << program_name << " list-servers\n";
    std::cout << "  " << program_name << " start-server server1\n";
    std::cout << "  " << program_name << " status-server server1\n";
    std::cout << "  " << program_name << " monitor-server server1\n";
    std::cout << "  " << program_name << " show-clients server1\n";
    std::cout << "  " << program_name << " list-clients server1\n";
    std::cout << "  " << program_name << " create-client server1 john-laptop\n";
    std::cout << "  " << program_name << " revoke-client server1 john-laptop\n";
    std::cout << "  " << program_name << " remove-server server1\n";
    std::cout << "  " << program_name << " purge-all --force\n\n";
    std::cout << "Note: Server management commands must be run as root.\n";
}

void check_root_privileges() {
    if (getuid() != 0) {
        std::cout << COLOR_RED << "[ERROR]" << COLOR_RESET << " This program must be run as root\n";
        std::cout << "Please run with sudo or as the root user.\n";
        exit(1);
    }
}

void install_server_command(OpenVPNManager& manager, const std::string& config_file) {
    check_root_privileges();
    
    std::cout << COLOR_GREEN << "[INFO]" << COLOR_RESET << " Installing OpenVPN server from: " << config_file << "\n\n";
    
    ServerConfig config = manager.load_server_config_from_file(config_file);
    
    if (config.server_id.empty()) {
        std::cout << COLOR_RED << "[ERROR]" << COLOR_RESET << " Failed to load configuration from: " << config_file << "\n";
        return;
    }
    
    bool success = manager.install_server(config);
    
    if (success) {
        std::cout << "\n" << COLOR_GREEN << "[SUCCESS]" << COLOR_RESET << " OpenVPN server installed successfully!\n\n";
        
        std::cout << "===============================================\n";
        std::cout << "Server Installation Summary:\n";
        std::cout << "===============================================\n";
        std::cout << "Server ID: " << config.server_id << "\n";
        std::cout << "Server IP: " << config.server_ip << "\n";
        std::cout << "Server Port: " << config.server_port << "\n";
        std::cout << "Protocol: " << config.protocol << "\n";
        std::cout << "Client Network: " << config.client_net << "\n";
        std::cout << "DNS Servers: " << config.dns_server1 << ", " << config.dns_server2 << "\n\n";
        
        std::cout << "Management Commands:\n";
        std::cout << "  Start:   systemctl start openvpn-server-" << config.server_id << "\n";
        std::cout << "  Stop:    systemctl stop openvpn-server-" << config.server_id << "\n";
        std::cout << "  Status:  systemctl status openvpn-server-" << config.server_id << "\n";
        std::cout << "  Enable:  systemctl enable openvpn-server-" << config.server_id << "\n\n";
        
        std::cout << "Next Steps:\n";
        std::cout << "1. Start the server: systemctl start openvpn-server-" << config.server_id << "\n";
        std::cout << "2. Create clients: " << "openvpn-manager create-client " << config.server_id << " <client_name>\n";
        std::cout << "3. Monitor logs: tail -f /etc/openvpn-servers/" << config.server_id << "/logs/openvpn.log\n";
    } else {
        std::cout << "\n" << COLOR_RED << "[FAILED]" << COLOR_RESET << " Failed to install OpenVPN server.\n";
    }
}

void remove_server_command(OpenVPNManager& manager, const std::string& server_id, bool force) {
    check_root_privileges();
    
    std::cout << COLOR_GREEN << "[INFO]" << COLOR_RESET << " Removing OpenVPN server '" << server_id << "'...\n\n";
    
    bool success = manager.remove_server(server_id, force);
    
    if (success) {
        std::cout << "\n" << COLOR_GREEN << "[SUCCESS]" << COLOR_RESET << " Server '" << server_id << "' removed successfully!\n";
    } else {
        std::cout << "\n" << COLOR_RED << "[FAILED]" << COLOR_RESET << " Failed to remove server.\n";
    }
}

void purge_all_command(OpenVPNManager& manager, bool force) {
    check_root_privileges();
    
    std::cout << COLOR_GREEN << "[INFO]" << COLOR_RESET << " Purging all OpenVPN servers...\n\n";
    
    bool success = manager.purge_all_servers(force);
    
    if (success) {
        std::cout << "\n" << COLOR_GREEN << "[SUCCESS]" << COLOR_RESET << " All OpenVPN servers purged successfully!\n";
    } else {
        std::cout << "\n" << COLOR_RED << "[FAILED]" << COLOR_RESET << " Failed to purge servers.\n";
    }
}

void list_servers_command(OpenVPNManager& manager) {
    std::cout << COLOR_GREEN << "[INFO]" << COLOR_RESET << " Listing available OpenVPN servers...\n\n";
    
    std::vector<ServerInfo> servers = manager.list_servers();
    
    if (servers.empty()) {
        std::cout << "No OpenVPN servers found.\n";
        std::cout << "Use 'install-server <config_file>' to create servers first.\n";
        return;
    }
    
    std::cout << "Available OpenVPN Servers:\n";
    std::cout << "==========================\n";
    
    for (const auto& server : servers) {
        manager.print_server_summary(server);
    }
    
    std::cout << "Total servers: " << servers.size() << "\n";
}

void list_clients_command(OpenVPNManager& manager, const std::string& server_id) {
    if (!manager.server_exists(server_id)) {
        std::cout << COLOR_RED << "[ERROR]" << COLOR_RESET << " Server '" << server_id << "' not found\n\n";
        std::cout << "Available servers:\n";
        list_servers_command(manager);
        return;
    }
    
    std::cout << COLOR_GREEN << "[INFO]" << COLOR_RESET << " Listing clients for server '" << server_id << "'...\n\n";
    
    std::vector<ClientInfo> clients = manager.list_clients(server_id);
    
    std::cout << "Clients for server '" << server_id << "':\n";
    std::cout << "================================\n";
    
    if (clients.empty()) {
        std::cout << "No clients found for this server.\n";
        std::cout << "Use create-client command to add clients.\n";
        return;
    }
    
    for (const auto& client : clients) {
        manager.print_client_summary(client);
    }
    
    std::cout << "\nTotal clients: " << clients.size() << "\n";
}

void create_client_command(OpenVPNManager& manager, const std::string& server_id, const std::string& client_name) {
    std::cout << COLOR_GREEN << "[INFO]" << COLOR_RESET << " Creating client '" << client_name << "' for server '" << server_id << "'...\n\n";
    
    bool success = manager.create_client(server_id, client_name);
    
    if (success) {
        std::cout << "\n" << COLOR_GREEN << "[SUCCESS]" << COLOR_RESET << " Client configuration created successfully!\n\n";
        
        ServerInfo server = manager.get_server_info(server_id);
        std::string client_dir = "/etc/openvpn-servers/" + server_id + "/clients/" + client_name;
        
        std::cout << "===============================================\n";
        std::cout << "Client Configuration Summary:\n";
        std::cout << "===============================================\n";
        std::cout << "Server ID: " << server.server_id << "\n";
        std::cout << "Server IP: " << server.server_ip << "\n";
        std::cout << "Server Port: " << server.server_port << "\n";
        std::cout << "Protocol: " << server.protocol << "\n";
        std::cout << "Client Name: " << client_name << "\n";
        std::cout << "Client Network: " << server.client_net << "\n\n";
        
        std::cout << "Security Features:\n";
        std::cout << "  - Encryption: AES-256-GCM (enhanced)\n";
        std::cout << "  - Authentication: SHA256\n";
        std::cout << "  - TLS-Crypt: Enabled\n";
        std::cout << "  - Min TLS Version: 1.2\n";
        std::cout << "  - Key Size: 2048-bit RSA\n";
        std::cout << "  - Unique tunnel device names\n\n";
        
        std::cout << "Files created in " << client_dir << "/:\n";
        std::cout << "  - " << client_name << ".ovpn (Complete configuration - recommended)\n";
        std::cout << "  - " << client_name << ".conf (Basic configuration)\n";
        std::cout << "  - ca.crt (CA certificate)\n";
        std::cout << "  - " << client_name << ".crt (Client certificate)\n";
        std::cout << "  - " << client_name << ".key (Client private key)\n";
        std::cout << "  - ta.key (TLS-Crypt authentication key)\n";
        std::cout << "  - README.txt (Setup instructions)\n\n";
        
        std::cout << COLOR_YELLOW << "[WARNING]" << COLOR_RESET << " Keep the private key secure and never share it!\n";
        std::cout << COLOR_GREEN << "[INFO]" << COLOR_RESET << " Client can now connect to server '" << server_id << "'!\n";
    } else {
        std::cout << "\n" << COLOR_RED << "[FAILED]" << COLOR_RESET << " Failed to create client configuration.\n";
    }
}

void revoke_client_command(OpenVPNManager& manager, const std::string& server_id, const std::string& client_name) {
    std::cout << COLOR_GREEN << "[INFO]" << COLOR_RESET << " Revoking client '" << client_name << "' from server '" << server_id << "'...\n\n";
    
    // Confirmation prompt
    std::cout << COLOR_YELLOW << "[WARNING]" << COLOR_RESET << " This will permanently revoke the client certificate and remove all configuration files.\n";
    std::cout << "Are you sure you want to revoke client '" << client_name << "'? (y/N): ";
    
    std::string confirmation;
    std::getline(std::cin, confirmation);
    
    if (confirmation != "y" && confirmation != "Y" && confirmation != "yes" && confirmation != "Yes") {
        std::cout << "Operation cancelled.\n";
        return;
    }
    
    bool success = manager.revoke_client(server_id, client_name);
    
    if (success) {
        std::cout << "\n" << COLOR_GREEN << "[SUCCESS]" << COLOR_RESET << " Client '" << client_name << "' revoked successfully!\n\n";
        std::cout << "The certificate has been added to the Certificate Revocation List (CRL).\n";
        std::cout << "All configuration files for this client have been removed.\n";
        std::cout << "The client can no longer connect to server '" << server_id << "'.\n";
    } else {
        std::cout << "\n" << COLOR_RED << "[FAILED]" << COLOR_RESET << " Failed to revoke client.\n";
    }
}

void start_server_command(OpenVPNManager& manager, const std::string& server_id) {
    std::cout << COLOR_GREEN << "[INFO]" << COLOR_RESET << " Starting OpenVPN server '" << server_id << "'...\n\n";
    
    bool success = manager.start_server(server_id);
    
    if (success) {
        std::cout << "\n" << COLOR_GREEN << "[SUCCESS]" << COLOR_RESET << " Server '" << server_id << "' started successfully!\n";
    } else {
        std::cout << "\n" << COLOR_RED << "[FAILED]" << COLOR_RESET << " Failed to start server.\n";
    }
}

void stop_server_command(OpenVPNManager& manager, const std::string& server_id) {
    std::cout << COLOR_GREEN << "[INFO]" << COLOR_RESET << " Stopping OpenVPN server '" << server_id << "'...\n\n";
    
    bool success = manager.stop_server(server_id);
    
    if (success) {
        std::cout << "\n" << COLOR_GREEN << "[SUCCESS]" << COLOR_RESET << " Server '" << server_id << "' stopped successfully!\n";
    } else {
        std::cout << "\n" << COLOR_RED << "[FAILED]" << COLOR_RESET << " Failed to stop server.\n";
    }
}

void restart_server_command(OpenVPNManager& manager, const std::string& server_id) {
    std::cout << COLOR_GREEN << "[INFO]" << COLOR_RESET << " Restarting OpenVPN server '" << server_id << "'...\n\n";
    
    bool success = manager.restart_server(server_id);
    
    if (success) {
        std::cout << "\n" << COLOR_GREEN << "[SUCCESS]" << COLOR_RESET << " Server '" << server_id << "' restarted successfully!\n";
    } else {
        std::cout << "\n" << COLOR_RED << "[FAILED]" << COLOR_RESET << " Failed to restart server.\n";
    }
}

void status_server_command(OpenVPNManager& manager, const std::string& server_id) {
    std::cout << COLOR_GREEN << "[INFO]" << COLOR_RESET << " Getting status for server '" << server_id << "'...\n\n";
    
    auto status = manager.get_server_status(server_id);
    
    if (status.count("error")) {
        std::cout << COLOR_RED << "[ERROR]" << COLOR_RESET << " " << status["error"] << "\n";
        return;
    }
    
    std::cout << "Server Status for '" << server_id << "':\n";
    std::cout << "============================\n";
    std::cout << "Running: " << (status["running"] == "yes" ? COLOR_GREEN + "Yes" + COLOR_RESET : COLOR_RED + "No" + COLOR_RESET) << "\n";
    
    if (status["running"] == "yes") {
        std::cout << "Connected Clients: " << status["connected_clients"] << "\n";
        std::cout << "Version: " << status["version"] << "\n";
        std::cout << "State: " << status["state"] << "\n";
    }
    std::cout << "\n";
}

void monitor_server_command(OpenVPNManager& manager, const std::string& server_id) {
    std::cout << COLOR_GREEN << "[INFO]" << COLOR_RESET << " Starting real-time monitoring for server '" << server_id << "'...\n\n";
    
    manager.monitor_server_events(server_id);
}

void show_clients_command(OpenVPNManager& manager, const std::string& server_id) {
    std::cout << COLOR_GREEN << "[INFO]" << COLOR_RESET << " Showing currently connected clients for server '" << server_id << "'...\n\n";
    
    auto clients = manager.get_connected_clients(server_id);
    
    if (clients.empty()) {
        std::cout << "No clients currently connected to server '" << server_id << "'.\n";
        return;
    }
    
    std::cout << "Currently Connected Clients for '" << server_id << "':\n";
    std::cout << "=============================================\n";
    
    for (const auto& client : clients) {
        std::cout << "  - " << client << "\n";
    }
    
    std::cout << "\nTotal connected clients: " << clients.size() << "\n";
}

void show_logs_command(OpenVPNManager& manager, const std::string& server_id, int lines) {
    std::cout << COLOR_GREEN << "[INFO]" << COLOR_RESET << " Showing last " << lines << " lines of logs for server '" << server_id << "'...\n\n";
    
    std::string logs = manager.get_server_logs(server_id, lines);
    
    if (logs.empty()) {
        std::cout << "No logs available for server '" << server_id << "'.\n";
        return;
    }
    
    std::cout << "Server Logs for '" << server_id << "' (last " << lines << " lines):\n";
    std::cout << "================================================\n";
    std::cout << logs << "\n";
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
    
    OpenVPNManager manager;
    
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
            remove_server_command(manager, argv[2], force);
        }
        else if (command == "purge-all") {
            bool force = (argc > 2 && std::string(argv[2]) == "--force");
            purge_all_command(manager, force);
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
            list_clients_command(manager, argv[2]);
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
            revoke_client_command(manager, argv[2], argv[3]);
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
            show_clients_command(manager, argv[2]);
        }
        else if (command == "show-logs") {
            if (argc < 3) {
                std::cout << COLOR_RED << "[ERROR]" << COLOR_RESET << " Missing server_id argument\n";
                std::cout << "Usage: " << program_name << " show-logs <server_id> [lines]\n";
                return 1;
            }
            int lines = (argc > 3) ? std::atoi(argv[3]) : 100;
            show_logs_command(manager, argv[2], lines);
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
