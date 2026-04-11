#!/bin/bash
# Barrier Linux Performance Build Script
# Optimized build configuration for Linux production environments

set -e

cd "$(dirname "$0")"

# Colors for output
RED='\033[0;31m'
GREEN='\033[0;32m'
YELLOW='\033[1;33m'
NC='\033[0m' # No Color

echo -e "${GREEN}========================================${NC}"
echo -e "${GREEN}Barrier Linux Performance Build${NC}"
echo -e "${GREEN}========================================${NC}"

# Detect CPU cores for parallel compilation
if [ -f /proc/cpuinfo ]; then
    CPU_CORES=$(grep -c ^processor /proc/cpuinfo)
else
    CPU_CORES=$(nproc 2>/dev/null || echo 4)
fi

echo -e "${YELLOW}Detected CPU cores: $CPU_CORES${NC}"

# Default to Release build for performance
B_BUILD_TYPE=${B_BUILD_TYPE:-Release}
B_CMAKE_FLAGS=""

# Check for cmake
if command -v cmake3 &> /dev/null; then
    B_CMAKE=cmake3
elif command -v cmake &> /dev/null; then
    B_CMAKE=cmake
else
    echo -e "${RED}Error: cmake not found${NC}"
    exit 1
fi

echo "Using CMake: $B_CMAKE"

# Initialize Git submodules
echo -e "${YELLOW}Initializing Git submodules...${NC}"
git submodule update --init --recursive

# Clean and create build directory
rm -rf build
mkdir -p build
cd build

echo -e "${GREEN}Starting Barrier $B_BUILD_TYPE build with optimizations...${NC}"

# Configure with performance optimizations
$B_CMAKE \
    -DCMAKE_BUILD_TYPE=$B_BUILD_TYPE \
    -DCMAKE_CXX_FLAGS="-O3 -march=native -mtune=native -flto -fuse-linker-plugin" \
    -DCMAKE_C_FLAGS="-O3 -march=native -mtune=native -flto -fuse-linker-plugin" \
    -DCMAKE_EXE_LINKER_FLAGS="-flto -fuse-linker-plugin" \
    -DBARRIER_BUILD_TESTS=ON \
    ..

echo -e "${YELLOW}Building with $CPU_CORES parallel jobs...${NC}"
make -j$CPU_CORES

echo -e "${GREEN}========================================${NC}"
echo -e "${GREEN}Build completed successfully!${NC}"
echo -e "${GREEN}========================================${NC}"
echo ""
echo "Binaries location: $(pwd)/bin/"
echo ""
echo -e "${YELLOW}Performance tips:${NC}"
echo "  - Run 'sudo sysctl -w net.core.rmem_max=16777216' for better network buffering"
echo "  - Run 'sudo sysctl -w net.core.wmem_max=16777216' for better network buffering"
echo "  - Use 'nice -n -10 ./bin/barrierd' for better real-time performance"
echo ""
