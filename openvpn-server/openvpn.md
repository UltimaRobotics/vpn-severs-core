
# OpenVPN Multi-Server Management

This document describes the OpenVPN management scripts that allow running multiple OpenVPN server instances on a single machine, similar to the IKEv2 management system.

## Overview

OpenVPN is a robust, secure VPN solution that offers several advantages:

- **Strong Security**: SSL/TLS-based with RSA certificate authentication
- **Flexibility**: Supports both UDP and TCP protocols
- **Cross-Platform**: Native clients for all major operating systems
- **NAT-Friendly**: Works well behind firewalls and NAT devices
- **Compression**: Built-in LZ4 compression support
- **Reliability**: Mature, well-tested VPN protocol

The OpenVPN management scripts use Easy-RSA for PKI management and support multiple independent server instances on the same machine.

## System Requirements

- Ubuntu 22.04 LTS (recommended)
- Root access
- OpenVPN 2.5+ and Easy-RSA 3.0+
- iptables for firewall management

## Server Management

### Configuration File Format

Each OpenVPN server requires a configuration file with the following format:

```bash
# server1.conf
SERVER_ID=server1
SERVER_IP=192.168.1.100
SERVER_PORT=1194
CLIENT_NET=10.8.1.0/24
DNS_SERVER1=8.8.8.8
DNS_SERVER2=8.8.4.4
PROTOCOL=udp
```

### Installing an OpenVPN Server

```bash
# Create a server configuration file
cat > server1.conf << EOF
SERVER_ID=server1
SERVER_IP=203.0.113.1
SERVER_PORT=1194
CLIENT_NET=10.8.1.0/24
DNS_SERVER1=1.1.1.1
DNS_SERVER2=8.8.8.8
PROTOCOL=udp
EOF

# Install the server
sudo ./install-openvpn.sh server1.conf
```

#### Installation Process

The installation script performs the following actions:

1. **Package Installation**: Installs OpenVPN, Easy-RSA, and dependencies
2. **Directory Structure**: Creates server-specific directories
3. **PKI Initialization**: Sets up Certificate Authority and server certificates
4. **Configuration**: Generates OpenVPN server configuration
5. **Firewall**: Configures iptables rules for the server port
6. **Management Scripts**: Creates start, stop, and status scripts

#### Directory Structure

```
/etc/openvpn-servers/
└── server1/
    ├── config/
    │   ├── server.conf         # OpenVPN server configuration
    │   └── start-server.sh     # Server startup script
    ├── certs/                  # Server certificates
    │   ├── ca.crt             # Certificate Authority
    │   ├── server.crt         # Server certificate
    │   ├── server.key         # Server private key
    │   ├── dh.pem             # Diffie-Hellman parameters
    │   ├── crl.pem            # Certificate Revocation List
    │   └── ta.key             # HMAC authentication key
    ├── pki/                   # Easy-RSA PKI directory
    ├── clients/               # Client configurations
    ├── logs/                  # Server logs
    └── backup/                # Backup directory
```

### Managing Servers

#### Starting a Server

```bash
# Start specific server
sudo /etc/openvpn-servers/server1/start.sh

# Or manually
sudo openvpn --config /etc/openvpn-servers/server1/config/server.conf --daemon
```

#### Stopping a Server

```bash
# Stop specific server
sudo /etc/openvpn-servers/server1/stop.sh

# Or manually
sudo pkill -f "openvpn.*server1"
```

#### Checking Server Status

```bash
# Check server status
sudo /etc/openvpn-servers/server1/status.sh

# View logs
sudo tail -f /etc/openvpn-servers/server1/logs/openvpn.log

# Check connected clients
sudo cat /etc/openvpn-servers/server1/logs/openvpn-status.log
```

### Removing Servers

#### Remove Specific Server

```bash
# List all servers
sudo ./remove-openvpn.sh --list

# Remove specific server
sudo ./remove-openvpn.sh server1
```

#### Remove All Servers

```bash
# Remove all OpenVPN servers and optionally the packages
sudo ./remove-openvpn.sh --all
```

## Client Management

### Creating Clients

#### Basic Client Creation

```bash
# List available servers
sudo ./create-client-openvpn.sh --list-servers

# Create client for specific server
sudo ./create-client-openvpn.sh server1 john-laptop
```

#### Client Files Generated

For each client, the following files are created:

```
/etc/openvpn-servers/server1/clients/john-laptop/
├── john-laptop.ovpn        # Complete configuration (recommended)
├── john-laptop.conf        # Basic configuration file
├── ca.crt                  # CA certificate
├── john-laptop.crt         # Client certificate
├── john-laptop.key         # Client private key
├── ta.key                  # HMAC authentication key
└── README.txt              # Setup instructions
```

