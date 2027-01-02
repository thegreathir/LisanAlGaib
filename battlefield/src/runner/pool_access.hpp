#pragma once

#include <atomic>
#include <stdexcept>

namespace lisan_al_gaib::runner::detail {

// A sink can call back on the controlling thread. An atomic flag rejects
// that call and concurrent callers alike. Standalone sessions pass nullptr.
class PoolAccess {
public:
    explicit PoolAccess(std::atomic_flag* busy) : busy_(busy) {
        if (busy_ && busy_->test_and_set(std::memory_order_acquire)) {
            throw std::logic_error("MatchPool is busy");
        }
    }

    ~PoolAccess() {
        if (busy_) busy_->clear(std::memory_order_release);
    }

    PoolAccess(const PoolAccess&) = delete;
    PoolAccess& operator=(const PoolAccess&) = delete;

private:
    std::atomic_flag* busy_;
};

} // namespace lisan_al_gaib::runner::detail
