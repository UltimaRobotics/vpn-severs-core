
#include <grpcpp/grpcpp.h>
#include <iostream>
#include <memory>
#include <string>
#include <unistd.h>

#include "vpn_service.grpc.pb.h"

using grpc::Channel;
using grpc::ClientContext;
using grpc::Status;
using grpc::ClientReader;

using namespace vpn;

class VPNClient {
private:
    std::unique_ptr<VPNService::Stub> stub_;

    VPNType ParseVPNType(const std::string& type_str) {
        if (type_str == "openvpn") return VPNType::OPENVPN;
        if (type_str == "ikev2") return VPNType::IKEV2;
        return VPNType::OPENVPN; // default
    }

    std::string VPNTypeToString(VPNType type) {
        switch (type) {
            case VPNType::OPENVPN: return "OpenVPN";
            case VPNType::IKEV2: return "IKEv2";
            default: return "Unknown";
        }
    }

public:
    VPNClient(std::shared_ptr<Channel> channel) : stub_(VPNService::NewStub(channel)) {}

    bool InstallServer(const std::string& type_str, const std::string& config_data) {
        InstallServerRequest request;
        ServerConfig* config = request.mutable_config();
        
        VPNType vpn_type = ParseVPNType(type_str);
        config->set_vpn_type(vpn_type);
        
        // Parse config_data (simplified - in production, parse from JSON or config file)
        config->set_server_id("test-server");
        config->set_server_ip("192.168.1.100");
        config->set_client_net("10.8.0.0/24");
        config->set_dns_server1("8.8.8.8");
        config->set_dns_server2("8.8.4.4");
        config->set_auto_start(true);
        config->set_enable_management(true);
        
        if (vpn_type == VPNType::OPENVPN) {
            config->set_server_port(1194);
            config->set_protocol("udp");
        } else if (vpn_type == VPNType::IKEV2) {
            config->set_auth_method("eap-mschapv2");
        }

        InstallServerResponse response;
        ClientContext context;

        Status status = stub_->InstallServer(&context, request, &response);

        if (status.ok()) {
            std::cout << "Server installation " << (response.success() ? "succeeded" : "failed") << std::endl;
            std::cout << "Message: " << response.message() << std::endl;
            return response.success();
        } else {
            std::cout << "RPC failed: " << status.error_message() << std::endl;
            return false;
        }
    }

    bool ListServers(const std::string& type_filter = "") {
        ListServersRequest request;
        if (!type_filter.empty()) {
            request.set_vpn_type(ParseVPNType(type_filter));
        }

        ListServersResponse response;
        ClientContext context;

        Status status = stub_->ListServers(&context, request, &response);

        if (status.ok()) {
            std::cout << "\nAvailable VPN Servers:" << std::endl;
            std::cout << "======================" << std::endl;
            
            if (response.servers_size() == 0) {
                std::cout << "No servers found." << std::endl;
                return true;
            }

            for (const auto& server : response.servers()) {
                std::cout << "Server ID: " << server.server_id() << std::endl;
                std::cout << "  Type: " << VPNTypeToString(server.vpn_type()) << std::endl;
                std::cout << "  IP: " << server.server_ip() << std::endl;
                std::cout << "  Status: " << (server.is_running() ? "Running" : "Stopped") << std::endl;
                std::cout << "  Client Network: " << server.client_net() << std::endl;
                std::cout << "  DNS: " << server.dns_server1() << ", " << server.dns_server2() << std::endl;
                
                if (server.vpn_type() == VPNType::OPENVPN) {
                    std::cout << "  Port: " << server.server_port() << std::endl;
                    std::cout << "  Protocol: " << server.protocol() << std::endl;
                } else if (server.vpn_type() == VPNType::IKEV2) {
                    std::cout << "  Auth Method: " << server.auth_method() << std::endl;
                }
                std::cout << std::endl;
            }
            return true;
        } else {
            std::cout << "RPC failed: " << status.error_message() << std::endl;
            return false;
        }
    }

    bool StartServer(const std::string& type_str, const std::string& server_id) {
        StartServerRequest request;
        request.set_server_id(server_id);
        request.set_vpn_type(ParseVPNType(type_str));

        StartServerResponse response;
        ClientContext context;

        Status status = stub_->StartServer(&context, request, &response);

        if (status.ok()) {
            std::cout << "Server start " << (response.success() ? "succeeded" : "failed") << std::endl;
            std::cout << "Message: " << response.message() << std::endl;
            return response.success();
        } else {
            std::cout << "RPC failed: " << status.error_message() << std::endl;
            return false;
        }
    }