### Client Configuration Files

#### Complete Configuration (.ovpn)

The `.ovpn` file contains all certificates and keys embedded inline, making it easy to distribute and import:

```
client
dev tun
proto udp
remote 203.0.113.1 1194
resolv-retry infinite
nobind
cipher AES-256-CBC
auth SHA256
compress lz4-v2
user nobody
group nogroup
persist-key
persist-tun
remote-cert-tls server
verb 3

<ca>
-----BEGIN CERTIFICATE-----
[CA certificate content]
-----END CERTIFICATE-----
</ca>

<cert>
-----BEGIN CERTIFICATE-----
[Client certificate content]
-----END CERTIFICATE-----
</cert>

<key>
-----BEGIN PRIVATE KEY-----
[Client private key content]
-----END PRIVATE KEY-----
</key>

<tls-auth>
[HMAC key content]
</tls-auth>
key-direction 1
```

### Client Setup Instructions

#### Windows

1. Download and install OpenVPN Connect
2. Import the `.ovpn` file
3. Connect to the VPN

#### macOS

1. Download and install Tunnelblick or OpenVPN Connect
2. Import the `.ovpn` file
3. Connect to the VPN

#### Linux

```bash
# Install OpenVPN
sudo apt install openvpn

# Connect using .ovpn file
sudo openvpn --config john-laptop.ovpn

# Or copy separate files to /etc/openvpn/client/
sudo cp john-laptop.conf ca.crt john-laptop.crt john-laptop.key ta.key /etc/openvpn/client/
sudo openvpn --config /etc/openvpn/client/john-laptop.conf
```

#### Android/iOS

1. Install OpenVPN Connect app
2. Import the `.ovpn` profile
3. Connect to VPN

### Listing Clients

```bash
# List clients for specific server
sudo ./create-client-openvpn.sh server1 --list-clients

# Shows active and revoked clients
```

### Revoking Clients

#### Revoke Specific Client

```bash
# List clients for server
sudo ./revoke-client-openvpn.sh server1 --list-clients

# Revoke specific client
sudo ./revoke-client-openvpn.sh server1 john-laptop
```

#### Revocation Process

The revocation script performs:

1. **Certificate Revocation**: Uses Easy-RSA to revoke the certificate
2. **CRL Update**: Updates the Certificate Revocation List
3. **File Removal**: Removes client configuration files
4. **Session Termination**: Disconnects active client sessions
5. **Backup Creation**: Creates backup of revoked client files
6. **List Updates**: Updates active and revoked client lists

## Security Features

### Certificate Management

- **PKI Infrastructure**: Full Easy-RSA PKI implementation
- **CA Isolation**: Each server has its own Certificate Authority
- **Client Certificates**: Unique RSA-2048 certificates per client
- **Certificate Revocation**: CRL support for immediate revocation
- **HMAC Authentication**: Additional TLS-auth layer for security

### Encryption Settings

- **Cipher**: AES-256-CBC for data encryption
- **Authentication**: SHA-256 for packet authentication
- **TLS Version**: TLS 1.2+ for control channel
- **Compression**: LZ4-v2 compression with security mitigations

### Network Security

- **Firewall Integration**: Automatic iptables configuration
- **NAT/Masquerading**: Proper routing for VPN traffic
- **IP Forwarding**: Secure IP forwarding configuration
- **Client Isolation**: Each server operates independently

## Multi-Server Deployment

### Example: Multiple Server Setup

```bash
# Server 1: Main office (UDP)
cat > office.conf << EOF
SERVER_ID=office
SERVER_IP=203.0.113.1
SERVER_PORT=1194
CLIENT_NET=10.8.1.0/24
PROTOCOL=udp
EOF

# Server 2: Remote workers (TCP, different port)
cat > remote.conf << EOF
SERVER_ID=remote
SERVER_IP=203.0.113.1
SERVER_PORT=1195
CLIENT_NET=10.8.2.0/24
PROTOCOL=tcp
EOF

# Server 3: Development team (UDP, different port)
cat > dev.conf << EOF
SERVER_ID=dev
SERVER_IP=203.0.113.1
SERVER_PORT=1196
CLIENT_NET=10.8.3.0/24
PROTOCOL=udp
EOF

# Install all servers
sudo ./install-openvpn.sh office.conf
sudo ./install-openvpn.sh remote.conf
sudo ./install-openvpn.sh dev.conf
```

### Port Management

The scripts automatically:
- Check for port conflicts before installation
- Configure firewall rules for each port
- Support both UDP and TCP protocols
- Allow different client networks per server

