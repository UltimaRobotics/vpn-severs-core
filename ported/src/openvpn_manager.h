
#ifndef OPENVPN_MANAGER_H
#define OPENVPN_MANAGER_H

#include <string>
#include <vector>
#include <map>

// Structure to hold server information
struct ServerInfo {
    std::string server_id;
    std::string server_ip;
    int server_port;
    std::string client_net;
    std::string protocol;
    std::string dns_server1;
    std::string dns_server2;
    bool is_running;
};

// Structure to hold client information
struct ClientInfo {
    std::string client_name;
    std::string created_date;
    std::string cert_status;
};

// Structure to hold server configuration for installation
struct ServerConfig {
    std::string server_id;
    std::string server_ip;
    int server_port;
    std::string client_net;
    std::string dns_server1;
    std::string dns_server2;
    std::string protocol;
    bool auto_start = true;  // Auto-start server after creation
    bool enable_management = true;  // Enable management interface
};

class OpenVPNManager {
private:
    std::string base_dir;
    
    // Helper methods
    bool file_exists(const std::string& path);
    bool directory_exists(const std::string& path);
    std::string read_file(const std::string& path);
    bool write_file(const std::string& path, const std::string& content);
    std::vector<std::string> split_string(const std::string& str, char delimiter);
    std::string execute_command(const std::string& command);
    std::string get_current_timestamp();
    void print_colored(const std::string& message, const std::string& color);
    
    // Configuration parsing
    std::map<std::string, std::string> parse_config_file(const std::string& config_path);
    
    // Certificate operations
    bool generate_client_certificate(const std::string& server_id, const std::string& client_name);
    bool revoke_client_certificate(const std::string& server_id, const std::string& client_name);
    
    // Configuration file generation
    bool create_client_ovpn_file(const std::string& server_id, const std::string& client_name);
    bool create_client_conf_file(const std::string& server_id, const std::string& client_name);
    bool create_readme_file(const std::string& server_id, const std::string& client_name);
    
    // Client list management
    void update_client_list(const std::string& server_id, const std::string& client_name);
    void remove_from_client_list(const std::string& server_id, const std::string& client_name);
    
    // Server installation helpers
    bool check_root_privileges();
    bool check_system_requirements();
    bool is_containerized_environment();
    bool validate_port(int port);
    bool check_port_conflict(int port, const std::string& exclude_server = "");
    bool install_packages();
    bool create_server_structure(const ServerConfig& config);
    bool initialize_pki(const std::string& server_id);
    bool create_server_config(const ServerConfig& config);
    bool configure_firewall(const ServerConfig& config);
    bool create_management_scripts(const std::string& server_id);
    bool create_systemd_service(const std::string& server_id);
    
    // Server removal helpers
    bool stop_server_processes(const std::string& server_id);
    bool remove_systemd_service(const std::string& server_id);
    bool remove_firewall_rules(const std::string& server_id);
    bool remove_server_network_config(const std::string& server_id);
    bool remove_server_directory(const std::string& server_id);
    bool cleanup_kernel_modules();

public:
    OpenVPNManager(const std::string& base_directory = "/etc/openvpn-servers");
    
    // Server operations
    std::vector<ServerInfo> list_servers();
    bool server_exists(const std::string& server_id);
    ServerInfo get_server_info(const std::string& server_id);
    bool install_server(const ServerConfig& config);
    bool remove_server(const std::string& server_id, bool force = false);
    bool purge_all_servers(bool force = false);
    
    // Server control operations
    bool start_server(const std::string& server_id);
    bool stop_server(const std::string& server_id);
    bool restart_server(const std::string& server_id);
    bool is_server_running(const std::string& server_id);
    
    // Management interface operations
    bool enable_management_interface(const std::string& server_id);
    bool disable_management_interface(const std::string& server_id);
    std::string send_management_command(const std::string& server_id, const std::string& command);
    
    // Monitoring operations
    std::vector<std::string> get_connected_clients(const std::string& server_id);
    std::map<std::string, std::string> get_server_status(const std::string& server_id);
    std::string get_server_logs(const std::string& server_id, int lines = 100);
    bool monitor_server_events(const std::string& server_id);
    
    // Client operations
    std::vector<ClientInfo> list_clients(const std::string& server_id);
    bool client_exists(const std::string& server_id, const std::string& client_name);
    bool create_client(const std::string& server_id, const std::string& client_name);
    bool revoke_client(const std::string& server_id, const std::string& client_name);
    
    // Utility methods
    void print_server_summary(const ServerInfo& server);
    void print_client_summary(const ClientInfo& client);
    bool validate_client_name(const std::string& client_name);
    std::string generate_unique_tunnel_name(const std::string& server_id);
    bool validate_server_config(const ServerConfig& config);
    ServerConfig load_server_config_from_file(const std::string& config_file);
};

// Color constants
extern const std::string COLOR_RED;
extern const std::string COLOR_GREEN;
extern const std::string COLOR_YELLOW;
extern const std::string COLOR_BLUE;
extern const std::string COLOR_RESET;

#endif // OPENVPN_MANAGER_H
