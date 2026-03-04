#!/bin/sh
# 在 Ubuntu 下编译生成 .deb 包
# 用法: ./build_deb.sh
# 需在项目根目录执行；首次建议: sudo apt install -y build-essential devscripts && ./build_deb.sh

set -e
cd "$(dirname "$0")"

# 检测是否为 Linux
if [ "$(uname)" != "Linux" ]; then
    echo "此脚本仅在 Linux (Ubuntu/Debian) 下用于构建 .deb 包。"
    echo "当前系统: $(uname)"
    exit 1
fi

# 若构建失败，请先安装构建依赖（需 sudo）：
if command -v apt-get >/dev/null 2>&1; then
    echo "提示: 若构建报错缺少依赖，请先执行："
    echo "  sudo apt-get update"
    echo "  sudo apt-get install -y build-essential devscripts debhelper cmake \\"
    echo "    qtbase5-dev qttools5-dev libcurl4-openssl-dev libavahi-compat-libdnssd-dev \\"
    echo "    libx11-dev libxtst-dev libxext-dev libxi-dev libxinerama-dev libxrandr-dev \\"
    echo "    libsm-dev libice-dev libssl-dev libglib2.0-dev libqt5x11extras5-dev"
    echo ""
fi

# 初始化子模块
git submodule update --init --recursive 2>/dev/null || true

# 使用 debian 规则构建二进制包（不签名，适合本地安装）
echo "开始构建 .deb 包..."
dpkg-buildpackage -b -uc -us

echo ""
echo "构建完成。.deb 包位于上级目录："
ls -la ../barrier_*.deb 2>/dev/null || ls -la ../*.deb 2>/dev/null || true
