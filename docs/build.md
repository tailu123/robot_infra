
# 1. 安装缺失的依赖
apt-get update && apt-get install -y libsystemd-dev

# 2. 清理之前的构建缓存
cd /mnt/e/Code/robot-infra
rm -rf build

# 3. 重新编译打包
mkdir -p build && cd build
cmake ..
make -j8
make package


# 方案一：升级系统包（推荐）、
## 各 Ubuntu 版本的操作

| 版本      | 操作                                |
| --------- | ----------------------------------- |
| **20.04** | `sudo apt install libsystemd-dev`   |
| **22.04** | `sudo apt install libsdbus-c++-dev` |
| **24.04** | `sudo apt install libsdbus-c++-dev` |

在 Ubuntu 20.04 上安装 `libsystemd-dev` 后重新 cmake 即可。


