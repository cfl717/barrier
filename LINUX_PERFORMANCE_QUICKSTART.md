# Barrier Linux Performance - Quick Start Guide

## 快速开始 (Quick Start)

### 1. 构建优化版本 (Build Optimized Version)

```bash
# 使用优化的构建脚本
./build_performance_linux.sh
```

这将自动应用以下编译优化:
- `-O3` - 最高级别优化
- `-march=native` - 针对当前 CPU 优化
- `-flto` - 链接时优化
- 多核并行编译

### 2. 系统优化 (System Optimization)

```bash
# 应用系统级优化 (需要 root 权限)
sudo ./optimize_linux_system.sh
```

这将配置:
- 网络缓冲区优化
- TCP 栈低延迟设置
- CPU 性能模式
- 文件描述符限制

### 3. 运行 Barrier (Run Barrier)

```bash
# 以提高的优先级运行
nice -n -10 ./bin/barrierd
```

## 预期改进 (Expected Improvements)

| 优化项 | 预期提升 |
|--------|----------|
| 输入延迟 | 降低 10-15% |
| 光标流畅度 | 显著提升 |
| 网络稳定性 | 更好 |
| CPU 使用率 | 空闲时降低 |

## 验证优化 (Verify Optimizations)

### 检查编译优化

```bash
# 查看二进制文件信息
file ./bin/barrierd
strings ./bin/barrierd | grep -i "build\|release"
```

### 检查系统设置

```bash
# 网络缓冲区
sysctl net.core.rmem_max net.core.wmem_max

# CPU 频率调节器
cat /sys/devices/system/cpu/cpu*/cpufreq/scaling_governor
```

### 性能测试

```bash
# 简单延迟测试
time echo "test" | nc -q1 localhost 24800
```

## 故障排除 (Troubleshooting)

### 构建失败

```bash
# 安装必要的依赖
sudo apt-get install build-essential cmake pkg-config \
    libx11-dev libxtst-dev libssl-dev libavahi-compat-libdnssd-dev
```

### 系统优化未生效

```bash
# 重新加载 sysctl 配置
sudo sysctl -p /etc/sysctl.d/99-barrier-performance.conf

# 检查 systemd 服务
sudo systemctl daemon-reload
sudo systemctl restart barrierd
```

## 详细文档 (Detailed Documentation)

更多信息请参考 [LINUX_PERFORMANCE_GUIDE.md](LINUX_PERFORMANCE_GUIDE.md)

## 还原默认设置 (Restore Defaults)

如需还原系统默认设置:

```bash
# 移除优化的 sysctl 配置
sudo rm /etc/sysctl.d/99-barrier-performance.conf
sudo sysctl -p

# 移除 systemd 覆盖配置
sudo rm -rf /etc/systemd/system/barrierd.service.d
sudo systemctl daemon-reload
```
