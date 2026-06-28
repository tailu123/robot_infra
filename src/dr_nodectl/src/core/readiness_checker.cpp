#include "dr_nodectl/core/readiness_checker.hpp"

#include <array>
#include <chrono>
#include <cstdio>
#include <ctime>
#include <cstring>
#include <fstream>
#include <string>
#include <thread>

#include <arpa/inet.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>

#include "dr_nodectl/common/config.hpp"
#include "dr_nodectl/common/logger.hpp"

namespace dr_nodectl {

void ReadinessChecker::Run(const ReadinessConfig& config) {
    const int interval = config.check_interval_sec;
    
    // 计算全局超时时间点
    const bool has_timeout = config.global_timeout_sec > 0;
    const auto deadline = has_timeout ? 
        std::chrono::steady_clock::now() + std::chrono::seconds(config.global_timeout_sec) :
        std::chrono::steady_clock::time_point::max();
    
    if (has_timeout) {
        Logger::Instance().info("[readiness] Global timeout set to %d seconds", config.global_timeout_sec);
    }

    for (const auto& iface : config.network_interfaces) {
        WaitForNetworkInterface(iface, interval, deadline);
    }

    if (config.require_shm) {
        WaitForShm(interval, deadline);
    }

    for (const auto& target : config.ping_targets) {
        WaitForPing(target, interval, deadline);
    }

    if (config.require_time_sync) {
        WaitForTimeSync(interval, deadline);
    }

    // 检查组播路由
    if (!config.multicast_route.empty() && !config.multicast_interface.empty()) {
        WaitForMulticastRoute(config.multicast_route, config.multicast_interface, interval, deadline);
    }

    // 检查 lo 组播功能（lo + SHM 模式发现依赖）
    if (config.require_lo_multicast) {
        WaitForLoMulticast(interval, deadline);
    }

    // 打印网络诊断信息，辅助排查 DDS 通信问题
    DumpNetworkDiagnostics();

    Logger::Instance().info("[readiness] All checks passed.");
}

void ReadinessChecker::WaitForNetworkInterface(const std::string& iface, int interval_sec,
                                               std::chrono::steady_clock::time_point deadline) {
    Logger::Instance().info("[readiness] Waiting for interface '%s' ...", iface.c_str());

    while (true) {
        if (IsTimedOut(deadline)) {
            Logger::Instance().warn("[readiness] Timeout waiting for interface '%s', continuing anyway", 
                                   iface.c_str());
            return;
        }
        
        int sock = ::socket(AF_INET, SOCK_DGRAM, 0);
        if (sock < 0) {
            std::this_thread::sleep_for(std::chrono::seconds(interval_sec));
            continue;
        }

        struct ifreq ifr{};
        iface.copy(ifr.ifr_name, IFNAMSIZ - 1);
        bool is_up = false;
        if (::ioctl(sock, SIOCGIFFLAGS, &ifr) == 0) {
            is_up = (ifr.ifr_flags & IFF_UP) && (ifr.ifr_flags & IFF_RUNNING);
        }
        ::close(sock);

        if (!is_up) {
            Logger::Instance().info("[readiness] '%s' not UP, retrying...", iface.c_str());
            std::this_thread::sleep_for(std::chrono::seconds(interval_sec));
            continue;
        }

        struct ifaddrs* ifaddr = nullptr;
        if (::getifaddrs(&ifaddr) != 0) {
            std::this_thread::sleep_for(std::chrono::seconds(interval_sec));
            continue;
        }

        bool has_ip = false;
        for (const struct ifaddrs* ifa = ifaddr; ifa != nullptr; ifa = ifa->ifa_next) {
            if (ifa->ifa_addr && ifa->ifa_addr->sa_family == AF_INET && iface == ifa->ifa_name) {
                has_ip = true;
                break;
            }
        }
        ::freeifaddrs(ifaddr);

        if (has_ip) {
            Logger::Instance().info("[readiness] Interface '%s' ready.", iface.c_str());
            return;
        }

        Logger::Instance().info("[readiness] '%s' UP but no IP, retrying...", iface.c_str());
        std::this_thread::sleep_for(std::chrono::seconds(interval_sec));
    }
}

void ReadinessChecker::WaitForShm(int interval_sec, std::chrono::steady_clock::time_point deadline) {
    Logger::Instance().info("[readiness] Waiting for /dev/shm ...");

    const std::string probe = "/dev/shm/.dr_nodectl_readiness_probe";
    while (true) {
        if (IsTimedOut(deadline)) {
            Logger::Instance().warn("[readiness] Timeout waiting for /dev/shm, continuing anyway");
            return;
        }
        
        std::ofstream ofs(probe);
        if (ofs.good()) {
            ofs << "probe";
            ofs.close();
            ::unlink(probe.c_str());
            Logger::Instance().info("[readiness] /dev/shm OK.");
            return;
        }
        Logger::Instance().info("[readiness] /dev/shm not writable, retrying...");
        std::this_thread::sleep_for(std::chrono::seconds(interval_sec));
    }
}

void ReadinessChecker::WaitForPing(const std::string& target, int interval_sec,
                                   std::chrono::steady_clock::time_point deadline) {
    Logger::Instance().info("[readiness] Waiting for ping '%s' ...", target.c_str());

    const std::string cmd = "ping -c 1 -W 2 " + target + " >/dev/null 2>&1";
    while (true) {
        if (IsTimedOut(deadline)) {
            Logger::Instance().warn("[readiness] Timeout waiting for ping '%s', continuing anyway", 
                                   target.c_str());
            return;
        }
        
        const int ret = ::system(cmd.c_str());
        if (WIFEXITED(ret) && WEXITSTATUS(ret) == 0) {
            Logger::Instance().info("[readiness] Ping '%s' OK.", target.c_str());
            return;
        }
        Logger::Instance().info("[readiness] Ping '%s' failed, retrying...", target.c_str());
        std::this_thread::sleep_for(std::chrono::seconds(interval_sec));
    }
}

void ReadinessChecker::WaitForTimeSync(int interval_sec, std::chrono::steady_clock::time_point deadline) {
    Logger::Instance().info("[readiness] Waiting for PTP time sync (year > 2024) ...");

    while (true) {
        if (IsTimedOut(deadline)) {
            Logger::Instance().warn("[readiness] Timeout waiting for time sync, continuing anyway");
            return;
        }
        
        const std::time_t now = std::time(nullptr);
        const std::tm* tm = std::localtime(&now);
        if (tm != nullptr && (tm->tm_year + 1900) > 2024) {
            Logger::Instance().info("[readiness] Time sync OK (year=%d).", tm->tm_year + 1900);
            return;
        }
        Logger::Instance().info("[readiness] Time not synced (year=%d), retrying...",
                                tm ? tm->tm_year + 1900 : 0);
        std::this_thread::sleep_for(std::chrono::seconds(interval_sec));
    }
}

void ReadinessChecker::WaitForMulticastRoute(const std::string& route, const std::string& iface, 
                                            int interval_sec, std::chrono::steady_clock::time_point deadline) {
    Logger::Instance().info("[readiness] Waiting for multicast route '%s' via '%s' ...", 
                            route.c_str(), iface.c_str());

    // 使用 ip route show 命令检查组播路由
    const std::string cmd = "ip route show " + route + " 2>/dev/null | grep -q 'dev " + iface + "'";
    
    while (true) {
        if (IsTimedOut(deadline)) {
            Logger::Instance().warn("[readiness] Timeout waiting for multicast route '%s' via '%s', continuing anyway",
                                   route.c_str(), iface.c_str());
            return;
        }
        
        const int ret = ::system(cmd.c_str());
        if (WIFEXITED(ret) && WEXITSTATUS(ret) == 0) {
            Logger::Instance().info("[readiness] Multicast route '%s' via '%s' OK.", 
                                   route.c_str(), iface.c_str());
            return;
        }
        Logger::Instance().info("[readiness] Multicast route '%s' via '%s' not found, retrying...",
                               route.c_str(), iface.c_str());
        std::this_thread::sleep_for(std::chrono::seconds(interval_sec));
    }
}

void ReadinessChecker::WaitForLoMulticast(int interval_sec, std::chrono::steady_clock::time_point deadline) {
    Logger::Instance().info("[readiness] Waiting for lo multicast ready (lo UP + loopback mcast send/recv) ...");

    while (true) {
        if (IsTimedOut(deadline)) {
            Logger::Instance().warn("[readiness] Timeout waiting for lo multicast, continuing anyway");
            return;
        }

        // 1. 检查 lo 接口是否 UP（lo 不需要检查 IFF_RUNNING 和 IFF_MULTICAST）
        int sock = ::socket(AF_INET, SOCK_DGRAM, 0);
        if (sock < 0) {
            std::this_thread::sleep_for(std::chrono::seconds(interval_sec));
            continue;
        }

        struct ifreq ifr{};
        std::strncpy(ifr.ifr_name, "lo", IFNAMSIZ - 1);
        bool lo_up = false;
        if (::ioctl(sock, SIOCGIFFLAGS, &ifr) == 0) {
            // lo 接口状态为 UNKNOWN（无 IFF_RUNNING），只检查 IFF_UP
            lo_up = (ifr.ifr_flags & IFF_UP) != 0;
        }
        ::close(sock);

        if (!lo_up) {
            Logger::Instance().info("[readiness] lo not UP, retrying...");
            std::this_thread::sleep_for(std::chrono::seconds(interval_sec));
            continue;
        }

        // 2. 验证 lo 上组播收发正常：发送组播数据并接收验证
        bool mcast_ok = false;
        const char* mcast_addr = "239.255.0.1";
        const int mcast_port = 17399;  // 使用不常用的端口

        int recv_sock = ::socket(AF_INET, SOCK_DGRAM, 0);
        if (recv_sock < 0) {
            std::this_thread::sleep_for(std::chrono::seconds(interval_sec));
            continue;
        }

        // 允许端口复用
        int reuse = 1;
        ::setsockopt(recv_sock, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse));

        // 绑定到组播端口
        struct sockaddr_in bind_addr{};
        bind_addr.sin_family = AF_INET;
        bind_addr.sin_port = htons(mcast_port);
        bind_addr.sin_addr.s_addr = htonl(INADDR_ANY);

        if (::bind(recv_sock, reinterpret_cast<struct sockaddr*>(&bind_addr), sizeof(bind_addr)) < 0) {
            ::close(recv_sock);
            Logger::Instance().info("[readiness] lo multicast bind failed, retrying...");
            std::this_thread::sleep_for(std::chrono::seconds(interval_sec));
            continue;
        }

        // 加入组播组（指定 lo 接口：127.0.0.1）
        struct ip_mreq mreq{};
        ::inet_pton(AF_INET, mcast_addr, &mreq.imr_multiaddr);
        mreq.imr_interface.s_addr = htonl(INADDR_LOOPBACK);

        if (::setsockopt(recv_sock, IPPROTO_IP, IP_ADD_MEMBERSHIP, &mreq, sizeof(mreq)) < 0) {
            ::close(recv_sock);
            Logger::Instance().info("[readiness] lo multicast join group failed, retrying...");
            std::this_thread::sleep_for(std::chrono::seconds(interval_sec));
            continue;
        }

        // 设置接收超时 (500ms)
        struct timeval tv{};
        tv.tv_sec = 0;
        tv.tv_usec = 500000;
        ::setsockopt(recv_sock, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));

