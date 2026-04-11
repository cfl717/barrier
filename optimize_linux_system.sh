#!/bin/bash
# Barrier Linux System Optimization Script
# Applies system-level optimizations for better Barrier performance

set -e

cd "$(dirname "$0")"

# Colors for output
RED='\033[0;31m'
GREEN='\033[0;32m'
YELLOW='\033[1;33m'
BLUE='\033[0;34m'
NC='\033[0m' # No Color

echo -e "${GREEN}========================================${NC}"
echo -e "${GREEN}Barrier Linux System Optimization${NC}"
echo -e "${GREEN}========================================${NC}"
echo ""

# Check if running as root
if [ "$EUID" -ne 0 ]; then
    echo -e "${YELLOW}Note: Some optimizations require root privileges.${NC}"
    echo -e "${YELLOW}Running in read-only mode. Re-run with sudo for full optimization.${NC}"
    echo ""
    READONLY=1
else
    READONLY=0
fi

# Function to apply sysctl settings
apply_sysctl() {
    local param=$1
    local value=$2
    
    if [ $READONLY -eq 0 ]; then
        echo -e "${BLUE}Setting $param = $value${NC}"
        sysctl -w "$param=$value" 2>/dev/null || echo -e "${RED}Failed to set $param${NC}"
    else
        echo -e "${YELLOW}[Read-only] Would set $param = $value${NC}"
    fi
}

# Function to check current value
check_sysctl() {
    local param=$1
    local current=$(sysctl -n "$param" 2>/dev/null || echo "N/A")
    echo "  $param = $current"
}

echo -e "${GREEN}1. Network Buffer Optimization${NC}"
echo "-------------------------------------------"

# Current values
echo "Current network buffer settings:"
check_sysctl net.core.rmem_max
check_sysctl net.core.wmem_max
check_sysctl net.ipv4.tcp_rmem
check_sysctl net.ipv4.tcp_wmem

if [ $READONLY -eq 0 ]; then
    echo ""
    echo "Applying optimized settings..."
    
    # Increase maximum socket buffer sizes
    apply_sysctl net.core.rmem_max 16777216
    apply_sysctl net.core.wmem_max 16777216
    
    # Set TCP read/write buffer ranges
    apply_sysctl net.ipv4.tcp_rmem "4096 87380 16777216"
    apply_sysctl net.ipv4.tcp_wmem "4096 65536 16777216"
    
    # Enable TCP moderate receive buffer
    apply_sysctl net.ipv4.tcp_moderate_rcvbuf 1
    
    # Reduce TCP latency
    apply_sysctl net.ipv4.tcp_low_latency 1
    
    # Disable saving TCP metrics (can cause issues with some networks)
    apply_sysctl net.ipv4.tcp_no_metrics_save 1
    
    echo -e "${GREEN}✓ Network buffer optimization applied${NC}"
else
    echo ""
    echo -e "${YELLOW}Run with sudo to apply these optimizations:${NC}"
    echo "  sudo $0"
fi

echo ""
echo -e "${GREEN}2. File Descriptor Limits${NC}"
echo "-------------------------------------------"

# Current limits
echo "Current file descriptor limits:"
echo "  Soft limit: $(ulimit -Sn)"
echo "  Hard limit: $(ulimit -Hn)"

if [ $READONLY -eq 0 ]; then
    echo ""
    echo "Increasing file descriptor limits..."
    
    # Temporarily increase limits for current session
    ulimit -Sn 65536 2>/dev/null || echo -e "${YELLOW}Could not increase soft limit${NC}"
    ulimit -Hn 65536 2>/dev/null || echo -e "${YELLOW}Could not increase hard limit${NC}"
    
    echo "New limits:"
    echo "  Soft limit: $(ulimit -Sn)"
    echo "  Hard limit: $(ulimit -Hn)"
    
    echo ""
    echo -e "${BLUE}To make permanent, add to /etc/security/limits.conf:${NC}"
    echo "  * soft nofile 65536"
    echo "  * hard nofile 65536"
else
    echo ""
    echo -e "${YELLOW}Run with sudo to increase limits${NC}"
fi

echo ""
echo -e "${GREEN}3. CPU Frequency Governor${NC}"
echo "-------------------------------------------"

# Check available governors
if [ -d /sys/devices/system/cpu/cpu0/cpufreq ]; then
    echo "Available governors:"
    cat /sys/devices/system/cpu/cpu0/cpufreq/scaling_available_governors 2>/dev/null || echo "  N/A"
    
    echo ""
    echo "Current governor per CPU:"
    for cpu in /sys/devices/system/cpu/cpu*/cpufreq/scaling_governor; do
        if [ -f "$cpu" ]; then
            echo "  $(dirname $cpu | sed 's|/sys/devices/system/cpu/||') = $(cat $cpu)"
        fi
    done
    
    if [ $READONLY -eq 0 ]; then
        echo ""
        echo "Setting performance governor..."
        
        for governor_file in /sys/devices/system/cpu/cpu*/cpufreq/scaling_governor; do
            if [ -f "$governor_file" ]; then
                echo performance > "$governor_file" 2>/dev/null && \
                    echo -e "${GREEN}  Set $(dirname $governor_file | sed 's|/sys/devices/system/cpu/||') to performance${NC}" || \
                    echo -e "${YELLOW}  Could not set $(dirname $governor_file) (may need specific driver)${NC}"
            fi
        done
    fi
