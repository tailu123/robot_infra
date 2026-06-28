#ifndef DR_NODECTL_SYSTEMD_SYSTEMD_GATEWAY_HPP_
#define DR_NODECTL_SYSTEMD_SYSTEMD_GATEWAY_HPP_

#include <atomic>
#include <chrono>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>

#include "dr_nodectl/common/types.hpp"
#include "dr_nodectl/systemd/unit_state.hpp"

namespace dr_nodectl {

class SystemdGateway {
public:
    using StateCallback = std::function<void(const std::string&, const UnitState&)>;

    bool Connect();
    void Disconnect();

    OperationResult StartUnit(const std::string& unit_name);
    OperationResult StopUnit(const std::string& unit_name);
    OperationResult RestartUnit(const std::string& unit_name);
    bool GetUnitState(const std::string& unit_name, UnitState& out);

    bool Subscribe(const std::string& unit_name, StateCallback cb);
    void Unsubscribe(const std::string& unit_name);

private:
    struct UnitSubscription {
        StateCallback callback;
        UnitState last_state;
        bool has_last_state = false;
    };

    OperationResult RunUnitMethod(const char* method_name, const std::string& unit_name);
    static OperationResult BuildOperationError(const std::string& unit_name,
                                               const char* action,
                                               const std::string& details,
                                               int exit_code);
    bool FetchUnitState(const std::string& unit_name, UnitState& out);
    void PollLoop();

    std::mutex mutex_;
    std::unordered_map<std::string, UnitSubscription> subscriptions_;
    std::thread poll_thread_;
    std::atomic<bool> running_{false};
    std::chrono::milliseconds poll_interval_{1000};
};

}  // namespace dr_nodectl

#endif  // DR_NODECTL_SYSTEMD_SYSTEMD_GATEWAY_HPP_
