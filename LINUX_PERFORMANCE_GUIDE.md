# Barrier Linux 性能优化指南

本文档提供在 Linux 系统上优化 Barrier 性能的完整指南。

## 目录
1. [编译优化](#编译优化)
2. [系统配置优化](#系统配置优化)
3. [运行时优化](#运行时优化)
4. [网络优化](#网络优化)
5. [监控与调试](#监控与调试)

## 编译优化

### 快速性能构建

使用提供的优化构建脚本：

```bash
./build_performance_linux.sh
```

该脚本自动应用以下优化：
- `-O3`: 最高级别优化
- `-march=native`: 针对当前 CPU 架构优化
- `-mtune=native`: 针对当前 CPU 微调
- `-flto`: 链接时优化 (Link Time Optimization)
- 自动检测 CPU 核心数进行并行编译

### 手动编译选项

```bash
mkdir build && cd build
cmake -DCMAKE_BUILD_TYPE=Release \
      -DCMAKE_CXX_FLAGS="-O3 -march=native -flto" \
      -DCMAKE_C_FLAGS="-O3 -march=native -flto" \
      -DCMAKE_EXE_LINKER_FLAGS="-flto" \
      ..
make -j$(nproc)
```

### CMake 性能选项

编辑 `CMakeLists.txt` 添加以下选项：

```cmake
# 启用链接时优化 (LTO)
include(CheckIPOSupported)
check_ipo_supported(RESULT lto_supported OUTPUT lto_output)
if(lto_supported)
    set(CMAKE_INTERPROCEDURAL_OPTIMIZATION TRUE)
    message(STATUS "LTO enabled")
else()
    message(STATUS "LTO not supported: ${lto_output}")
endif()

# 启用地址对齐优化
set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -falign-functions -falign-jumps")
```

## 系统配置优化

### 网络缓冲区优化

Barrier 依赖 TCP/IP 网络通信，增大内核网络缓冲区可提升性能：

```bash
# 临时设置（重启后失效）
sudo sysctl -w net.core.rmem_max=16777216
sudo sysctl -w net.core.wmem_max=16777216
sudo sysctl -w net.ipv4.tcp_rmem="4096 87380 16777216"
sudo sysctl -w net.ipv4.tcp_wmem="4096 65536 16777216"

# 永久设置（添加到 /etc/sysctl.conf）
echo "net.core.rmem_max=16777216" | sudo tee -a /etc/sysctl.conf
echo "net.core.wmem_max=16777216" | sudo tee -a /etc/sysctl.conf
echo "net.ipv4.tcp_rmem=4096 87380 16777216" | sudo tee -a /etc/sysctl.conf
echo "net.ipv4.tcp_wmem=4096 65536 16777216" | sudo tee -a /etc/sysctl.conf
sudo sysctl -p
```

### TCP 栈优化

```bash
# 禁用 Nagle 算法（已在代码中实现，但系统级别也可优化）
sudo sysctl -w net.ipv4.tcp_no_metrics_save=1
sudo sysctl -w net.ipv4.tcp_moderate_rcvbuf=1

# 减少 TCP 延迟
sudo sysctl -w net.ipv4.tcp_low_latency=1
```

### 文件描述符限制

增加最大打开文件数限制：

```bash
# 临时设置
ulimit -n 65536

# 永久设置（添加到 /etc/security/limits.conf）
echo "* soft nofile 65536" | sudo tee -a /etc/security/limits.conf
echo "* hard nofile 65536" | sudo tee -a /etc/security/limits.conf
```

## 运行时优化

### 进程优先级

提高 Barrier 进程优先级以减少延迟：

```bash
# 使用 nice 提高 CPU 调度优先级
nice -n -10 ./bin/barrierd

# 使用 ionice 提高 I/O 优先级（需要 CFQ 调度器）
ionice -c2 -n0 ./bin/barrierd

# 组合使用
nice -n -10 ionice -c2 -n0 ./bin/barrierd
```

### systemd 服务优化

如果使用 systemd 管理 Barrier 服务，创建或编辑 `/etc/systemd/system/barrierd.service`：

```ini
[Unit]
Description=Barrier Server
After=network.target

[Service]
Type=forking
ExecStart=/usr/local/bin/barrierd
Nice=-10
IOSchedulingClass=idle
LimitNOFILE=65536

[Install]
WantedBy=multi-user.target
```

重新加载并重启服务：

```bash
sudo systemctl daemon-reload
sudo systemctl restart barrierd
```

### CPU 频率调节器

确保 CPU 运行在高性能模式：

```bash
# 查看当前调节器
cat /sys/devices/system/cpu/cpu*/cpufreq/scaling_governor

# 设置为性能模式（需要 root）
echo performance | sudo tee /sys/devices/system/cpu/cpu*/cpufreq/scaling_governor

# 或使用 cpupower 工具
sudo cpupower frequency-set -g performance
```

## 网络优化

### 网络接口优化

```bash
# 查看当前网络设置
ethtool -k eth0

# 启用大型发送卸载 (LSO)
sudo ethtool -K eth0 tso on gso on gro on

# 调整环形缓冲区大小
sudo ethtool -G eth0 rx 4096 tx 4096
```

### 防火墙优化

确保防火墙规则不会引入额外延迟：

```bash
# 如果使用 iptables，添加快速路径规则
sudo iptables -I INPUT -p tcp --dport 24800 -j ACCEPT
sudo iptables -I OUTPUT -p tcp --sport 24800 -j ACCEPT

# 如果使用 firewalld
sudo firewall-cmd --permanent --add-port=24800/tcp
sudo firewall-cmd --reload
```

### 无线网络优化

如果使用 Wi-Fi，优化无线设置：

```bash
# 禁用电源管理
sudo iwconfig wlan0 power off

# 或创建配置文件 /etc/NetworkManager/conf.d/wifi-powersave.conf
[connection]
wifi.powersave = 2
```

## 监控与调试

### 性能监控

使用以下工具监控 Barrier 性能：

```bash
# 监控 CPU 使用率
top -p $(pgrep barrierd)

# 监控网络流量
iftop -P -f "port 24800"

# 监控 I/O 等待
iotop -o -p $(pgrep barrierd)

# 监控延迟
ping -c 10 <server_ip>
```

### 日志分析

减少调试日志以提升生产环境性能：

```bash
# 编译时禁用调试日志
cmake -DCMAKE_BUILD_TYPE=Release ..

# 运行时减少日志级别
barrierd --log-level error
```

### 性能分析

使用 perf 进行性能分析：

```bash
# 安装 perf
sudo apt-get install linux-tools-common linux-tools-generic

# 采样分析
sudo perf record -g -p $(pgrep barrierd) sleep 30
sudo perf report

# 统计热点函数
sudo perf top -p $(pgrep barrierd)
```

### 网络延迟测试

```bash
# 测试本地网络延迟
time echo "test" | nc -q1 localhost 24800

# 使用 iperf3 测试带宽
iperf3 -c <server_ip> -p 24800 -t 30
```

## 常见问题排查

### 高 CPU 使用率

1. 检查是否启用了过多调试日志
2. 降低屏幕刷新率配置
3. 检查网络连接质量

### 输入延迟

1. 提高进程优先级（nice/ionice）
2. 优化网络缓冲区
3. 使用有线网络连接代替 Wi-Fi
4. 检查 CPU 频率调节器设置

### 连接断开

1. 增加 TCP keepalive 时间
2. 检查防火墙设置
3. 增加网络缓冲区大小

## 基准测试

创建性能基准以比较优化效果：

```bash
#!/bin/bash
# benchmark.sh

echo "=== Barrier Performance Benchmark ==="
echo "Date: $(date)"
echo ""

echo "System Information:"
uname -a
echo ""

echo "CPU Information:"
grep "model name" /proc/cpuinfo | head -1
echo "CPU Cores: $(nproc)"
echo ""

echo "Network Configuration:"
sysctl net.core.rmem_max net.core.wmem_max
echo ""

echo "Build Type:"
strings ./bin/barrierd | grep -i "build\|release\|debug" | head -5
echo ""

echo "Latency Test (100 iterations):"
for i in {1..100}; do
    start=$(date +%s%N)
    echo "ping" | nc -q1 localhost 24800 >/dev/null 2>&1
    end=$(date +%s%N)
    echo "$(( (end - start) / 1000000 ))"
done | awk '{sum+=$1} END {print "Average latency: " sum/NR " ms"}'
```

## 推荐配置总结

### 最低配置要求
- 双核 CPU
- 2GB RAM
- 百兆以太网或 802.11n Wi-Fi

### 推荐配置
- 四核 CPU 或更高
- 4GB RAM
- 千兆以太网
- SSD 存储

### 最佳实践
1. 始终使用 Release 模式编译
2. 启用 LTO 优化
3. 调整网络缓冲区
4. 提高进程优先级
5. 使用有线网络连接
6. 定期监控性能指标

## 参考资源

- [Linux 网络性能调优指南](https://www.kernel.org/doc/html/latest/networking/index.html)
- [CMake 优化选项](https://cmake.org/cmake/help/latest/manual/cmake-compile-features.7.html)
- [GCC 优化选项](https://gcc.gnu.org/onlinedocs/gcc/Optimize-Options.html)
- [Barrier 官方文档](https://github.com/debauchee/barrier)
