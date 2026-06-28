#ifndef DR_NODECTL_CORE_COMMAND_QUEUE_HPP_
#define DR_NODECTL_CORE_COMMAND_QUEUE_HPP_

#include <condition_variable>
#include <mutex>
#include <queue>

#include "dr_nodectl/common/types.hpp"

namespace dr_nodectl {

class CommandQueue {
public:
    void Push(Command cmd);
    bool TryPop(Command& cmd);

private:
    std::mutex mutex_;
    std::queue<Command> queue_;
    std::condition_variable cv_;
};

}  // namespace dr_nodectl

#endif  // DR_NODECTL_CORE_COMMAND_QUEUE_HPP_
