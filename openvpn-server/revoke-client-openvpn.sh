
#!/bin/dash

# OpenVPN Client Revocation Script for Ubuntu 22.04
# This script revokes and removes OpenVPN client configurations for specific server instances

set -e

# Colors for output
RED='\033[0;31m'
GREEN='\033[0;32m'
YELLOW='\033[1;33m'
NC='\033[0m' # No Color

BASE_DIR="/etc/openvpn-servers"
SERVER_ID=""
CLIENT_NAME=""

print_status() {
    echo -e "${GREEN}[INFO]${NC} $1"
}

print_warning() {
    echo -e "${YELLOW}[WARNING]${NC} $1"
}

print_error() {
    echo -e "${RED}[ERROR]${NC} $1"
}

check_root() {
    if [ $(id -u) -ne 0 ]; then
        print_error "This script must be run as root"
        exit 1
    fi
}

usage() {
    echo "Usage: $0 <server_id> <client_name>"
    echo "       $0 --list-servers"
    echo "       $0 <server_id> --list-clients"
    echo ""
    echo "Arguments:"
    echo "  server_id      ID of the server"
    echo "  client_name    Name of the client to revoke"
    echo ""
    echo "Options:"
    echo "  --list-servers    List all available servers"
    echo "  --list-clients    List clients for specified server"
    echo ""
    echo "Examples:"
    echo "  $0 server1 john-laptop"
    echo "  $0 --list-servers"
    echo "  $0 server1 --list-clients"
    exit 1
}

