#ifndef DR_NODECTL_CORE_READINESS_CHECKER_HPP_
#define DR_NODECTL_CORE_READINESS_CHECKER_HPP_

#include <chrono>
#include <string>

namespace dr_nodectl {

struct ReadinessConfig;

class ReadinessChecker {
public:
    static void Run(const ReadinessConfig& config);

private:
    static void WaitForNetworkInterface(const std::string& iface, int interval_sec, 
                                        std::chrono::steady_clock::time_point deadline);
    static void WaitForShm(int interval_sec, std::chrono::steady_clock::time_point deadline);
    static void WaitForPing(const std::string& target, int interval_sec,
                           std::chrono::steady_clock::time_point deadline);
    static void WaitForTimeSync(int interval_sec, std::chrono::steady_clock::time_point deadline);
    static void WaitForMulticastRoute(const std::string& route, const std::string& iface, 
                                     int interval_sec, std::chrono::steady_clock::time_point deadline);
    static void WaitForLoMulticast(int interval_sec, std::chrono::steady_clock::time_point deadline);
    static void DumpNetworkDiagnostics();
    
    static bool IsTimedOut(std::chrono::steady_clock::time_point deadline);
};

}  // namespace dr_nodectl

#endif  // DR_NODECTL_CORE_READINESS_CHECKER_HPP_
