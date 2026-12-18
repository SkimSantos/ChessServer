#include "auth/RateLimiter.hpp"

RateLimiter::RateLimiter(int maxAttempts, std::chrono::seconds window) : maxAttempts_(maxAttempts), window_(window) {}

bool RateLimiter::allow(const std::string& key, std::chrono::steady_clock::time_point now) {
    std::lock_guard<std::mutex> lock(mutex_);
    // Drop expired entries for all keys so the map cannot grow without bound.
    for (auto it = hits_.begin(); it != hits_.end();) {
        auto& q = it->second;
        while (!q.empty() && now - q.front() >= window_) q.pop_front();
        it = q.empty() ? hits_.erase(it) : std::next(it);
    }
    auto& q = hits_[key];
    if (static_cast<int>(q.size()) >= maxAttempts_) return false;
    q.push_back(now);
    return true;
}
