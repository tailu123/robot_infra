#include "dr_nodectl/core/command_queue.hpp"

namespace dr_nodectl {

void CommandQueue::Push(Command cmd) {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        queue_.push(cmd);
    }
    cv_.notify_one();
}

bool CommandQueue::TryPop(Command& cmd) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (queue_.empty()) {
        return false;
    }
    cmd = queue_.front();
    queue_.pop();
    return true;
}

}  // namespace dr_nodectl