    bool StopServer(const std::string& type_str, const std::string& server_id) {
        StopServerRequest request;
        request.set_server_id(server_id);
        request.set_vpn_type(ParseVPNType(type_str));

        StopServerResponse response;
        ClientContext context;

        Status status = stub_->StopServer(&context, request, &response);

        if (status.ok()) {
            std::cout << "Server stop " << (response.success() ? "succeeded" : "failed") << std::endl;
            std::cout << "Message: " << response.message() << std::endl;
            return response.success();
        } else {
            std::cout << "RPC failed: " << status.error_message() << std::endl;
            return false;
        }
    }

    bool CreateClient(const std::string& type_str, const std::string& server_id, const std::string& client_name) {
        CreateClientRequest request;
        request.set_server_id(server_id);
        request.set_client_name(client_name);
        request.set_vpn_type(ParseVPNType(type_str));

        CreateClientResponse response;
        ClientContext context;

        Status status = stub_->CreateClient(&context, request, &response);

        if (status.ok()) {
            std::cout << "Client creation " << (response.success() ? "succeeded" : "failed") << std::endl;
            std::cout << "Message: " << response.message() << std::endl;
            if (response.success() && !response.client_dir().empty()) {
                std::cout << "Client files created in: " << response.client_dir() << std::endl;
            }
            return response.success();
        } else {
            std::cout << "RPC failed: " << status.error_message() << std::endl;
            return false;
        }
    }

    bool ListClients(const std::string& type_str, const std::string& server_id) {
        ListClientsRequest request;
        request.set_server_id(server_id);
        request.set_vpn_type(ParseVPNType(type_str));

        ListClientsResponse response;
        ClientContext context;

        Status status = stub_->ListClients(&context, request, &response);

        if (status.ok()) {
            std::cout << "\nClients for " << VPNTypeToString(ParseVPNType(type_str)) << " server '" << server_id << "':" << std::endl;
            std::cout << "======================================================" << std::endl;
            
            if (response.clients_size() == 0) {
                std::cout << "No clients found." << std::endl;
                return true;
            }

            for (const auto& client : response.clients()) {
                std::cout << "  - " << client.client_name() << std::endl;
                std::cout << "    Created: " << client.created_date() << std::endl;
                if (!client.cert_status().empty()) {
                    std::cout << "    Cert Status: " << client.cert_status() << std::endl;
                }
                if (!client.auth_method().empty()) {
                    std::cout << "    Auth Method: " << client.auth_method() << std::endl;
                }
                if (!client.status().empty()) {
                    std::cout << "    Status: " << client.status() << std::endl;
                }
                std::cout << std::endl;
            }
            return true;
        } else {
            std::cout << "RPC failed: " << status.error_message() << std::endl;
            return false;
        }
    }

    bool GetServerStatus(const std::string& type_str, const std::string& server_id) {
        GetServerStatusRequest request;
        request.set_server_id(server_id);
        request.set_vpn_type(ParseVPNType(type_str));

        GetServerStatusResponse response;
        ClientContext context;

        Status status = stub_->GetServerStatus(&context, request, &response);

        if (status.ok()) {
            std::cout << "\nServer Status for '" << server_id << "':" << std::endl;
            std::cout << "=================================" << std::endl;
            
            for (const auto& pair : response.status()) {
                std::cout << pair.first << ": " << pair.second << std::endl;
            }
            return true;
        } else {
            std::cout << "RPC failed: " << status.error_message() << std::endl;
            return false;
        }
    }

    bool MonitorServerEvents(const std::string& type_str, const std::string& server_id) {
        MonitorServerEventsRequest request;
        request.set_server_id(server_id);
        request.set_vpn_type(ParseVPNType(type_str));

        ClientContext context;
        std::unique_ptr<ClientReader<ServerEvent>> reader(
            stub_->MonitorServerEvents(&context, request));

        std::cout << "Monitoring events for " << VPNTypeToString(ParseVPNType(type_str)) 
                  << " server '" << server_id << "'..." << std::endl;
        std::cout << "Press Ctrl+C to stop." << std::endl;
        std::cout << "========================" << std::endl;

        ServerEvent event;
        while (reader->Read(&event)) {
            std::cout << "[" << event.timestamp() << "] " 
                      << event.event_type() << ": " << event.message() << std::endl;
        }

        Status status = reader->Finish();
        if (status.ok()) {
            std::cout << "Event monitoring completed." << std::endl;
            return true;
        } else {
            std::cout << "RPC failed: " << status.error_message() << std::endl;
            return false;
        }
    }
};

