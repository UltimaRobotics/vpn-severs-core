
#include <grpcpp/grpcpp.h>
#include <grpcpp/health_check_service_interface.h>
#include <grpcpp/ext/proto_server_reflection_plugin.h>
#include <iostream>
#include <memory>
#include <string>
#include <thread>
#include <queue>
#include <mutex>

#include "vpn_service.grpc.pb.h"
#include "openvpn_manager.h"
#include "ikev2_manager.h"

using grpc::Server;
using grpc::ServerBuilder;
using grpc::ServerContext;
using grpc::Status;
using grpc::ServerWriter;

using namespace vpn;

class VPNServiceImpl final : public VPNService::Service {
private:
    OpenVPNManager ovpn_manager;
    IKEv2Manager ikev2_manager;
    
    // Helper method to convert OpenVPN ServerInfo to protobuf
    void ConvertOpenVPNServerInfo(const ::ServerInfo& ovpn_info, vpn::ServerInfo* proto_info) {
        proto_info->set_server_id(ovpn_info.server_id);
        proto_info->set_server_ip(ovpn_info.server_ip);
        proto_info->set_vpn_type(vpn::VPNType::OPENVPN);
        proto_info->set_is_running(ovpn_info.is_running);
        proto_info->set_client_net(ovpn_info.client_net);
        proto_info->set_dns_server1(ovpn_info.dns_server1);
        proto_info->set_dns_server2(ovpn_info.dns_server2);
        proto_info->set_server_port(ovpn_info.server_port);
        proto_info->set_protocol(ovpn_info.protocol);
    }
    
    // Helper method to convert IKEv2 ServerInfo to protobuf
    void ConvertIKEv2ServerInfo(const IKEv2ServerInfo& ikev2_info, vpn::ServerInfo* proto_info) {
        proto_info->set_server_id(ikev2_info.server_id);
        proto_info->set_server_ip(ikev2_info.server_ip);
        proto_info->set_vpn_type(vpn::VPNType::IKEV2);
        proto_info->set_is_running(ikev2_info.is_running);
        proto_info->set_client_net(ikev2_info.client_net);
        proto_info->set_dns_server1(ikev2_info.dns_server1);
        proto_info->set_dns_server2(ikev2_info.dns_server2);
        proto_info->set_auth_method(ikev2_info.auth_method);
    }
    
    // Helper method to convert OpenVPN ClientInfo to protobuf
    void ConvertOpenVPNClientInfo(const ::ClientInfo& ovpn_client, vpn::ClientInfo* proto_client) {
        proto_client->set_client_name(ovpn_client.client_name);
        proto_client->set_created_date(ovpn_client.created_date);
        proto_client->set_cert_status(ovpn_client.cert_status);
    }
    
    // Helper method to convert IKEv2 ClientInfo to protobuf
    void ConvertIKEv2ClientInfo(const IKEv2ClientInfo& ikev2_client, vpn::ClientInfo* proto_client) {
        proto_client->set_client_name(ikev2_client.client_name);
        proto_client->set_created_date(ikev2_client.created_date);
        proto_client->set_auth_method(ikev2_client.auth_method);
        proto_client->set_status(ikev2_client.status);
    }

public:
    VPNServiceImpl() : ovpn_manager(), ikev2_manager() {}

    Status InstallServer(ServerContext* context, const InstallServerRequest* request,
                        InstallServerResponse* response) override {
        bool success = false;
        std::string message;
        
        try {
            if (request->config().vpn_type() == vpn::VPNType::OPENVPN) {
                ::ServerConfig ovpn_config;
                ovpn_config.server_id = request->config().server_id();
                ovpn_config.server_ip = request->config().server_ip();
                ovpn_config.server_port = request->config().server_port();
                ovpn_config.client_net = request->config().client_net();
                ovpn_config.dns_server1 = request->config().dns_server1();
                ovpn_config.dns_server2 = request->config().dns_server2();
                ovpn_config.protocol = request->config().protocol();
                ovpn_config.auto_start = request->config().auto_start();
                ovpn_config.enable_management = request->config().enable_management();
                
                success = ovpn_manager.install_server(ovpn_config);
                message = success ? "OpenVPN server installed successfully" : "Failed to install OpenVPN server";
            } else if (request->config().vpn_type() == vpn::VPNType::IKEV2) {
                IKEv2ServerConfig ikev2_config;
                ikev2_config.server_id = request->config().server_id();
                ikev2_config.server_ip = request->config().server_ip();
                ikev2_config.client_net = request->config().client_net();
                ikev2_config.dns_server1 = request->config().dns_server1();
                ikev2_config.dns_server2 = request->config().dns_server2();
                ikev2_config.auth_method = request->config().auth_method();
                ikev2_config.auto_start = request->config().auto_start();
                ikev2_config.enable_management = request->config().enable_management();
                
                success = ikev2_manager.install_server(ikev2_config);
                message = success ? "IKEv2 server installed successfully" : "Failed to install IKEv2 server";
            } else {
                message = "Unknown VPN type";
            }
        } catch (const std::exception& e) {
            message = std::string("Error: ") + e.what();
        }
        
        response->set_success(success);
        response->set_message(message);
        return Status::OK;
    }

