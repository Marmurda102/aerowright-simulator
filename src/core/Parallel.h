#pragma once
// Shares work between the computer's cores: runs f(0) to f(n - 1), several at once. Each one may
// only write to its own result.
// The window goes first, then normal work such as the tunnel's picture, and then the background.

#include <algorithm>
#include <atomic>
#include <thread>
#include <vector>

namespace aw {

// Sets how urgent the work on this thread is, and everything it starts.
enum class Urgency { Background = -1, Normal = 0, Window = 1 };
void setUrgency(Urgency urgency);
[[nodiscard]] Urgency urgencyNow();

// most: how many cores to use at most (0 = all).
template <class F>
void parallelFor(int n, F&& f, int most = 0) {
    const int all = static_cast<int>(std::max(1u, std::thread::hardware_concurrency()));
    const int cores = most > 0 ? std::min(most, all) : all;
    const int threads = std::clamp(cores, 1, std::max(1, n));
    if (threads <= 1) {
        for (int i = 0; i < n; ++i) f(i);
        return;
    }
    std::atomic<int> next{0};
    const Urgency urgency = urgencyNow();
    const auto work = [&] {
        setUrgency(urgency);
        for (int i = next.fetch_add(1); i < n; i = next.fetch_add(1)) f(i);
    };
    std::vector<std::thread> pool;
    pool.reserve(static_cast<std::size_t>(threads - 1));
    for (int t = 1; t < threads; ++t) pool.emplace_back(work);
    work();
    for (std::thread& t : pool) t.join();
}

}  // namespace aw