void print_usage(const std::string& program_name) {
    std::cout << "Generic VPN Manager gRPC Client\n";
    std::cout << "===============================\n\n";
    std::cout << "Usage: " << program_name << " [OPTIONS] COMMAND [ARGS]\n\n";
    std::cout << "VPN Types: openvpn, ikev2\n\n";
    std::cout << "Server Management Commands:\n";
    std::cout << "  install-server <type> <config>         Install new VPN server\n";
    std::cout << "  list-servers [type]                    List all servers (optionally filter by type)\n";
    std::cout << "  start-server <type> <server_id>        Start VPN server\n";
    std::cout << "  stop-server <type> <server_id>         Stop VPN server\n";
    std::cout << "  status-server <type> <server_id>       Get server status\n\n";
    std::cout << "Client Management Commands:\n";
    std::cout << "  create-client <type> <server_id> <client_name>  Create new client\n";
    std::cout << "  list-clients <type> <server_id>                 List clients for server\n\n";
    std::cout << "Monitoring Commands:\n";
    std::cout << "  monitor-server <type> <server_id>      Monitor server events\n\n";
    std::cout << "Examples:\n";
    std::cout << "  " << program_name << " list-servers\n";
    std::cout << "  " << program_name << " list-servers openvpn\n";
    std::cout << "  " << program_name << " install-server openvpn test-config\n";
    std::cout << "  " << program_name << " start-server ikev2 test-server\n";
    std::cout << "  " << program_name << " create-client openvpn test-server john-laptop\n";
    std::cout << "  " << program_name << " monitor-server ikev2 test-server\n";
}

int main(int argc, char** argv) {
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

    // Create gRPC client
    VPNClient client(grpc::CreateChannel("localhost:50051", grpc::InsecureChannelCredentials()));

    try {
        if (command == "install-server") {
            if (argc != 4) {
                std::cout << "Usage: " << program_name << " install-server <type> <config>\n";
                return 1;
            }
            client.InstallServer(argv[2], argv[3]);
        }
        else if (command == "list-servers") {
            std::string type_filter = (argc > 2) ? argv[2] : "";
            client.ListServers(type_filter);
        }
        else if (command == "start-server") {
            if (argc != 4) {
                std::cout << "Usage: " << program_name << " start-server <type> <server_id>\n";
                return 1;
            }
            client.StartServer(argv[2], argv[3]);
        }
        else if (command == "stop-server") {
            if (argc != 4) {
                std::cout << "Usage: " << program_name << " stop-server <type> <server_id>\n";
                return 1;
            }
            client.StopServer(argv[2], argv[3]);
        }
        else if (command == "status-server") {
            if (argc != 4) {
                std::cout << "Usage: " << program_name << " status-server <type> <server_id>\n";
                return 1;
            }
            client.GetServerStatus(argv[2], argv[3]);
        }
        else if (command == "create-client") {
            if (argc != 5) {
                std::cout << "Usage: " << program_name << " create-client <type> <server_id> <client_name>\n";
                return 1;
            }
            client.CreateClient(argv[2], argv[3], argv[4]);
        }
        else if (command == "list-clients") {
            if (argc != 4) {
                std::cout << "Usage: " << program_name << " list-clients <type> <server_id>\n";
                return 1;
            }
            client.ListClients(argv[2], argv[3]);
        }
        else if (command == "monitor-server") {
            if (argc != 4) {
                std::cout << "Usage: " << program_name << " monitor-server <type> <server_id>\n";
                return 1;
            }
            client.MonitorServerEvents(argv[2], argv[3]);
        }
        else {
            std::cout << "Unknown command: " << command << "\n\n";
            print_usage(program_name);
            return 1;
        }
    }
    catch (const std::exception& e) {
        std::cout << "Error: " << e.what() << std::endl;
        return 1;
    }

    return 0;
}
