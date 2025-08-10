
#!/bin/bash

# OpenVPN Server Installation Script for Ubuntu 22.04
# This script installs and configures OpenVPN servers using configuration files
# Supports multiple server instances on the same machine

set -e

# Colors for output
RED='\033[0;31m'
GREEN='\033[0;32m'
YELLOW='\033[1;33m'
NC='\033[0m' # No Color

# Global variables - CONFIG_FILE will be set after parsing args
CONFIG_FILE=""
SERVER_ID=""
SERVER_IP=""
SERVER_PORT=""
CLIENT_NET=""
DNS_SERVER1="8.8.8.8"
DNS_SERVER2="8.8.4.4"
PROTOCOL="udp"
BASE_DIR="/etc/openvpn-servers"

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

check_system_requirements() {
    print_status "Checking system requirements..."
    
    # Check if TUN/TAP is available
    if [ ! -c /dev/net/tun ]; then
        print_error "TUN/TAP device not available. Please enable TUN/TAP support."
        exit 1
    fi
    
    # Check if we can create network namespaces (for container environments)
    if ! ip netns list >/dev/null 2>&1; then
        print_warning "Network namespace operations may not be available"
    fi
    
    print_status "System requirements check passed"
}

usage() {
    echo "Usage: $0 <config_file>"
    echo ""
    echo "Configuration file format (.conf):"
    echo "  SERVER_ID=server1"
    echo "  SERVER_IP=192.168.1.100"
    echo "  SERVER_PORT=1194"
    echo "  CLIENT_NET=10.8.1.0/24"
    echo "  DNS_SERVER1=8.8.8.8"
    echo "  DNS_SERVER2=8.8.4.4"
    echo "  PROTOCOL=udp"
    echo ""
    echo "Examples:"
    echo "  $0 server1.conf"
    echo "  $0 /path/to/server-config.conf"
    exit 1
}

validate_port() {
    local port="$1"
    if ! echo "$port" | grep -E '^[0-9]+$' >/dev/null 2>&1; then
        print_error "SERVER_PORT must be a valid integer"
        exit 1
    fi
    if [ "$port" -lt 1 ] || [ "$port" -gt 65535 ]; then
        print_error "SERVER_PORT must be between 1 and 65535"
        exit 1
    fi
    # Check for management port collision
    local mgmt_port=$((port + 1000))
    if [ "$mgmt_port" -gt 65535 ]; then
        print_error "SERVER_PORT too high - management port would exceed 65535"
        exit 1
    fi
}

load_config() {
    local config_file="$1"
    
    if [ ! -f "$config_file" ]; then
        print_error "Configuration file not found: $config_file"
        exit 1
    fi
    
    print_status "Loading configuration from: $config_file"
    
    # Source the configuration file
    . "$config_file"
    
    # Validate required parameters
    if [ -z "$SERVER_ID" ]; then
        print_error "SERVER_ID not defined in configuration file"
        exit 1
    fi
    
    if [ -z "$SERVER_IP" ]; then
        print_error "SERVER_IP not defined in configuration file"
        exit 1
    fi
    
    if [ -z "$SERVER_PORT" ]; then
        print_error "SERVER_PORT not defined in configuration file"
        exit 1
    fi
    
    if [ -z "$CLIENT_NET" ]; then
        print_error "CLIENT_NET not defined in configuration file"
        exit 1
    fi
    
    # Validate SERVER_PORT
    validate_port "$SERVER_PORT"
    
    # Set defaults for optional parameters
    [ -z "$DNS_SERVER1" ] && DNS_SERVER1="8.8.8.8"
    [ -z "$DNS_SERVER2" ] && DNS_SERVER2="8.8.4.4"
    [ -z "$PROTOCOL" ] && PROTOCOL="udp"
    
    print_status "Configuration loaded - Server ID: $SERVER_ID, IP: $SERVER_IP, Port: $SERVER_PORT"
}

check_server_exists() {
    if [ -d "$BASE_DIR/$SERVER_ID" ]; then
        print_error "Server '$SERVER_ID' already exists"
        print_error "Use remove-openvpn.sh to remove it first, or choose a different SERVER_ID"
        exit 1
    fi
}

