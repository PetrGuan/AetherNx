#pragma once

#include "common/types.h"
#include <chrono>

namespace aethernx {

class VirtualClock {
public:
    explicit VirtualClock(u32 cntfrq = 19'200'000) : cntfrq_(cntfrq) {
        reset();
    }

    void reset() {
        start_ = std::chrono::high_resolution_clock::now();
        paused_ = false;
        pause_ticks_ = 0;
    }

    u64 getTicks() const {
        if (paused_) {
            return pause_ticks_;
        }
        auto now = std::chrono::high_resolution_clock::now();
        auto elapsed = std::chrono::duration_cast<std::chrono::nanoseconds>(now - start_);
        return static_cast<u64>(elapsed.count() * (static_cast<double>(cntfrq_) / 1'000'000'000.0));
    }

    void pause() {
        if (!paused_) {
            pause_ticks_ = getTicks();
            paused_ = true;
        }
    }

    void resume() {
        if (paused_) {
            start_ = std::chrono::high_resolution_clock::now() -
                std::chrono::nanoseconds(static_cast<u64>(pause_ticks_ * (1'000'000'000.0 / cntfrq_)));
            paused_ = false;
        }
    }

    bool isPaused() const { return paused_; }
    u32 getFrequency() const { return cntfrq_; }

private:
    u32 cntfrq_;
    std::chrono::high_resolution_clock::time_point start_;
    bool paused_ = false;
    u64 pause_ticks_ = 0;
};

} // namespace aethernx
