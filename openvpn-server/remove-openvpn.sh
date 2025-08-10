#!/bin/bash

# OpenVPN Server Removal Script for Ubuntu 22.04
# This script removes specific OpenVPN server instances with complete purge

set -e

# Colors for output
RED='\033[0;31m'
GREEN='\033[0;32m'
YELLOW='\033[1;33m'
NC='\033[0m' # No Color

BASE_DIR="/etc/openvpn-servers"
SERVER_ID=""
FORCE_REMOVAL=false
PURGE_ALL=false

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
    echo "Usage: $0 [--purge-all] [--force] [SERVER_ID]"
    echo ""
    echo "Options:"
    echo "  --purge-all    Remove all OpenVPN servers and related services"
    echo "  --force        Force removal without confirmation"
    echo "  SERVER_ID      Specific server to remove (required unless --purge-all)"
    echo ""
    echo "Examples:"
    echo "  $0 openvpn-0"
    echo "  $0 --force openvpn-0"
    echo "  $0 --purge-all"
    echo "  $0 --purge-all --force"
    exit 1
}

parse_arguments() {
    while [ $# -gt 0 ]; do
        case $1 in
            --purge-all)
                PURGE_ALL=true
                shift
                ;;
            --force)
                FORCE_REMOVAL=true
                shift
                ;;
            --help|-h)
                usage
                ;;
            -*)
                print_error "Unknown option: $1"
                usage
                ;;
            *)
                if [ -z "$SERVER_ID" ]; then
                    SERVER_ID="$1"
                else
                    print_error "Multiple server IDs specified"
                    usage
                fi
                shift
                ;;
        esac
    done

    # Validate arguments
    if [ "$PURGE_ALL" = false ] && [ -z "$SERVER_ID" ]; then
        print_error "SERVER_ID is required unless --purge-all is specified"
        usage
    fi

    if [ "$PURGE_ALL" = true ] && [ -n "$SERVER_ID" ]; then
        print_error "Cannot specify SERVER_ID with --purge-all"
        usage
    fi
}

confirm_removal() {
    local message="$1"

    if [ "$FORCE_REMOVAL" = true ]; then
        print_warning "Force removal enabled - skipping confirmation"
        return 0
    fi

    echo -e "${YELLOW}$message${NC}"
    read -p "Are you sure? [y/N]: " -r
    if [[ ! $REPLY =~ ^[Yy]$ ]]; then
        print_status "Operation cancelled"
        exit 0
    fi
}

stop_server_processes() {
    local server_id="$1"

    print_status "Stopping OpenVPN server '$server_id'..."

    # Stop systemd service if exists
    if systemctl is-active --quiet "openvpn-server-$server_id" 2>/dev/null; then
        systemctl stop "openvpn-server-$server_id" || true
        print_status "Systemd service stopped"
    fi

    # Kill any remaining processes
    local pid_file="/var/run/openvpn/openvpn-$server_id.pid"
    if [ -f "$pid_file" ]; then
        local pid=$(cat "$pid_file")
        if kill -0 "$pid" 2>/dev/null; then
            kill "$pid" || true
            sleep 2
            if kill -0 "$pid" 2>/dev/null; then
                kill -9 "$pid" || true
            fi
        fi
        rm -f "$pid_file"
    fi

    # Kill by process name pattern
    pkill -f "openvpn.*$server_id" || true

    print_status "Server processes stopped"
}

remove_systemd_service() {
    local server_id="$1"

    print_status "Removing systemd service for '$server_id'..."

    local service_file="/etc/systemd/system/openvpn-server-$server_id.service"

    if [ -f "$service_file" ]; then
        # Disable and stop service
        systemctl disable "openvpn-server-$server_id" 2>/dev/null || true
        systemctl stop "openvpn-server-$server_id" 2>/dev/null || true

        # Remove service file
        rm -f "$service_file"

        # Reload systemd
        systemctl daemon-reload
        systemctl reset-failed "openvpn-server-$server_id" 2>/dev/null || true

        print_status "Systemd service removed"
    else
        print_status "No systemd service found"
    fi
}

remove_firewall_rules() {
    local server_id="$1"

    print_status "Removing firewall rules for '$server_id'..."

    # Load server configuration to get port and client network
    local config_file="$BASE_DIR/$server_id/config.conf"
    if [ -f "$config_file" ]; then
        . "$config_file"

        # Remove specific rules for this server
        if [ -n "$SERVER_PORT" ]; then
            iptables -D INPUT -p udp --dport "$SERVER_PORT" -j ACCEPT 2>/dev/null || true
            iptables -D INPUT -p tcp --dport "$SERVER_PORT" -j ACCEPT 2>/dev/null || true
        fi

        if [ -n "$CLIENT_NET" ]; then
            # Get default interface
            local default_interface=$(ip route | grep default | awk '{print $5}' | head -1)
            if [ -n "$default_interface" ]; then
                iptables -t nat -D POSTROUTING -s "$CLIENT_NET" -o "$default_interface" -j MASQUERADE 2>/dev/null || true
            fi
        fi
    fi

    print_status "Firewall rules cleaned"
}

