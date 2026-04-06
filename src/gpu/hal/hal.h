#pragma once
#include "common/types.h"
namespace aethernx {
class GpuHal {
public:
    virtual ~GpuHal() = default;
    virtual void init() = 0;
    virtual void shutdown() = 0;
    virtual void present() = 0;
};
} // namespace aethernx