    Status RemoveServer(ServerContext* context, const RemoveServerRequest* request,
                       RemoveServerResponse* response) override {
        bool success = false;
        std::string message;
        
        try {
            if (request->vpn_type() == vpn::VPNType::OPENVPN) {
                success = ovpn_manager.remove_server(request->server_id(), request->force());
                message = success ? "OpenVPN server removed successfully" : "Failed to remove OpenVPN server";
            } else if (request->vpn_type() == vpn::VPNType::IKEV2) {
                success = ikev2_manager.remove_server(request->server_id(), request->force());
                message = success ? "IKEv2 server removed successfully" : "Failed to remove IKEv2 server";
            } else {
                message = "Unknown VPN type";
            }
        } catch (const std::exception& e) {
            message = std::string("Error: ") + e.what();
        }
        
        response->set_success(success);
        response->set_message(message);
        return Status::OK;
    }

    Status PurgeAllServers(ServerContext* context, const PurgeAllServersRequest* request,
                          PurgeAllServersResponse* response) override {
        bool success = false;
        std::string message;
        
        try {
            if (request->vpn_type() == vpn::VPNType::OPENVPN) {
                success = ovpn_manager.purge_all_servers(request->force());
                message = success ? "All OpenVPN servers purged successfully" : "Failed to purge OpenVPN servers";
            } else if (request->vpn_type() == vpn::VPNType::IKEV2) {
                success = ikev2_manager.purge_all_servers(request->force());
                message = success ? "All IKEv2 servers purged successfully" : "Failed to purge IKEv2 servers";
            } else {
                message = "Unknown VPN type";
            }
        } catch (const std::exception& e) {
            message = std::string("Error: ") + e.what();
        }
        
        response->set_success(success);
        response->set_message(message);
        return Status::OK;
    }

    Status ListServers(ServerContext* context, const ListServersRequest* request,
                      ListServersResponse* response) override {
        try {
            // If no specific type requested or OpenVPN requested, list OpenVPN servers
            if (!request->has_vpn_type() || request->vpn_type() == vpn::VPNType::OPENVPN) {
                auto ovpn_servers = ovpn_manager.list_servers();
                for (const auto& server : ovpn_servers) {
                    auto* proto_server = response->add_servers();
                    ConvertOpenVPNServerInfo(server, proto_server);
                }
            }
            
            // If no specific type requested or IKEv2 requested, list IKEv2 servers
            if (!request->has_vpn_type() || request->vpn_type() == vpn::VPNType::IKEV2) {
                auto ikev2_servers = ikev2_manager.list_servers();
                for (const auto& server : ikev2_servers) {
                    auto* proto_server = response->add_servers();
                    ConvertIKEv2ServerInfo(server, proto_server);
                }
            }
        } catch (const std::exception& e) {
            return Status(grpc::StatusCode::INTERNAL, std::string("Error: ") + e.what());
        }
        
        return Status::OK;
    }

    Status StartServer(ServerContext* context, const StartServerRequest* request,
                      StartServerResponse* response) override {
        bool success = false;
        std::string message;
        
        try {
            if (request->vpn_type() == vpn::VPNType::OPENVPN) {
                success = ovpn_manager.start_server(request->server_id());
                message = success ? "OpenVPN server started successfully" : "Failed to start OpenVPN server";
            } else if (request->vpn_type() == vpn::VPNType::IKEV2) {
                success = ikev2_manager.start_server(request->server_id());
                message = success ? "IKEv2 server started successfully" : "Failed to start IKEv2 server";
            } else {
                message = "Unknown VPN type";
            }
        } catch (const std::exception& e) {
            message = std::string("Error: ") + e.what();
        }
        
        response->set_success(success);
        response->set_message(message);
        return Status::OK;
    }

