
#ifndef IKEV2_MANAGER_H
#define IKEV2_MANAGER_H

#include <string>
#include <vector>
#include <map>

// Structure to hold IKEv2 server information
struct IKEv2ServerInfo {
    std::string server_id;
    std::string server_ip;
    std::string dns_server1;
    std::string dns_server2;
    std::string client_net;
    std::string auth_method; // PSK, cert, eap-mschapv2
    bool is_running;
};

// Structure to hold IKEv2 client information
struct IKEv2ClientInfo {
    std::string client_name;
    std::string created_date;
    std::string auth_method;
    std::string status;
};

// Structure to hold IKEv2 server configuration
struct IKEv2ServerConfig {
    std::string server_id;
    std::string server_ip;
    std::string dns_server1;
    std::string dns_server2;
    std::string client_net;
    std::string auth_method; // PSK, cert, eap-mschapv2
    bool auto_start = true;
    bool enable_management = true;
};

class IKEv2Manager {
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
    bool generate_server_certificate(const std::string& server_id);
    bool generate_client_certificate(const std::string& server_id, const std::string& client_name);
    bool revoke_client_certificate(const std::string& server_id, const std::string& client_name);
    
    // Configuration file generation
    bool create_client_config_files(const std::string& server_id, const std::string& client_name);
    bool create_client_p12_file(const std::string& server_id, const std::string& client_name);
    bool create_client_mobileconfig(const std::string& server_id, const std::string& client_name);
    bool create_readme_file(const std::string& server_id, const std::string& client_name);
    
    // Client list management
    void update_client_list(const std::string& server_id, const std::string& client_name);
    void remove_from_client_list(const std::string& server_id, const std::string& client_name);
    
    // Server installation helpers
    bool check_root_privileges();
    bool check_system_requirements();
    bool is_containerized_environment();
    bool install_packages();
    bool create_server_structure(const IKEv2ServerConfig& config);
    bool initialize_pki(const std::string& server_id);
    bool create_server_config(const IKEv2ServerConfig& config);
    bool configure_firewall(const IKEv2ServerConfig& config);
    bool create_management_scripts(const std::string& server_id);
    bool create_systemd_service(const std::string& server_id);
    
    // Server removal helpers
    bool stop_server_processes(const std::string& server_id);
    bool remove_systemd_service(const std::string& server_id);
    bool remove_firewall_rules(const std::string& server_id);
    bool remove_server_directory(const std::string& server_id);
    bool cleanup_kernel_modules();

public:
    IKEv2Manager(const std::string& base_directory = "/etc/ikev2-servers");
    
    // Server operations
    std::vector<IKEv2ServerInfo> list_servers();
    bool server_exists(const std::string& server_id);
    IKEv2ServerInfo get_server_info(const std::string& server_id);
    bool install_server(const IKEv2ServerConfig& config);
    bool remove_server(const std::string& server_id, bool force = false);
    bool purge_all_servers(bool force = false);
    
    // Server control operations
    bool start_server(const std::string& server_id);
    bool stop_server(const std::string& server_id);
    bool restart_server(const std::string& server_id);
    bool is_server_running(const std::string& server_id);
    
    // Management interface operations
    std::string send_management_command(const std::string& server_id, const std::string& command);
    
    // Monitoring operations
    std::vector<std::string> get_connected_clients(const std::string& server_id);
    std::map<std::string, std::string> get_server_status(const std::string& server_id);
    std::string get_server_logs(const std::string& server_id, int lines = 100);
    bool monitor_server_events(const std::string& server_id);
    
    // Client operations
    std::vector<IKEv2ClientInfo> list_clients(const std::string& server_id);
    bool client_exists(const std::string& server_id, const std::string& client_name);
    bool create_client(const std::string& server_id, const std::string& client_name);
    bool revoke_client(const std::string& server_id, const std::string& client_name);
    
    // Utility methods
    void print_server_summary(const IKEv2ServerInfo& server);
    void print_client_summary(const IKEv2ClientInfo& client);
    bool validate_client_name(const std::string& client_name);
    bool validate_server_config(const IKEv2ServerConfig& config);
    IKEv2ServerConfig load_server_config_from_file(const std::string& config_file);
};

// Color constants
extern const std::string COLOR_RED;
extern const std::string COLOR_GREEN;
extern const std::string COLOR_YELLOW;
extern const std::string COLOR_BLUE;
extern const std::string COLOR_RESET;

#endif // IKEV2_MANAGER_H
