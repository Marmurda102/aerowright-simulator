#include "core/Parallel.h"

#ifdef _WIN32
#undef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00  // Windows 10
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

namespace aw {
namespace {
thread_local Urgency current = Urgency::Normal;
thread_local bool known = false;  // set at least once on this thread
}

void setUrgency(Urgency urgency) {
    if (known && urgency == current) return;
    current = urgency;
    known = true;
#ifdef _WIN32
    SetThreadPriority(GetCurrentThread(), urgency == Urgency::Window   ? THREAD_PRIORITY_ABOVE_NORMAL
                                          : urgency == Urgency::Normal ? THREAD_PRIORITY_NORMAL
                                                                       : THREAD_PRIORITY_BELOW_NORMAL);
    // On battery, Windows likes to put short jobs on its slowest cores. That is fine in the
    // background, but something you are dragging has to keep up.
    THREAD_POWER_THROTTLING_STATE power{};
    power.Version = THREAD_POWER_THROTTLING_CURRENT_VERSION;
    power.ControlMask = urgency == Urgency::Background ? 0 : THREAD_POWER_THROTTLING_EXECUTION_SPEED;
    SetThreadInformation(GetCurrentThread(), ThreadPowerThrottling, &power, sizeof(power));
#endif
}

Urgency urgencyNow() { return current; }

}  // namespace aw