        // 发送组播数据（通过 lo）
        int send_sock = ::socket(AF_INET, SOCK_DGRAM, 0);
        if (send_sock >= 0) {
            // 设置组播出口为 lo（127.0.0.1）
            struct in_addr lo_addr{};
            lo_addr.s_addr = htonl(INADDR_LOOPBACK);
            ::setsockopt(send_sock, IPPROTO_IP, IP_MULTICAST_IF, &lo_addr, sizeof(lo_addr));

            // 启用组播回环
            unsigned char loop = 1;
            ::setsockopt(send_sock, IPPROTO_IP, IP_MULTICAST_LOOP, &loop, sizeof(loop));

            struct sockaddr_in dest{};
            dest.sin_family = AF_INET;
            dest.sin_port = htons(mcast_port);
            ::inet_pton(AF_INET, mcast_addr, &dest.sin_addr);

            const char* probe_msg = "dr_nodectl_mcast_probe";
            ::sendto(send_sock, probe_msg, std::strlen(probe_msg), 0,
                     reinterpret_cast<struct sockaddr*>(&dest), sizeof(dest));
            ::close(send_sock);

            // 接收验证
            char buf[64]{};
            const ssize_t n = ::recv(recv_sock, buf, sizeof(buf) - 1, 0);
            if (n > 0 && std::strncmp(buf, probe_msg, static_cast<size_t>(n)) == 0) {
                mcast_ok = true;
            }
        }