    Status StopServer(ServerContext* context, const StopServerRequest* request,
                     StopServerResponse* response) override {
        bool success = false;
        std::string message;
        
        try {
            if (request->vpn_type() == vpn::VPNType::OPENVPN) {
                success = ovpn_manager.stop_server(request->server_id());
                message = success ? "OpenVPN server stopped successfully" : "Failed to stop OpenVPN server";
            } else if (request->vpn_type() == vpn::VPNType::IKEV2) {
                success = ikev2_manager.stop_server(request->server_id());
                message = success ? "IKEv2 server stopped successfully" : "Failed to stop IKEv2 server";
            } else {
                message = "Unknown VPN type";
            }
        } catch (const std::exception& e) {
            message = std::string("Error: ") + e.what();
        }
        
        response->set_success(success);
        response->set_message(message);
        return Status::OK;
    }

    Status RestartServer(ServerContext* context, const RestartServerRequest* request,
                        RestartServerResponse* response) override {
        bool success = false;
        std::string message;
        
        try {
            if (request->vpn_type() == vpn::VPNType::OPENVPN) {
                success = ovpn_manager.restart_server(request->server_id());
                message = success ? "OpenVPN server restarted successfully" : "Failed to restart OpenVPN server";
            } else if (request->vpn_type() == vpn::VPNType::IKEV2) {
                success = ikev2_manager.restart_server(request->server_id());
                message = success ? "IKEv2 server restarted successfully" : "Failed to restart IKEv2 server";
            } else {
                message = "Unknown VPN type";
            }
        } catch (const std::exception& e) {
            message = std::string("Error: ") + e.what();
        }
        
        response->set_success(success);
        response->set_message(message);
        return Status::OK;
    }

    Status GetServerStatus(ServerContext* context, const GetServerStatusRequest* request,
                          GetServerStatusResponse* response) override {
        try {
            std::map<std::string, std::string> status;
            
            if (request->vpn_type() == vpn::VPNType::OPENVPN) {
                status = ovpn_manager.get_server_status(request->server_id());
            } else if (request->vpn_type() == vpn::VPNType::IKEV2) {
                status = ikev2_manager.get_server_status(request->server_id());
            }
            
            for (const auto& pair : status) {
                (*response->mutable_status())[pair.first] = pair.second;
            }
        } catch (const std::exception& e) {
            return Status(grpc::StatusCode::INTERNAL, std::string("Error: ") + e.what());
        }
        
        return Status::OK;
    }

    Status CreateClient(ServerContext* context, const CreateClientRequest* request,
                       CreateClientResponse* response) override {
        bool success = false;
        std::string message;
        std::string client_dir;
        
        try {
            if (request->vpn_type() == vpn::VPNType::OPENVPN) {
                success = ovpn_manager.create_client(request->server_id(), request->client_name());
                message = success ? "OpenVPN client created successfully" : "Failed to create OpenVPN client";
                if (success) {
                    client_dir = "/etc/openvpn-servers/" + request->server_id() + "/clients/" + request->client_name();
                }
            } else if (request->vpn_type() == vpn::VPNType::IKEV2) {
                success = ikev2_manager.create_client(request->server_id(), request->client_name());
                message = success ? "IKEv2 client created successfully" : "Failed to create IKEv2 client";
                if (success) {
                    client_dir = "/etc/ikev2-servers/" + request->server_id() + "/clients/" + request->client_name();
                }
            } else {
                message = "Unknown VPN type";
            }
        } catch (const std::exception& e) {
            message = std::string("Error: ") + e.what();
        }
        
        response->set_success(success);
        response->set_message(message);
        response->set_client_dir(client_dir);
        return Status::OK;
    }

    Status RevokeClient(ServerContext* context, const RevokeClientRequest* request,
                       RevokeClientResponse* response) override {
        bool success = false;
        std::string message;
        
        try {
            if (request->vpn_type() == vpn::VPNType::OPENVPN) {
                success = ovpn_manager.revoke_client(request->server_id(), request->client_name());
                message = success ? "OpenVPN client revoked successfully" : "Failed to revoke OpenVPN client";
            } else if (request->vpn_type() == vpn::VPNType::IKEV2) {
                success = ikev2_manager.revoke_client(request->server_id(), request->client_name());
                message = success ? "IKEv2 client revoked successfully" : "Failed to revoke IKEv2 client";
            } else {
                message = "Unknown VPN type";
            }
        } catch (const std::exception& e) {
            message = std::string("Error: ") + e.what();
        }
        
        response->set_success(success);
        response->set_message(message);
        return Status::OK;
    }