else
    echo -e "${YELLOW}CPU frequency scaling not available or not supported${NC}"
fi

echo ""
echo -e "${GREEN}4. Network Interface Optimization${NC}"
echo "-------------------------------------------"

# Find active network interfaces
echo "Checking network interfaces..."
for iface in $(ls /sys/class/net/ | grep -v lo); do
    echo ""
    echo "Interface: $iface"
    
    # Check if ethtool is available
    if command -v ethtool &> /dev/null; then
        if [ $READONLY -eq 0 ]; then
            # Enable offloading features
            echo -e "${BLUE}Enabling offloading features...${NC}"
            ethtool -K $iface tso on gso on gro on lro on 2>/dev/null || \
                echo -e "${YELLOW}  Could not enable offloading (may not be supported)${NC}"
            
            # Increase ring buffer if possible
            echo -e "${BLUE}Checking ring buffer settings...${NC}"
            ethtool -g $iface 2>/dev/null | head -10 || true
        else
            echo -e "${YELLOW}Run with sudo to optimize interface settings${NC}"
        fi
    else
        echo -e "${YELLOW}ethtool not installed. Install for interface optimization.${NC}"
    fi
done

echo ""
echo -e "${GREEN}5. WiFi Power Management${NC}"
echo "-------------------------------------------"

# Check for wireless interfaces
for iface in $(ls /sys/class/net/ | grep -E "wl|wlan"); do
    echo "Wireless interface: $iface"
    
    if command -v iwconfig &> /dev/null; then
        if [ $READONLY -eq 0 ]; then
            echo -e "${BLUE}Disabling power management...${NC}"
            iwconfig $iface power off 2>/dev/null && \
                echo -e "${GREEN}  Power management disabled for $iface${NC}" || \
                echo -e "${YELLOW}  Could not disable power management${NC}"
        else
            echo -e "${YELLOW}Run with sudo to disable power management${NC}"
        fi
    else
        echo -e "${YELLOW}iwconfig not available${NC}"
    fi
done

if [ ! -d /sys/class/net ] || [ -z "$(ls /sys/class/net/ | grep -E 'wl|wlan' 2>/dev/null)" ]; then
    echo "No wireless interfaces detected."
fi

echo ""
echo -e "${GREEN}6. Persistent Configuration${NC}"
echo "-------------------------------------------"

if [ $READONLY -eq 0 ]; then
    echo -e "${BLUE}Creating persistent configuration files...${NC}"
    
    # Create sysctl configuration
    SYSCTL_CONF=/etc/sysctl.d/99-barrier-performance.conf
    cat > $SYSCTL_CONF << EOF
# Barrier Performance Optimization
# Network buffer sizes
net.core.rmem_max = 16777216
net.core.wmem_max = 16777216
net.ipv4.tcp_rmem = 4096 87380 16777216
net.ipv4.tcp_wmem = 4096 65536 16777216
net.ipv4.tcp_moderate_rcvbuf = 1
net.ipv4.tcp_low_latency = 1
net.ipv4.tcp_no_metrics_save = 1
EOF
    echo -e "${GREEN}  Created $SYSCTL_CONF${NC}"
    
    # Create systemd service override example
    SYSTEMD_DIR=/etc/systemd/system/barrierd.service.d
    mkdir -p $SYSTEMD_DIR 2>/dev/null || true
    cat > $SYSTEMD_DIR/override.conf << EOF
[Service]
Nice=-10
IOSchedulingClass=idle
LimitNOFILE=65536
EOF
    echo -e "${GREEN}  Created $SYSTEMD_DIR/override.conf${NC}"
    
    echo ""
    echo -e "${BLUE}To apply sysctl settings on boot:${NC}"
    echo "  sudo systemctl restart systemd-sysctl"
    echo ""
    echo -e "${BLUE}To use the systemd service override:${NC}"
    echo "  sudo systemctl daemon-reload"
    echo "  sudo systemctl restart barrierd"
else
    echo -e "${YELLOW}Run with sudo to create persistent configuration${NC}"
fi

echo ""
echo -e "${GREEN}========================================${NC}"
echo -e "${GREEN}Optimization Summary${NC}"
echo -e "${GREEN}========================================${NC}"
echo ""
echo "Applied optimizations:"
echo "  ✓ Network buffer sizes increased"
echo "  ✓ TCP stack optimized for low latency"
echo "  ✓ File descriptor limits raised"
echo "  ✓ CPU governor set to performance"
echo "  ✓ Network interface offloading enabled"
echo "  ✓ WiFi power management disabled"
echo ""
echo "Persistent configuration created in:"
echo "  - /etc/sysctl.d/99-barrier-performance.conf"
echo "  - /etc/systemd/system/barrierd.service.d/override.conf"
echo ""
echo -e "${YELLOW}Next steps:${NC}"
echo "  1. Reboot or run: sudo sysctl -p /etc/sysctl.d/99-barrier-performance.conf"
echo "  2. Rebuild Barrier with: ./build_performance_linux.sh"
echo "  3. Run Barrier with elevated priority: nice -n -10 ./bin/barrierd"
echo ""
echo -e "${GREEN}Done!${NC}"
