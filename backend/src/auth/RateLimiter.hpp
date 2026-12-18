#pragma once

#include <chrono>
#include <deque>
#include <mutex>
#include <string>
#include <unordered_map>

// Sliding-window limiter: at most `maxAttempts` allowed per key within `window`. Thread-safe.
class RateLimiter {
public:
    RateLimiter(int maxAttempts, std::chrono::seconds window);
    bool allow(const std::string& key, std::chrono::steady_clock::time_point now);

private:
    int maxAttempts_;
    std::chrono::seconds window_;
    std::mutex mutex_;
    std::unordered_map<std::string, std::deque<std::chrono::steady_clock::time_point>> hits_;
};
