#pragma once
// Runs f(0) .. f(n - 1) spread over the computer's cores. Each f(i) must only
// write to its own results (no shared state without a lock).

#include <algorithm>
#include <atomic>
#include <thread>
#include <vector>

namespace aw {

template <class F>
void parallelFor(int n, F&& f) {
    const int cores = static_cast<int>(std::max(1u, std::thread::hardware_concurrency()));
    const int threads = std::clamp(cores, 1, std::max(1, n));
    if (threads <= 1) {
        for (int i = 0; i < n; ++i) f(i);
        return;
    }
    std::atomic<int> next{0};
    const auto work = [&] {
        for (int i = next.fetch_add(1); i < n; i = next.fetch_add(1)) f(i);
    };
    std::vector<std::thread> pool;
    pool.reserve(static_cast<std::size_t>(threads - 1));
    for (int t = 1; t < threads; ++t) pool.emplace_back(work);
    work();
    for (std::thread& t : pool) t.join();
}

}  // namespace aw