    Status ListClients(ServerContext* context, const ListClientsRequest* request,
                      ListClientsResponse* response) override {
        try {
            if (request->vpn_type() == vpn::VPNType::OPENVPN) {
                auto ovpn_clients = ovpn_manager.list_clients(request->server_id());
                for (const auto& client : ovpn_clients) {
                    auto* proto_client = response->add_clients();
                    ConvertOpenVPNClientInfo(client, proto_client);
                }
            } else if (request->vpn_type() == vpn::VPNType::IKEV2) {
                auto ikev2_clients = ikev2_manager.list_clients(request->server_id());
                for (const auto& client : ikev2_clients) {
                    auto* proto_client = response->add_clients();
                    ConvertIKEv2ClientInfo(client, proto_client);
                }
            }
        } catch (const std::exception& e) {
            return Status(grpc::StatusCode::INTERNAL, std::string("Error: ") + e.what());
        }
        
        return Status::OK;
    }

    Status GetConnectedClients(ServerContext* context, const GetConnectedClientsRequest* request,
                              GetConnectedClientsResponse* response) override {
        try {
            std::vector<std::string> clients;
            
            if (request->vpn_type() == vpn::VPNType::OPENVPN) {
                clients = ovpn_manager.get_connected_clients(request->server_id());
            } else if (request->vpn_type() == vpn::VPNType::IKEV2) {
                clients = ikev2_manager.get_connected_clients(request->server_id());
            }
            
            for (const auto& client : clients) {
                response->add_clients(client);
            }
        } catch (const std::exception& e) {
            return Status(grpc::StatusCode::INTERNAL, std::string("Error: ") + e.what());
        }
        
        return Status::OK;
    }

    Status GetServerLogs(ServerContext* context, const GetServerLogsRequest* request,
                        GetServerLogsResponse* response) override {
        try {
            std::string logs;
            
            if (request->vpn_type() == vpn::VPNType::OPENVPN) {
                logs = ovpn_manager.get_server_logs(request->server_id(), request->lines());
            } else if (request->vpn_type() == vpn::VPNType::IKEV2) {
                logs = ikev2_manager.get_server_logs(request->server_id(), request->lines());
            }
            
            response->set_logs(logs);
        } catch (const std::exception& e) {
            return Status(grpc::StatusCode::INTERNAL, std::string("Error: ") + e.what());
        }
        
        return Status::OK;
    }

    Status MonitorServerEvents(ServerContext* context, const MonitorServerEventsRequest* request,
                              ServerWriter<ServerEvent>* writer) override {
        // This is a simplified implementation - in production you'd want a proper event streaming mechanism
        try {
            std::string logs;
            
            if (request->vpn_type() == vpn::VPNType::OPENVPN) {
                logs = ovpn_manager.get_server_logs(request->server_id(), 10);
            } else if (request->vpn_type() == vpn::VPNType::IKEV2) {
                logs = ikev2_manager.get_server_logs(request->server_id(), 10);
            }
            
            // Send initial log events
            std::istringstream iss(logs);
            std::string line;
            while (std::getline(iss, line) && !context->IsCancelled()) {
                ServerEvent event;
                event.set_timestamp(std::to_string(time(nullptr)));
                event.set_event_type("log");
                event.set_message(line);
                event.set_server_id(request->server_id());
                
                if (!writer->Write(event)) {
                    break;
                }
            }
        } catch (const std::exception& e) {
            return Status(grpc::StatusCode::INTERNAL, std::string("Error: ") + e.what());
        }
        
        return Status::OK;
    }
};

void RunServer() {
    std::string server_address("0.0.0.0:50051");
    VPNServiceImpl service;

    grpc::EnableDefaultHealthCheckService(true);
    grpc::reflection::InitProtoReflectionServerBuilderPlugin();
    ServerBuilder builder;
    
    builder.AddListeningPort(server_address, grpc::InsecureServerCredentials());
    builder.RegisterService(&service);
    
    std::unique_ptr<Server> server(builder.BuildAndStart());
    std::cout << "VPN gRPC Server listening on " << server_address << std::endl;

    server->Wait();
}

int main(int argc, char** argv) {
    RunServer();
    return 0;
}