check_port_conflict() {
    local port="$1"
    
    # Check if port is already in use by another OpenVPN server
    if [ -d "$BASE_DIR" ]; then
        for server_dir in "$BASE_DIR"/*; do
            if [ -d "$server_dir" ] && [ -f "$server_dir/config.conf" ]; then
                local existing_port=$(grep "^SERVER_PORT=" "$server_dir/config.conf" | cut -d'=' -f2)
                if [ "$existing_port" = "$port" ]; then
                    local existing_id=$(basename "$server_dir")
                    print_error "Port $port is already used by server '$existing_id'"
                    exit 1
                fi
            fi
        done
    fi
    
    # Check if port is in use by other services
    if command -v netstat >/dev/null 2>&1; then
        if netstat -tuln 2>/dev/null | grep -q ":$port "; then
            print_error "Port $port is already in use by another service"
            exit 1
        fi
    elif command -v ss >/dev/null 2>&1; then
        if ss -tuln 2>/dev/null | grep -q ":$port "; then
            print_error "Port $port is already in use by another service"
            exit 1
        fi
    fi
    
    # Check management port too
    local mgmt_port=$((port + 1000))
    if command -v netstat >/dev/null 2>&1; then
        if netstat -tuln 2>/dev/null | grep -q ":$mgmt_port "; then
            print_error "Management port $mgmt_port is already in use"
            exit 1
        fi
    elif command -v ss >/dev/null 2>&1; then
        if ss -tuln 2>/dev/null | grep -q ":$mgmt_port "; then
            print_error "Management port $mgmt_port is already in use"
            exit 1
        fi
    fi
}

add_module_if_missing() {
    local module="$1"
    local modules_file="/etc/modules-load.d/openvpn.conf"
    
    if [ ! -f "$modules_file" ] || ! grep -q "^$module$" "$modules_file"; then
        echo "$module" >> "$modules_file"
    fi
}

install_packages() {
    print_status "Updating package repositories..."
    export DEBIAN_FRONTEND=noninteractive
    apt update || { print_error "Failed to update package repositories"; exit 1; }
    
    print_status "Installing comprehensive OpenVPN dependencies..."
    
    # Core OpenVPN packages
    apt install -y \
        openvpn \
        easy-rsa \
        openssl \
        ca-certificates || { print_error "Failed to install core packages"; exit 1; }
    
    # Network and firewall tools
    apt install -y \
        iptables \
        iptables-persistent \
        netfilter-persistent \
        ufw \
        iproute2 \
        net-tools \
        bridge-utils || { print_error "Failed to install network packages"; exit 1; }
    
    # System utilities and monitoring
    apt install -y \
        curl \
        wget \
        gnupg \
        lsb-release \
        software-properties-common \
        apt-transport-https \
        psmisc \
        procps \
        coreutils \
        util-linux || { print_error "Failed to install system utilities"; exit 1; }
    
    # Compression and crypto libraries
    apt install -y \
        liblz4-tool \
        liblzo2-2 || { print_error "Failed to install compression libraries"; exit 1; }
    
    # Optional but useful packages (allow failure)
    apt install -y \
        htop \
        iotop \
        tcpdump \
        nmap \
        telnet \
        dnsutils \
        iputils-ping \
        traceroute 2>/dev/null || print_warning "Some optional packages failed to install"
    
    # Ensure systemd services are available
    if command -v systemctl >/dev/null 2>&1; then
        print_status "systemd detected - enabling required services"
        systemctl enable netfilter-persistent || print_warning "Failed to enable netfilter-persistent"
    fi
    
    # Enable IP forwarding kernel modules
    if ! lsmod | grep -q ip_tables; then
        modprobe ip_tables || print_warning "Failed to load ip_tables module"
    fi
    
    if ! lsmod | grep -q iptable_nat; then
        modprobe iptable_nat || print_warning "Failed to load iptable_nat module"
    fi
    
    if ! lsmod | grep -q tun; then
        modprobe tun || print_warning "Failed to load tun module"
    fi
    
    # Make modules persistent - only add if not already present
    mkdir -p /etc/modules-load.d
    add_module_if_missing "tun"
    add_module_if_missing "ip_tables"
    add_module_if_missing "iptable_nat"
    
    print_status "Package installation completed successfully"
}

create_server_structure() {
    print_status "Creating server directory structure..."
    
    # Create main server directory
    mkdir -p "$BASE_DIR/$SERVER_ID"
    mkdir -p "$BASE_DIR/$SERVER_ID/config"
    mkdir -p "$BASE_DIR/$SERVER_ID/certs"
    mkdir -p "$BASE_DIR/$SERVER_ID/clients"
    mkdir -p "$BASE_DIR/$SERVER_ID/logs"
    mkdir -p "$BASE_DIR/$SERVER_ID/backup"
    mkdir -p "$BASE_DIR/$SERVER_ID/pki"
    
    # Set permissions
    chmod 700 "$BASE_DIR/$SERVER_ID"
    chmod 700 "$BASE_DIR/$SERVER_ID/certs"
    chmod 700 "$BASE_DIR/$SERVER_ID/clients"
    chmod 700 "$BASE_DIR/$SERVER_ID/pki"
    
    # Copy configuration file to server directory
    cp "$CONFIG_FILE" "$BASE_DIR/$SERVER_ID/config.conf"
    
    print_status "Server structure created at: $BASE_DIR/$SERVER_ID"
}

initialize_pki() {
    print_status "Initializing PKI for server '$SERVER_ID'..."
    
    local pki_dir="$BASE_DIR/$SERVER_ID/pki"
    local cert_dir="$BASE_DIR/$SERVER_ID/certs"
    
    # Initialize Easy-RSA
    cd "$pki_dir"
    
    # Copy Easy-RSA files
    if [ -d "/usr/share/easy-rsa" ]; then
        cp -r /usr/share/easy-rsa/* .
    elif [ -d "/etc/easy-rsa" ]; then
        cp -r /etc/easy-rsa/* .
    else
        print_error "Easy-RSA not found in expected locations"
        exit 1
    fi
    
    # Set up Easy-RSA environment for batch mode
    export EASYRSA_BATCH=1
    export EASYRSA_PKI="$pki_dir/pki"
    export EASYRSA_REQ_COUNTRY="US"
    export EASYRSA_REQ_PROVINCE="CA"
    export EASYRSA_REQ_CITY="SanFrancisco"
    export EASYRSA_REQ_ORG="OpenVPN-Server"
    export EASYRSA_REQ_EMAIL="admin@openvpn-server.local"
    export EASYRSA_REQ_OU="OpenVPN"
    export EASYRSA_REQ_CN="$SERVER_ID-CA"
    export EASYRSA_KEY_SIZE=2048
    export EASYRSA_ALGO=rsa
    export EASYRSA_CA_EXPIRE=3650
    export EASYRSA_CERT_EXPIRE=3650
    
    # Initialize PKI
    ./easyrsa init-pki
    
    # Build CA in batch mode
    ./easyrsa build-ca nopass
    
    # Generate DH parameters
    ./easyrsa gen-dh
    
    # Build server certificate
    ./easyrsa build-server-full "$SERVER_ID-server" nopass
    
    # Generate HMAC key
    openvpn --genkey secret ta.key
    
    # Generate CRL
    ./easyrsa gen-crl
    
    # Copy certificates to certs directory
    cp pki/ca.crt "$cert_dir/"
    cp pki/issued/"$SERVER_ID-server.crt" "$cert_dir/server.crt"
    cp pki/private/"$SERVER_ID-server.key" "$cert_dir/server.key"
    cp pki/dh.pem "$cert_dir/"
    cp pki/crl.pem "$cert_dir/"
    cp ta.key "$cert_dir/"
    
    # Set proper permissions - ensure openvpn can read files
    chown -R root:root "$cert_dir"
    chmod 644 "$cert_dir"/*.crt
    chmod 644 "$cert_dir"/*.pem
    chmod 600 "$cert_dir"/*.key
    chmod 600 "$cert_dir/ta.key"
    
    print_status "PKI initialized successfully"
}

create_server_config() {
    print_status "Creating OpenVPN configuration for server '$SERVER_ID'..."
    
    local config_dir="$BASE_DIR/$SERVER_ID/config"
    local cert_dir="$BASE_DIR/$SERVER_ID/certs"
    
    # Extract network and netmask from CLIENT_NET
    local network=$(echo "$CLIENT_NET" | cut -d'/' -f1)
    local cidr=$(echo "$CLIENT_NET" | cut -d'/' -f2)
    local netmask
    
    case $cidr in
        24) netmask="255.255.255.0" ;;
        16) netmask="255.255.0.0" ;;
        8) netmask="255.0.0.0" ;;
        *) netmask="255.255.255.0" ;;
    esac
    
    # Use a server-specific device name
    local dev_name="tun-$SERVER_ID"
    
    # Create server configuration
    cat > "$config_dir/server.conf" << EOF
# OpenVPN Server Configuration: $SERVER_ID
# Generated on $(date)

# Network settings
port $SERVER_PORT
proto $PROTOCOL
dev $dev_name

# SSL/TLS root certificate (ca), certificate
# (cert), and private key (key)
ca $cert_dir/ca.crt
cert $cert_dir/server.crt
key $cert_dir/server.key

# Diffie hellman parameters
dh $cert_dir/dh.pem

# Network topology
topology subnet

# Configure server mode and supply a VPN subnet
server $network $netmask

# Maintain a record of client <-> virtual IP address
# associations in this file
ifconfig-pool-persist $BASE_DIR/$SERVER_ID/logs/ipp.txt

# Configure server mode for ethernet bridging
# Push routes to the client to allow it
# to reach other private subnets behind
# the server
push "redirect-gateway def1 bypass-dhcp"

# Certain Windows-specific network settings
# can be pushed to clients
push "dhcp-option DNS $DNS_SERVER1"
push "dhcp-option DNS $DNS_SERVER2"

# The keepalive directive causes ping-like
# messages to be sent back and forth over
# the link so that each side knows when
# the other side has gone down
keepalive 10 120

# Use tls-crypt for security (replaces tls-auth)
tls-crypt $cert_dir/ta.key

# Select a cryptographic cipher
cipher AES-256-GCM
data-ciphers AES-256-GCM:AES-128-GCM:AES-256-CBC

# Authentication digest
auth SHA256

# Enable compression on the VPN link
compress lz4-v2
push "compress lz4-v2"

# The maximum number of concurrently connected clients
max-clients 100

# It's a good idea to reduce the OpenVPN
# daemon's privileges after initialization
user nobody
group nogroup

# The persist options will try to avoid
# accessing certain resources on restart
# that may no longer be accessible because
# of the privilege downgrade
persist-key
persist-tun

# Output a short status file showing
# current connections
status $BASE_DIR/$SERVER_ID/logs/openvpn-status.log

# Set the appropriate level of log
# file verbosity
log-append $BASE_DIR/$SERVER_ID/logs/openvpn.log
verb 3

# Silence repeating messages
mute 20

# Client configuration directory
client-config-dir $BASE_DIR/$SERVER_ID/clients

# Certificate Revocation List
crl-verify $cert_dir/crl.pem

# Server certificate validation
remote-cert-tls client

# Enable management interface
management 127.0.0.1 $(($SERVER_PORT + 1000))

# Security enhancements
tls-version-min 1.2

# Explicit exit notify
explicit-exit-notify 1
EOF

    # Create PID file directory for proper process management
    mkdir -p /var/run/openvpn
    
    chmod +x "$config_dir"
    
    print_status "Server configuration created"
}

add_iptables_rule_if_missing() {
    local rule="$1"
    if ! iptables -C $rule 2>/dev/null; then
        iptables -A $rule
    fi
}

configure_firewall() {
    print_status "Configuring firewall for port $SERVER_PORT..."
    
    # Enable IP forwarding (only once)
    if ! grep -q "net.ipv4.ip_forward=1" /etc/sysctl.conf; then
        echo 'net.ipv4.ip_forward=1' >> /etc/sysctl.conf
    fi
    
    # Apply IP forwarding immediately
    echo 1 > /proc/sys/net/ipv4/ip_forward
    sysctl -p >/dev/null 2>&1
    
    # Determine the default network interface
    DEFAULT_INTERFACE=$(ip route | grep default | awk '{print $5}' | head -1)
    if [ -z "$DEFAULT_INTERFACE" ]; then
        DEFAULT_INTERFACE="eth0"
        print_warning "Could not determine default interface, using eth0"
    fi
    
    # Add firewall rules for this server's port (idempotent)
    add_iptables_rule_if_missing "INPUT -p $PROTOCOL --dport $SERVER_PORT -j ACCEPT"
    add_iptables_rule_if_missing "FORWARD -i tun+ -j ACCEPT"
    add_iptables_rule_if_missing "FORWARD -i tun+ -o $DEFAULT_INTERFACE -m state --state RELATED,ESTABLISHED -j ACCEPT"
    add_iptables_rule_if_missing "FORWARD -i $DEFAULT_INTERFACE -o tun+ -m state --state RELATED,ESTABLISHED -j ACCEPT"
    
    # NAT for VPN traffic (idempotent)
    if ! iptables -t nat -C POSTROUTING -s "$CLIENT_NET" -o "$DEFAULT_INTERFACE" -j MASQUERADE 2>/dev/null; then
        iptables -t nat -A POSTROUTING -s "$CLIENT_NET" -o "$DEFAULT_INTERFACE" -j MASQUERADE
    fi
    
    # Allow loopback traffic (idempotent)
    add_iptables_rule_if_missing "INPUT -i lo -j ACCEPT"
    add_iptables_rule_if_missing "OUTPUT -o lo -j ACCEPT"
    
    # Save iptables rules
    mkdir -p /etc/iptables
    iptables-save > /etc/iptables/rules.v4
    
    # Ensure rules persist after reboot
    if command -v netfilter-persistent >/dev/null 2>&1; then
        netfilter-persistent save >/dev/null 2>&1 || print_warning "Failed to save netfilter rules"
    fi
    
    print_status "Firewall configured for server '$SERVER_ID'"
}

create_management_scripts() {
    print_status "Creating server management scripts..."
    
    local script_dir="$BASE_DIR/$SERVER_ID"
    local pid_file="/var/run/openvpn/openvpn-$SERVER_ID.pid"
    
    # Create server start script
    cat > "$script_dir/start.sh" << EOF
#!/bin/bash
SERVER_CONFIG="$BASE_DIR/$SERVER_ID/config/server.conf"
PID_FILE="$pid_file"

if [ ! -f "\$SERVER_CONFIG" ]; then
    echo "Server configuration not found"
    exit 1
fi

if [ -f "\$PID_FILE" ] && kill -0 \$(cat "\$PID_FILE") 2>/dev/null; then
    echo "Server '$SERVER_ID' is already running"
    exit 1
fi

echo "Starting OpenVPN server: $SERVER_ID"
openvpn --config "\$SERVER_CONFIG" --daemon "openvpn-$SERVER_ID" --writepid "\$PID_FILE"
echo "Server '$SERVER_ID' started"
EOF
    
    # Create server stop script
    cat > "$script_dir/stop.sh" << EOF
#!/bin/bash
PID_FILE="$pid_file"

if [ -f "\$PID_FILE" ]; then
    PID=\$(cat "\$PID_FILE")
    if kill -0 "\$PID" 2>/dev/null; then
        echo "Stopping OpenVPN server: $SERVER_ID"
        kill "\$PID"
        rm -f "\$PID_FILE"
        echo "Server '$SERVER_ID' stopped"
    else
        echo "Server '$SERVER_ID' was not running (stale PID file)"
        rm -f "\$PID_FILE"
    fi
else
    echo "Server '$SERVER_ID' is not running"
fi
EOF
    
    # Create server status script
    cat > "$script_dir/status.sh" << EOF
#!/bin/bash
PID_FILE="$pid_file"

if [ -f "\$PID_FILE" ] && kill -0 \$(cat "\$PID_FILE") 2>/dev/null; then
    echo "Server '$SERVER_ID' is running (PID: \$(cat "\$PID_FILE"))"
    echo "Status file: $BASE_DIR/$SERVER_ID/logs/openvpn-status.log"
    if [ -f "$BASE_DIR/$SERVER_ID/logs/openvpn-status.log" ]; then
        echo "Connected clients:"
        grep "^CLIENT_LIST" "$BASE_DIR/$SERVER_ID/logs/openvpn-status.log" | cut -d',' -f2,3,4
    fi
else
    echo "Server '$SERVER_ID' is not running"
fi
EOF
    
    # Set proper executable permissions
    chmod 755 "$script_dir/start.sh"
    chmod 755 "$script_dir/stop.sh" 
    chmod 755 "$script_dir/status.sh"
    
    print_status "Management scripts created"
}

create_systemd_service() {
    print_status "Creating systemd service for server '$SERVER_ID'..."
    
    local pid_file="/var/run/openvpn/openvpn-$SERVER_ID.pid"
    
    # Create systemd service file - use Type=notify for better integration
    cat > "/etc/systemd/system/openvpn-server-$SERVER_ID.service" << EOF
[Unit]
Description=OpenVPN Server $SERVER_ID
After=network.target
Wants=network.target

[Service]
Type=notify
ExecStart=/usr/sbin/openvpn --config $BASE_DIR/$SERVER_ID/config/server.conf
ExecReload=/bin/kill -HUP \$MAINPID
KillMode=process
Restart=on-failure
RestartSec=5
User=root
Group=root
PIDFile=$pid_file

[Install]
WantedBy=multi-user.target
EOF
    
    # Reload systemd and enable service
    if command -v systemctl >/dev/null 2>&1; then
        systemctl daemon-reload
        systemctl enable "openvpn-server-$SERVER_ID.service" || print_warning "Failed to enable systemd service"
        print_status "Systemd service created and enabled"
    else
        print_warning "systemctl not available, service not created"
    fi
}

display_summary() {
    print_status "OpenVPN Server '$SERVER_ID' installation completed successfully!"
    echo ""
    echo "==============================================="
    echo "Server Configuration Summary:"
    echo "==============================================="
    echo "Server ID: $SERVER_ID"
    echo "Server IP: $SERVER_IP"
    echo "Server Port: $SERVER_PORT"
    echo "Protocol: $PROTOCOL"
    echo "Client Network: $CLIENT_NET"
    echo "DNS Servers: $DNS_SERVER1, $DNS_SERVER2"
    echo ""
    echo "Server directory: $BASE_DIR/$SERVER_ID"
    echo "Configuration file: $BASE_DIR/$SERVER_ID/config/server.conf"
    echo "Certificates: $BASE_DIR/$SERVER_ID/certs/"
    echo "PKI directory: $BASE_DIR/$SERVER_ID/pki/"
    echo ""
    echo "Management commands:"
    echo "  Start server:  $BASE_DIR/$SERVER_ID/start.sh"
    echo "  Stop server:   $BASE_DIR/$SERVER_ID/stop.sh"
    echo "  Server status: $BASE_DIR/$SERVER_ID/status.sh"
    echo ""
    echo "Systemd service:"
    echo "  Start:   systemctl start openvpn-server-$SERVER_ID"
    echo "  Stop:    systemctl stop openvpn-server-$SERVER_ID"
    echo "  Status:  systemctl status openvpn-server-$SERVER_ID"
    echo "  Enable:  systemctl enable openvpn-server-$SERVER_ID"
    echo ""
    echo "Client management:"
    echo "  Create client: ./create-client-openvpn.sh $SERVER_ID <client_name>"
    echo "  Revoke client: ./revoke-client-openvpn.sh $SERVER_ID <client_name>"
    echo ""
    echo "Server management:"
    echo "  Remove server: ./remove-openvpn.sh $SERVER_ID"
    echo ""
    print_warning "Backup the server directory for disaster recovery!"
    print_status "Installation completed!"
}

main() {
    echo "OpenVPN Multi-Server Installation Script"
    echo "========================================"
    
    if [ $# -ne 1 ]; then
        usage
    fi
    
    CONFIG_FILE="$1"  # Set CONFIG_FILE after getting it from args
    
    check_root
    check_system_requirements
    load_config "$CONFIG_FILE"
    check_server_exists
    check_port_conflict "$SERVER_PORT"
    install_packages
    create_server_structure
    initialize_pki
    create_server_config
    configure_firewall
    create_management_scripts
    create_systemd_service
    display_summary
}

main "$@"