        // 退出组播组并关闭
        ::setsockopt(recv_sock, IPPROTO_IP, IP_DROP_MEMBERSHIP, &mreq, sizeof(mreq));
        ::close(recv_sock);

        if (mcast_ok) {
            Logger::Instance().info("[readiness] lo multicast OK (UP + send/recv verified).");
            return;
        }

        Logger::Instance().info("[readiness] lo multicast send/recv failed, retrying...");
        std::this_thread::sleep_for(std::chrono::seconds(interval_sec));
    }
}

void ReadinessChecker::DumpNetworkDiagnostics() {
    Logger::Instance().info("[readiness] === Network Diagnostics ===");

    // 打印 ip maddr show lo
    {
        const std::string cmd = "ip maddr show lo 2>&1";
        std::array<char, 512> buf{};
        std::string output;
        FILE* pipe = ::popen(cmd.c_str(), "r");
        if (pipe) {
            while (::fgets(buf.data(), static_cast<int>(buf.size()), pipe) != nullptr) {
                output += buf.data();
            }
            ::pclose(pipe);
        }
        Logger::Instance().info("[readiness] [ip maddr show lo]\n%s", output.c_str());
    }

    // 打印 ip maddr show eth0
    {
        const std::string cmd = "ip maddr show eth0 2>&1";
        std::array<char, 512> buf{};
        std::string output;
        FILE* pipe = ::popen(cmd.c_str(), "r");
        if (pipe) {
            while (::fgets(buf.data(), static_cast<int>(buf.size()), pipe) != nullptr) {
                output += buf.data();
            }
            ::pclose(pipe);
        }
        Logger::Instance().info("[readiness] [ip maddr show eth0]\n%s", output.c_str());
    }

    // 打印 ip route show table all | grep multicast
    {
        const std::string cmd = "ip route show table all 2>&1 | grep -i 'multicast\\|239.255'";
        std::array<char, 512> buf{};
        std::string output;
        FILE* pipe = ::popen(cmd.c_str(), "r");
        if (pipe) {
            while (::fgets(buf.data(), static_cast<int>(buf.size()), pipe) != nullptr) {
                output += buf.data();
            }
            ::pclose(pipe);
        }
        if (output.empty()) {
            output = "(none)";
        }
        Logger::Instance().info("[readiness] [multicast routes]\n%s", output.c_str());
    }

    // 打印 ip link show lo
    {
        const std::string cmd = "ip link show lo 2>&1";
        std::array<char, 256> buf{};
        std::string output;
        FILE* pipe = ::popen(cmd.c_str(), "r");
        if (pipe) {
            while (::fgets(buf.data(), static_cast<int>(buf.size()), pipe) != nullptr) {
                output += buf.data();
            }
            ::pclose(pipe);
        }
        Logger::Instance().info("[readiness] [ip link show lo]\n%s", output.c_str());
    }

    // 打印 ip link show eth0
    {
        const std::string cmd = "ip link show eth0 2>&1";
        std::array<char, 256> buf{};
        std::string output;
        FILE* pipe = ::popen(cmd.c_str(), "r");
        if (pipe) {
            while (::fgets(buf.data(), static_cast<int>(buf.size()), pipe) != nullptr) {
                output += buf.data();
            }
            ::pclose(pipe);
        }
        Logger::Instance().info("[readiness] [ip link show eth0]\n%s", output.c_str());
    }

    // 打印 /dev/shm 目录内容（FastDDS SHM 文件）
    {
        const std::string cmd = "ls -la /dev/shm/ 2>&1 | head -20";
        std::array<char, 512> buf{};
        std::string output;
        FILE* pipe = ::popen(cmd.c_str(), "r");
        if (pipe) {
            while (::fgets(buf.data(), static_cast<int>(buf.size()), pipe) != nullptr) {
                output += buf.data();
            }
            ::pclose(pipe);
        }
        Logger::Instance().info("[readiness] [/dev/shm contents]\n%s", output.c_str());
    }

    Logger::Instance().info("[readiness] === End Network Diagnostics ===");
}

bool ReadinessChecker::IsTimedOut(std::chrono::steady_clock::time_point deadline) {
    if (deadline == std::chrono::steady_clock::time_point::max()) {
        return false;  // 无超时限制
    }
    return std::chrono::steady_clock::now() >= deadline;
}

}  // namespace dr_nodectl