remove_server_network_config() {
    local server_id="$1"

    print_status "Removing network configuration for server '$server_id'..."

    # Remove any network interface configuration files
    rm -f "/etc/systemd/network/tun$server_id.network" 2>/dev/null || true
    rm -f "/etc/network/interfaces.d/tun$server_id" 2>/dev/null || true

    # Remove any routing table entries
    if [ -f "$BASE_DIR/$server_id/config.conf" ]; then
        . "$BASE_DIR/$server_id/config.conf"
        if [ -n "$CLIENT_NET" ]; then
            ip route del "$CLIENT_NET" 2>/dev/null || true
        fi
    fi

    print_status "Network configuration removed"
}

remove_server_directory() {
    local server_id="$1"

    print_status "Removing server directory..."

    # Create comprehensive backup
    local backup_dir="/tmp/openvpn-backup-$server_id-$(date +%Y%m%d_%H%M%S)"
    if [ -d "$BASE_DIR/$server_id" ]; then
        cp -r "$BASE_DIR/$server_id" "$backup_dir"
        print_status "Final backup created at: $backup_dir"

        # Remove server directory completely
        rm -rf "$BASE_DIR/$server_id"
        print_status "Server directory removed"
    fi

    # Clean up any leftover files
    rm -f "/var/log/openvpn-$server_id.log" 2>/dev/null || true
    rm -f "/tmp/openvpn-$server_id.tmp" 2>/dev/null || true
}

cleanup_kernel_modules() {
    print_status "Cleaning up kernel modules configuration..."

    # Only clean if no other OpenVPN servers exist
    if [ ! -d "$BASE_DIR" ] || [ -z "$(ls -A "$BASE_DIR" 2>/dev/null)" ]; then
        if [ -f "/etc/modules-load.d/openvpn.conf" ]; then
            rm -f /etc/modules-load.d/openvpn.conf
            print_status "Removed OpenVPN modules configuration"
        fi
    fi
}

remove_single_server() {
    local server_id="$1"

    if [ ! -d "$BASE_DIR/$server_id" ]; then
        print_error "Server '$server_id' does not exist"
        exit 1
    fi

    confirm_removal "This will completely remove OpenVPN server '$server_id' and all its data."

    print_status "Removing OpenVPN server '$server_id'..."

    stop_server_processes "$server_id"
    remove_systemd_service "$server_id"
    remove_firewall_rules "$server_id"
    remove_server_network_config "$server_id"
    remove_server_directory "$server_id"

    print_status "Server '$server_id' removed successfully"
}

purge_all_servers() {
    confirm_removal "This will remove ALL OpenVPN servers and related services from this system."

    print_status "Starting complete OpenVPN purge..."

    # Find all servers
    local servers=()
    if [ -d "$BASE_DIR" ]; then
        for server_dir in "$BASE_DIR"/*; do
            if [ -d "$server_dir" ]; then
                local server_id=$(basename "$server_dir")
                servers+=("$server_id")
            fi
        done
    fi

    if [ ${#servers[@]} -eq 0 ]; then
        print_warning "No OpenVPN servers found"
    else
        print_status "Found ${#servers[@]} server(s): ${servers[*]}"

        # Remove each server
        for server_id in "${servers[@]}"; do
            print_status "Removing server: $server_id"
            stop_server_processes "$server_id"
            remove_systemd_service "$server_id"
            remove_firewall_rules "$server_id"
            remove_server_network_config "$server_id"
        done
    fi

    # Remove base directory
    if [ -d "$BASE_DIR" ]; then
        local backup_dir="/tmp/openvpn-backup-all-$(date +%Y%m%d_%H%M%S)"
        cp -r "$BASE_DIR" "$backup_dir"
        print_status "Complete backup created at: $backup_dir"
        rm -rf "$BASE_DIR"
        print_status "Base directory removed"
    fi

    # Stop all OpenVPN services
    print_status "Stopping all OpenVPN services..."
    systemctl stop openvpn-server@* 2>/dev/null || true
    systemctl disable openvpn-server@* 2>/dev/null || true
    pkill -f openvpn || true

    # Remove all OpenVPN systemd services
    print_status "Removing all OpenVPN systemd services..."
    for service_file in /etc/systemd/system/openvpn-server-*.service; do
        if [ -f "$service_file" ]; then
            local service_name=$(basename "$service_file")
            systemctl stop "$service_name" 2>/dev/null || true
            systemctl disable "$service_name" 2>/dev/null || true
            rm -f "$service_file"
        fi
    done
    systemctl daemon-reload

    # Clean up firewall rules (generic OpenVPN cleanup)
    print_status "Cleaning up firewall rules..."
    iptables -F INPUT 2>/dev/null || true
    iptables -F FORWARD 2>/dev/null || true
    iptables -t nat -F POSTROUTING 2>/dev/null || true

    # Save cleaned rules
    if command -v iptables-save >/dev/null 2>&1; then
        mkdir -p /etc/iptables
        iptables-save > /etc/iptables/rules.v4
    fi

    # Clean up kernel modules
    cleanup_kernel_modules

    # Clean up PID files
    rm -f /var/run/openvpn/openvpn-*.pid 2>/dev/null || true

    # Clean up logs
    rm -f /var/log/openvpn-*.log 2>/dev/null || true

    print_status "Complete OpenVPN purge completed successfully"
}

main() {
    echo "OpenVPN Server Removal Script"
    echo "============================="

    check_root
    parse_arguments "$@"

    if [ "$PURGE_ALL" = true ]; then
        purge_all_servers
    else
        remove_single_server "$SERVER_ID"
    fi

    print_status "Removal operation completed!"
}

main "$@"
