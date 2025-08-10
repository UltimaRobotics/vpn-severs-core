
#!/bin/bash

# OpenVPN Client Creation Script for Ubuntu 22.04
# This script creates new OpenVPN client configurations for specific server instances
# Compatible with servers created by install-openvpn.sh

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
    echo "  server_id      ID of the server to create client for"
    echo "  client_name    Name for the client (alphanumeric, dashes, underscores only)"
    echo ""
    echo "Options:"
    echo "  --list-servers    List all available servers"
    echo "  --list-clients    List clients for specified server"
    echo ""
    echo "Examples:"
    echo "  $0 server1 john-laptop"
    echo "  $0 server1 mobile-phone"
    echo "  $0 --list-servers"
    echo "  $0 server1 --list-clients"
    echo ""
    echo "Features:"
    echo "  - Creates complete .ovpn configuration (all-in-one)"
    echo "  - Creates separate .conf and certificate files"
    echo "  - Uses AES-256-GCM encryption with TLS-Crypt"
    echo "  - Generates 2048-bit RSA certificates"
    echo "  - Includes setup instructions for all platforms"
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
            local server_ip=$(grep "^SERVER_IP=" "$server_dir/config.conf" 2>/dev/null | cut -d'=' -f2)
            local server_port=$(grep "^SERVER_PORT=" "$server_dir/config.conf" 2>/dev/null | cut -d'=' -f2)
            local client_net=$(grep "^CLIENT_NET=" "$server_dir/config.conf" 2>/dev/null | cut -d'=' -f2)
            local protocol=$(grep "^PROTOCOL=" "$server_dir/config.conf" 2>/dev/null | cut -d'=' -f2)
            
            echo "  Server ID: $server_id"
            echo "    IP: ${server_ip:-unknown}"
            echo "    Port: ${server_port:-unknown}"
            echo "    Protocol: ${protocol:-unknown}"
            echo "    Client Network: ${client_net:-unknown}"
            
            # Check if running
            local status="Stopped"
            if command -v systemctl >/dev/null 2>&1; then
                if systemctl is-active --quiet "openvpn-server-$server_id" 2>/dev/null; then
                    status="Running"
                fi
            else
                local pid_file="/var/run/openvpn/openvpn-$server_id.pid"
                if [ -f "$pid_file" ] && kill -0 $(cat "$pid_file") 2>/dev/null; then
                    status="Running"
                fi
            fi
            echo "    Status: $status"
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
    
    # Show clients from tracking file
    if [ -f "$client_list" ]; then
        echo "Tracked clients:"
        while IFS= read -r line; do
            if [ -n "$line" ]; then
                local client_name=$(echo "$line" | awk '{print $1}')
                local created_date=$(echo "$line" | awk '{$1=""; print $0}' | sed 's/^ *//')
                echo "  - $client_name (created: $created_date)"
            fi
        done < "$client_list"
    else
        echo "  No client tracking file found"
    fi
    
    echo ""
    
    # Show certificates from PKI
    echo "Available client certificates in PKI:"
    if [ -d "$pki_dir/pki/issued" ]; then
        local cert_count=0
        for cert in "$pki_dir/pki/issued"/*.crt 2>/dev/null; do
            if [ -f "$cert" ]; then
                local cert_name=$(basename "$cert" .crt)
                # Skip server certificate
                if [ "$cert_name" != "$server_id-server" ]; then
                    echo "  - $cert_name"
                    cert_count=$((cert_count + 1))
                fi
            fi
        done
        if [ $cert_count -eq 0 ]; then
            echo "  No client certificates found"
        fi
    else
        echo "  PKI directory not found"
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
    
    if [ ! -d "$BASE_DIR/$server_id/pki" ]; then
        print_error "Server '$server_id' PKI not found"
        exit 1
    fi
    
    # Check if Easy-RSA is available
    if [ ! -f "$BASE_DIR/$server_id/pki/easyrsa" ]; then
        print_error "Easy-RSA not found for server '$server_id'"
        exit 1
    fi
}

validate_client_name() {
    local client_name="$1"
    
    if [ -z "$client_name" ]; then
        print_error "Client name cannot be empty"
        exit 1
    fi
    
    # Check for valid characters (alphanumeric, dashes, underscores only)
    if ! echo "$client_name" | grep -E '^[a-zA-Z0-9_-]+$' >/dev/null; then
        print_error "Client name can only contain alphanumeric characters, dashes, and underscores"
        exit 1
    fi
    
    # Check length
    if [ ${#client_name} -gt 64 ]; then
        print_error "Client name too long (maximum 64 characters)"
        exit 1
    fi
    
    # Check if client already exists for this server
    local pki_dir="$BASE_DIR/$SERVER_ID/pki"
    if [ -f "$pki_dir/pki/private/${client_name}.key" ]; then
        print_error "Client '$client_name' already exists for server '$SERVER_ID'"
        print_status "Existing clients:"
        list_clients "$SERVER_ID"
        exit 1
    fi
}

generate_client_certificate() {
    local server_id="$1"
    local client_name="$2"
    
    print_status "Generating certificate for client '$client_name' on server '$server_id'..."
    
    local pki_dir="$BASE_DIR/$server_id/pki"
    
    # Change to PKI directory
    cd "$pki_dir" || {
        print_error "Failed to change to PKI directory"
        exit 1
    }
    
    # Set up Easy-RSA environment for batch mode (matching install script)
    export EASYRSA_BATCH=1
    export EASYRSA_PKI="$pki_dir/pki"
    export EASYRSA_REQ_COUNTRY="US"
    export EASYRSA_REQ_PROVINCE="CA"
    export EASYRSA_REQ_CITY="SanFrancisco"
    export EASYRSA_REQ_ORG="OpenVPN-Server"
    export EASYRSA_REQ_EMAIL="admin@openvpn-server.local"
    export EASYRSA_REQ_OU="OpenVPN"
    export EASYRSA_REQ_CN="$client_name"
    export EASYRSA_KEY_SIZE=2048
    export EASYRSA_ALGO=rsa
    export EASYRSA_CA_EXPIRE=3650
    export EASYRSA_CERT_EXPIRE=3650
    
    # Generate client certificate
    if ! ./easyrsa build-client-full "$client_name" nopass; then
        print_error "Failed to generate client certificate"
        exit 1
    fi
    
    print_status "Certificate generated successfully"
}

create_client_config() {
    local server_id="$1"
    local client_name="$2"
    
    print_status "Creating client configuration for '$client_name'..."
    
    # Load server configuration (matching install script format)
    if ! source "$BASE_DIR/$server_id/config.conf"; then
        print_error "Failed to load server configuration"
        exit 1
    fi
    
    local client_dir="$BASE_DIR/$server_id/clients/${client_name}"
    local pki_dir="$BASE_DIR/$server_id/pki"
    local cert_dir="$BASE_DIR/$server_id/certs"
    
    mkdir -p "$client_dir"
    
    # Read certificate files
    local ca_cert
    local client_cert
    local client_key
    local ta_key
    
    if ! ca_cert=$(cat "$cert_dir/ca.crt"); then
        print_error "Failed to read CA certificate"
        exit 1
    fi
    
    if ! client_cert=$(cat "$pki_dir/pki/issued/${client_name}.crt"); then
        print_error "Failed to read client certificate"
        exit 1
    fi
    
    if ! client_key=$(cat "$pki_dir/pki/private/${client_name}.key"); then
        print_error "Failed to read client private key"
        exit 1
    fi
    
    if ! ta_key=$(cat "$cert_dir/ta.key"); then
        print_error "Failed to read TLS-Crypt key"
        exit 1
    fi
    
    # Create client configuration file with embedded certificates (.ovpn format)
    cat > "$client_dir/${client_name}.ovpn" << EOF
# OpenVPN Client Configuration for ${client_name}
# Server: ${server_id}
# Generated on $(date)

client
dev tun
proto ${PROTOCOL}
remote ${SERVER_IP} ${SERVER_PORT}
resolv-retry infinite
nobind

# Security settings (matching server configuration)
cipher AES-256-GCM
data-ciphers AES-256-GCM:AES-128-GCM:AES-256-CBC
auth SHA256

# Compression (matching server configuration)
compress lz4-v2

# TLS version requirements
tls-version-min 1.2

# Privileges
user nobody
group nogroup

# Persistence
persist-key
persist-tun

# Verification
remote-cert-tls server

# Logging
verb 3
mute 20

# Embedded certificates and keys
<ca>
${ca_cert}
</ca>

<cert>
${client_cert}
</cert>

<key>
${client_key}
</key>

<tls-crypt>
${ta_key}
</tls-crypt>
EOF

    # Create separate files for advanced usage
    echo "$ca_cert" > "$client_dir/ca.crt"
    echo "$client_cert" > "$client_dir/${client_name}.crt"
    echo "$client_key" > "$client_dir/${client_name}.key"
    echo "$ta_key" > "$client_dir/ta.key"
    
    # Create basic configuration without embedded certificates (.conf format)
    cat > "$client_dir/${client_name}.conf" << EOF
# OpenVPN Client Configuration for ${client_name}
# Server: ${server_id}
# Generated on $(date)

client
dev tun
proto ${PROTOCOL}
remote ${SERVER_IP} ${SERVER_PORT}
resolv-retry infinite
nobind

# Security settings (matching server configuration)
cipher AES-256-GCM
data-ciphers AES-256-GCM:AES-128-GCM:AES-256-CBC
auth SHA256

# Compression (matching server configuration)
compress lz4-v2

# TLS version requirements
tls-version-min 1.2

# Certificates
ca ca.crt
cert ${client_name}.crt
key ${client_name}.key
tls-crypt ta.key

# Verification
remote-cert-tls server

# Privileges
user nobody
group nogroup

# Persistence
persist-key
persist-tun

# Logging
verb 3
mute 20
EOF

    # Create comprehensive README with setup instructions
    cat > "$client_dir/README.txt" << EOF
OpenVPN Client Configuration: ${client_name}
Server: ${server_id}
=============================================

Server Details:
- Server IP: ${SERVER_IP}
- Server Port: ${SERVER_PORT}
- Protocol: ${PROTOCOL}
- Client Network: ${CLIENT_NET}
- DNS Servers: ${DNS_SERVER1:-8.8.8.8}, ${DNS_SERVER2:-8.8.4.4}

Security Features:
- Encryption: AES-256-GCM (enhanced security)
- Authentication: SHA256
- TLS-Crypt: Enabled (additional protection)
- Minimum TLS Version: 1.2
- Key Size: 2048-bit RSA
- Compression: LZ4-v2

FILES PROVIDED:
===============
- ${client_name}.ovpn: Complete client configuration (RECOMMENDED)
- ${client_name}.conf: Basic configuration file
- ca.crt: CA certificate
- ${client_name}.crt: Client certificate
- ${client_name}.key: Client private key (KEEP SECURE!)
- ta.key: TLS-Crypt authentication key

SETUP INSTRUCTIONS:
==================

WINDOWS (OpenVPN GUI):
1. Download and install OpenVPN GUI from openvpn.net
2. Copy ${client_name}.ovpn to C:\Program Files\OpenVPN\config\
3. Right-click OpenVPN GUI tray icon → Import file → select .ovpn
4. Right-click tray icon → Connect

MACOS (Tunnelblick):
1. Download and install Tunnelblick from tunnelblick.net
2. Double-click ${client_name}.ovpn file
3. Click "I have VPN configuration files"
4. Connect from Tunnelblick menu

ANDROID/iOS (OpenVPN Connect):
1. Install "OpenVPN Connect" from app store
2. Transfer ${client_name}.ovpn to device
3. Open file with OpenVPN Connect app
4. Import and connect

LINUX (Command Line):
1. Install OpenVPN: sudo apt install openvpn
2. Copy all files to /etc/openvpn/client/
3. Connect: sudo openvpn --config /etc/openvpn/client/${client_name}.conf
   OR: sudo openvpn --config /etc/openvpn/client/${client_name}.ovpn

LINUX (NetworkManager):
1. Install: sudo apt install network-manager-openvpn-gnome
2. Settings → Network → VPN → Add → Import from file
3. Select ${client_name}.ovpn file
4. Connect from network settings

TROUBLESHOOTING:
===============
- Ensure server is running: systemctl status openvpn-server-${server_id}
- Check server logs: tail -f $BASE_DIR/$server_id/logs/openvpn.log
- Verify firewall allows port ${SERVER_PORT}/${PROTOCOL}
- Check client logs for connection errors
- Verify system time is synchronized
- Test basic connectivity: ping ${SERVER_IP}

CONNECTION VERIFICATION:
=======================
After connecting, verify:
1. Check assigned IP: ip addr show tun0
2. Test VPN routing: curl ifconfig.me
3. Check DNS resolution: nslookup google.com
4. Verify server status shows your connection

SECURITY WARNINGS:
=================
- NEVER share your private key (${client_name}.key)
- Store configuration files securely
- Revoke certificate if device is lost/stolen
- Use strong device passwords/encryption
- Keep OpenVPN client software updated

SUPPORT:
========
- Server admin contact: admin@openvpn-server.local
- Generated: $(date)
- Server ID: ${server_id}
- Client ID: ${client_name}
EOF

    # Set proper permissions
    chmod 700 "$client_dir"
    chmod 600 "$client_dir/${client_name}.key"
    chmod 600 "$client_dir/ta.key"
    chmod 644 "$client_dir"/*.crt
    chmod 644 "$client_dir"/*.conf
    chmod 644 "$client_dir"/*.ovpn
    chmod 644 "$client_dir/README.txt"
    
    print_status "Client configuration created in: $client_dir"
}

create_server_client_config() {
    local server_id="$1"
    local client_name="$2"
    
    # Create server-side client configuration for client-specific settings
    local server_client_dir="$BASE_DIR/$server_id/clients"
    
    # This file allows server-specific settings for this client
    cat > "$server_client_dir/${client_name}" << EOF
# Server-side client configuration for ${client_name}
# This file allows server-specific settings for this client
# Generated on $(date)

# Uncomment and modify settings as needed:

# Fixed IP assignment (uncomment to assign specific IP)
# ifconfig-push 10.8.1.100 10.8.1.101

# Custom routes for this client only
# push "route 192.168.1.0 255.255.255.0"

# Disable internet access (LAN only)
# push "route 0.0.0.0 255.255.255.255 net_gateway"

# Client-specific DNS servers
# push "dhcp-option DNS 8.8.8.8"
# push "dhcp-option DNS 1.1.1.1"

# Bandwidth limits (requires server-side shaper configuration)
# shaper 1000000

# Connection timeout
# connect-timeout 30

# Client-specific compression
# compress lz4-v2

# Disable compression for this client
# push "compress"

# Client-specific logging
# verb 4
EOF

    chmod 644 "$server_client_dir/${client_name}"
}

update_client_list() {
    local server_id="$1"
    local client_name="$2"
    
    local client_list="$BASE_DIR/$server_id/clients/client_list.txt"
    echo "${client_name} $(date '+%Y-%m-%d %H:%M:%S')" >> "$client_list"
    
    # Ensure proper permissions
    chmod 644 "$client_list"
}

display_summary() {
    local server_id="$1"
    local client_name="$2"
    
    # Load server configuration for display
    source "$BASE_DIR/$server_id/config.conf"
    
    print_status "Client '$client_name' created successfully for server '$server_id'!"
    echo ""
    echo "==============================================="
    echo "Client Configuration Summary:"
    echo "==============================================="
    echo "Server ID: $server_id"
    echo "Server IP: $SERVER_IP"
    echo "Server Port: $SERVER_PORT"
    echo "Protocol: $PROTOCOL"
    echo "Client Name: $client_name"
    echo "Client Network: $CLIENT_NET"
    echo "DNS Servers: ${DNS_SERVER1:-8.8.8.8}, ${DNS_SERVER2:-8.8.4.4}"
    echo ""
    echo "Security Features:"
    echo "  - Encryption: AES-256-GCM (enhanced)"
    echo "  - Authentication: SHA256"
    echo "  - TLS-Crypt: Enabled"
    echo "  - Min TLS Version: 1.2"
    echo "  - Key Size: 2048-bit RSA"
    echo "  - Compression: LZ4-v2"
    echo ""
    echo "Files created in $BASE_DIR/$server_id/clients/$client_name/:"
    echo "  - ${client_name}.ovpn (Complete configuration - RECOMMENDED)"
    echo "  - ${client_name}.conf (Basic configuration)"
    echo "  - ca.crt (CA certificate)"
    echo "  - ${client_name}.crt (Client certificate)"
    echo "  - ${client_name}.key (Client private key)"
    echo "  - ta.key (TLS-Crypt authentication key)"
    echo "  - README.txt (Detailed setup instructions)"
    echo ""
    echo "Quick Start:"
    echo "  1. Transfer ${client_name}.ovpn to client device"
    echo "  2. Import into OpenVPN client software"
    echo "  3. Connect to VPN"
    echo ""
    echo "Management:"
    echo "  - View clients: $0 $server_id --list-clients"
    echo "  - Revoke client: ./revoke-client-openvpn.sh $server_id $client_name"
    echo "  - Server status: systemctl status openvpn-server-$server_id"
    echo ""
    print_warning "Keep the private key (${client_name}.key) secure and never share it!"
    print_status "Configuration files are ready for deployment!"
    print_status "Client can now connect to server '$server_id'!"
}

main() {
    echo "OpenVPN Client Creation Script"
    echo "=============================="
    echo "Compatible with install-openvpn.sh servers"
    echo ""
    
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
        --help|-h)
            usage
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
    validate_client_name "$CLIENT_NAME"
    generate_client_certificate "$SERVER_ID" "$CLIENT_NAME"
    create_client_config "$SERVER_ID" "$CLIENT_NAME"
    create_server_client_config "$SERVER_ID" "$CLIENT_NAME"
    update_client_list "$SERVER_ID" "$CLIENT_NAME"
    display_summary "$SERVER_ID" "$CLIENT_NAME"
}

main "$@"