### Resource Isolation

Each server maintains:
- Separate PKI infrastructure
- Independent client lists
- Isolated log files
- Separate management interfaces

## Monitoring and Maintenance

### Server Status Monitoring

```bash
# Check all servers
for server in /etc/openvpn-servers/*/; do
    server_id=$(basename "$server")
    echo "=== $server_id ==="
    sudo "$server/status.sh"
    echo
done
```

### Log Analysis

```bash
# Server logs
sudo tail -f /etc/openvpn-servers/server1/logs/openvpn.log

# Connection status
sudo cat /etc/openvpn-servers/server1/logs/openvpn-status.log

# Client connections
sudo grep "CLIENT_LIST" /etc/openvpn-servers/server1/logs/openvpn-status.log
```

### Backup and Recovery

#### Manual Backup

```bash
# Backup entire server
sudo tar -czf server1-backup-$(date +%Y%m%d).tar.gz /etc/openvpn-servers/server1/

# Backup certificates only
sudo tar -czf server1-certs-$(date +%Y%m%d).tar.gz /etc/openvpn-servers/server1/certs/
```

#### Automated Backup

```bash
#!/bin/bash
# backup-openvpn.sh
BACKUP_DIR="/backup/openvpn"
DATE=$(date +%Y%m%d-%H%M%S)

mkdir -p "$BACKUP_DIR"

for server_dir in /etc/openvpn-servers/*/; do
    if [ -d "$server_dir" ]; then
        server_id=$(basename "$server_dir")
        tar -czf "$BACKUP_DIR/${server_id}-${DATE}.tar.gz" "$server_dir"
        echo "Backed up: $server_id"
    fi
done
```

## Troubleshooting

### Common Issues

#### 1. Server Won't Start

```bash
# Check configuration syntax
sudo openvpn --config /etc/openvpn-servers/server1/config/server.conf --test-crypto

# Check port availability
sudo netstat -tuln | grep :1194

# Check firewall
sudo iptables -L -n | grep 1194
```

#### 2. Client Connection Issues

```bash
# Check server logs
sudo tail -f /etc/openvpn-servers/server1/logs/openvpn.log

# Verify certificates
sudo openssl verify -CAfile /etc/openvpn-servers/server1/certs/ca.crt \
    /etc/openvpn-servers/server1/pki/pki/issued/client.crt

# Check client revocation
sudo openssl crl -in /etc/openvpn-servers/server1/certs/crl.pem -text
```

#### 3. Network Connectivity Problems

```bash
# Check IP forwarding
cat /proc/sys/net/ipv4/ip_forward

# Check NAT rules
sudo iptables -t nat -L -n

# Check routing
ip route show
```

### Performance Tuning

#### Server Optimization

```bash
# In server configuration, add:
# sndbuf 0
# rcvbuf 0
# fast-io
# tun-mtu 1500
# fragment 1300
# mssfix 1200
```

#### Client Optimization

```bash
# In client configuration, add:
# sndbuf 0
# rcvbuf 0
# fast-io
```

## Integration Examples

### Enterprise Integration

```bash
#!/bin/bash
# create-department-vpn.sh
DEPARTMENT="$1"
BASE_IP="$2"
PORT="$3"

cat > "${DEPARTMENT}.conf" << EOF
SERVER_ID=${DEPARTMENT}
SERVER_IP=vpn.company.com
SERVER_PORT=${PORT}
CLIENT_NET=10.8.${BASE_IP}.0/24
DNS_SERVER1=10.0.1.1
DNS_SERVER2=10.0.1.2
PROTOCOL=udp
EOF

sudo ./install-openvpn.sh "${DEPARTMENT}.conf"
echo "VPN server created for ${DEPARTMENT} department"
```

### Automated Client Provisioning

```bash
#!/bin/bash
# provision-user.sh
SERVER_ID="$1"
USERNAME="$2"
EMAIL="$3"

sudo ./create-client-openvpn.sh "$SERVER_ID" "$USERNAME"

# Email configuration to user
CLIENT_DIR="/etc/openvpn-servers/$SERVER_ID/clients/$USERNAME"
if [ -f "$CLIENT_DIR/$USERNAME.ovpn" ]; then
    echo "VPN configuration created for $USERNAME ($EMAIL)"
    echo "Configuration file: $CLIENT_DIR/$USERNAME.ovpn"
    # Add email sending logic here
fi
```

This comprehensive OpenVPN management system provides enterprise-grade capabilities while maintaining the flexibility to run multiple independent VPN servers on a single machine, making it ideal for organizations with complex networking requirements.

