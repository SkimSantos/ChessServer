#pragma once
#include <trantor/net/EventLoopThread.h>

#include <atomic>
#include <condition_variable>
#include <mutex>
#include <string>

struct FetchResult {
    int status;  // HTTP status; 0 on transport failure
    std::string body;
};

class HttpFetcher {
   public:
    virtual ~HttpFetcher() = default;
    virtual FetchResult get(const std::string& url) = 0;
    // Must be async-signal-safe (atomics only). Makes in-flight and future get() calls return {0, ""} promptly (used on shutdown).
    virtual void cancel() {}
};

// Synchronous HTTPS GET via Drogon's client. Call only from a non-IO thread
// (a sync request issued on an event-loop thread deadlocks). Uses its own event loop thread.
class DrogonHttpFetcher : public HttpFetcher {
   public:
    DrogonHttpFetcher();
    FetchResult get(const std::string& url) override;
    void cancel() override;

   private:
    std::mutex mu_;
    std::condition_variable cv_;
    std::atomic<bool> cancelled_{false};  // lock-free so cancel() is signal-safe
    // Own loop so in-flight requests (and their timeouts) still complete after the app's loops stop.
    trantor::EventLoopThread loopThread_{"ImportHttp"};
};