list_servers() {
    echo "Available OpenVPN Servers:"
    echo "=========================="
    
    if [ ! -d "$BASE_DIR" ]; then
        echo "No servers installed"
        return
    fi
    
    local count=0
    for server_dir in "$BASE_DIR"/*; do
        if [ -d "$server_dir" ] && [ -f "$server_dir/config.conf" ]; then
            local server_id=$(basename "$server_dir")
            local server_ip=$(grep "^SERVER_IP=" "$server_dir/config.conf" | cut -d'=' -f2)
            local server_port=$(grep "^SERVER_PORT=" "$server_dir/config.conf" | cut -d'=' -f2)
            
            echo "  Server ID: $server_id"
            echo "    IP: $server_ip"
            echo "    Port: $server_port"
            echo ""
            count=$((count + 1))
        fi
    done
    
    if [ $count -eq 0 ]; then
        echo "No valid servers found"
    else
        echo "Total servers: $count"
    fi
}

list_clients() {
    local server_id="$1"
    
    echo "Clients for server '$server_id':"
    echo "================================"
    
    local client_list="$BASE_DIR/$server_id/clients/client_list.txt"
    local pki_dir="$BASE_DIR/$server_id/pki"
    
    if [ -f "$client_list" ]; then
        echo "Active clients:"
        while read line; do
            if [ -n "$line" ]; then
                local client_name=$(echo "$line" | awk '{print $1}')
                local created_date=$(echo "$line" | awk '{print $2, $3}')
                echo "  - $client_name (created: $created_date)"
            fi
        done < "$client_list"
    else
        echo "  No active clients found"
    fi
    
    # Check for revoked clients
    local revoked_list="$BASE_DIR/$server_id/clients/revoked_clients.txt"
    if [ -f "$revoked_list" ]; then
        echo ""
        echo "Revoked clients:"
        while read line; do
            if [ -n "$line" ]; then
                local client_name=$(echo "$line" | awk '{print $1}')
                local revoked_date=$(echo "$line" | awk '{print $2, $3}')
                echo "  - $client_name (revoked: $revoked_date)"
            fi
        done < "$revoked_list"
    fi
    
    echo ""
    echo "Client certificate files:"
    if [ -d "$pki_dir/pki/issued" ]; then
        for cert in "$pki_dir/pki/issued"/*.crt 2>/dev/null; do
            if [ -f "$cert" ]; then
                basename "$cert" | sed 's/.crt$//' | grep -v "^$server_id-server$" | sed 's/^/  - /' || true
            fi
        done
    fi
    echo ""
}

validate_server() {
    local server_id="$1"
    
    if [ -z "$server_id" ]; then
        print_error "Server ID cannot be empty"
        exit 1
    fi
    
    if [ ! -d "$BASE_DIR/$server_id" ]; then
        print_error "Server '$server_id' not found"
        print_status "Available servers:"
        list_servers
        exit 1
    fi
    
    if [ ! -f "$BASE_DIR/$server_id/config.conf" ]; then
        print_error "Server '$server_id' configuration not found"
        exit 1
    fi
}

validate_client_exists() {
    local server_id="$1"
    local client_name="$2"
    
    if [ -z "$client_name" ]; then
        print_error "Client name cannot be empty"
        exit 1
    fi
    
    local pki_dir="$BASE_DIR/$server_id/pki"
    if [ ! -f "$pki_dir/pki/issued/${client_name}.crt" ]; then
        print_error "Client '$client_name' does not exist for server '$server_id'"
        print_status "Available clients for server '$server_id':"
        list_clients "$server_id"
        exit 1
    fi
}

revoke_certificate() {
    local server_id="$1"
    local client_name="$2"
    
    print_status "Revoking certificate for client '$client_name' on server '$server_id'..."
    
    local pki_dir="$BASE_DIR/$server_id/pki"
    local cert_dir="$BASE_DIR/$server_id/certs"
    
    # Change to PKI directory
    cd "$pki_dir"
    
    # Revoke the certificate
    ./easyrsa revoke "$client_name"
    
    # Update CRL
    ./easyrsa gen-crl
    
    # Copy updated CRL to server certs directory
    cp pki/crl.pem "$cert_dir/"
    
    print_status "Certificate revoked and CRL updated"
}

remove_client_files() {
    local server_id="$1"
    local client_name="$2"
    
    print_status "Removing client files..."
    
    local client_dir="$BASE_DIR/$server_id/clients/${client_name}"
    local server_client_config="$BASE_DIR/$server_id/clients/${client_name}"
    
    # Remove client configuration directory
    rm -rf "$client_dir"
    
    # Remove server-side client configuration
    rm -f "$server_client_config"
    
    print_status "Client files removed"
}

update_client_list() {
    local server_id="$1"
    local client_name="$2"
    
    print_status "Updating client lists for server '$server_id'..."
    
    local client_list="$BASE_DIR/$server_id/clients/client_list.txt"
    local revoked_list="$BASE_DIR/$server_id/clients/revoked_clients.txt"
    
    # Remove from active client list
    if [ -f "$client_list" ]; then
        sed -i "/^${client_name} /d" "$client_list"
    fi
    
    # Add to revoked list
    mkdir -p "$(dirname "$revoked_list")"
    echo "${client_name} $(date '+%Y-%m-%d %H:%M:%S')" >> "$revoked_list"
    
    print_status "Client lists updated"
}

disconnect_active_sessions() {
    local server_id="$1"
    local client_name="$2"
    
    print_status "Checking for active sessions for client '$client_name'..."
    
    local status_file="$BASE_DIR/$server_id/logs/openvpn-status.log"
    
    if [ -f "$status_file" ]; then
        # Check if client is currently connected
        if grep -q "$client_name" "$status_file" 2>/dev/null; then
            print_warning "Client '$client_name' appears to be connected"
            print_status "Sending SIGUSR1 to server to refresh CRL..."
            
            # Send signal to OpenVPN server to refresh CRL
            if pgrep -f "openvpn.*$server_id" > /dev/null; then
                pkill -SIGUSR1 -f "openvpn.*$server_id"
                print_status "Signal sent to server - revoked client will be disconnected"
            fi
        else
            print_status "Client '$client_name' is not currently connected"
        fi
    else
        print_status "No status file found - cannot check active connections"
    fi
}

backup_before_revocation() {
    local server_id="$1"
    local client_name="$2"
    
    print_status "Creating backup of client files..."
    
    local backup_dir="$BASE_DIR/$server_id/backup/revoked-$(date +%Y%m%d-%H%M%S)-${client_name}"
    mkdir -p "$backup_dir"
    
    local client_dir="$BASE_DIR/$server_id/clients/${client_name}"
    local pki_dir="$BASE_DIR/$server_id/pki"
    
    # Backup client files
    if [ -d "$client_dir" ]; then
        cp -r "$client_dir" "$backup_dir/config"
    fi
    
    # Backup certificate files
    if [ -f "$pki_dir/pki/issued/${client_name}.crt" ]; then
        cp "$pki_dir/pki/issued/${client_name}.crt" "$backup_dir/"
    fi
    
    if [ -f "$pki_dir/pki/private/${client_name}.key" ]; then
        cp "$pki_dir/pki/private/${client_name}.key" "$backup_dir/"
    fi
    
    print_status "Backup created at: $backup_dir"
}

display_summary() {
    local server_id="$1"
    local client_name="$2"
    
    # Load server configuration for display
    source "$BASE_DIR/$server_id/config.conf"
    
    print_status "Client '$client_name' revoked successfully from server '$server_id'!"
    echo ""
    echo "==============================================="
    echo "Revocation Summary:"
    echo "==============================================="
    echo "Server ID: $server_id"
    echo "Server IP: $SERVER_IP"
    echo "Server Port: $SERVER_PORT"
    echo "Client Name: $client_name"
    echo ""
    echo "Actions completed:"
    echo "✓ Certificate revoked using Easy-RSA"
    echo "✓ Certificate Revocation List (CRL) updated"
    echo "✓ Client configuration files removed"
    echo "✓ Server-side client config removed"
    echo "✓ Client lists updated"
    echo "✓ Active sessions disconnected (if any)"
    echo "✓ Files backed up for recovery"
    echo ""
    echo "Files removed:"
    echo "  - $BASE_DIR/$server_id/clients/${client_name}/ (directory)"
    echo "  - Server-side client configuration"
    echo ""
    print_warning "The client can no longer connect to server '$server_id'"
    print_status "Revocation completed successfully!"
}

confirm_revocation() {
    local server_id="$1"
    local client_name="$2"
    
    # Load server configuration for display
    source "$BASE_DIR/$server_id/config.conf"
    
    print_warning "This will permanently revoke access for client '$client_name' on server '$server_id'"
    print_warning "Server: $SERVER_IP:$SERVER_PORT"
    print_warning "The client will no longer be able to connect to this server"
    printf "Are you sure you want to continue? (y/N): "
    read REPLY
    case "$REPLY" in
        [Yy]|[Yy][Ee][Ss]) 
            print_status "Proceeding with revocation..."
            ;;
        *)
            print_status "Revocation cancelled"
            exit 0
            ;;
    esac
}

main() {
    echo "OpenVPN Client Revocation Script"
    echo "================================"
    
    if [ $# -lt 1 ]; then
        usage
    fi
    
    local first_arg="$1"
    
    check_root
    
    # Handle special options
    case "$first_arg" in
        --list-servers)
            list_servers
            exit 0
            ;;
        *)
            if [ $# -lt 2 ]; then
                usage
            fi
            
            SERVER_ID="$1"
            local second_arg="$2"
            
            case "$second_arg" in
                --list-clients)
                    validate_server "$SERVER_ID"
                    list_clients "$SERVER_ID"
                    exit 0
                    ;;
                *)
                    CLIENT_NAME="$second_arg"
                    ;;
            esac
            ;;
    esac
    
    validate_server "$SERVER_ID"
    validate_client_exists "$SERVER_ID" "$CLIENT_NAME"
    confirm_revocation "$SERVER_ID" "$CLIENT_NAME"
    backup_before_revocation "$SERVER_ID" "$CLIENT_NAME"
    revoke_certificate "$SERVER_ID" "$CLIENT_NAME"
    disconnect_active_sessions "$SERVER_ID" "$CLIENT_NAME"
    remove_client_files "$SERVER_ID" "$CLIENT_NAME"
    update_client_list "$SERVER_ID" "$CLIENT_NAME"
    display_summary "$SERVER_ID" "$CLIENT_NAME"
}

main "$@"

