#pragma once
#include <drogon/orm/DbClient.h>

#include <chrono>
#include <functional>
#include <memory>
#include <atomic>
#include <mutex>
#include <optional>
#include <thread>
#include <string>

#include "import/HttpFetcher.hpp"
#include "openings/OpeningBook.hpp"

struct ImportStatus {
    std::string state;  // idle | running | error
    std::string message;
    int monthsDone = 0, monthsTotal = 0;
};

class ImportService {
   public:
    ImportService(drogon::orm::DbClientPtr db, std::shared_ptr<HttpFetcher> fetcher, const OpeningBook& book,
                  std::function<void()> onNewGames, std::function<void(std::chrono::seconds)> sleep);

    ~ImportService();

    // Claims the "running" state and runs the import on an owned background thread.
    // False if an import is already running; throws if the thread cannot be created
    // (status is then "error").
    bool start(const std::string& username, std::chrono::sys_seconds now);
    // Async-signal-safe (atomics only, no locks): only raises the stop flag (safe from a signal handler).
    void requestStop() {
        stop_ = true;
        fetcher_->cancel();
    }
    // Asks a running import to stop (checked between months and before backoff sleeps) and joins it.
    void stop();

    // Synchronous.
    void run(const std::string& username, std::chrono::sys_seconds now);
    // Joins a finished or running import without asking it to stop.
    void wait();

    // `now` of the last import of `username` that finished without error or stop.
    std::optional<std::chrono::sys_seconds> lastSync(const std::string& username);
    // Starts an import unless one is running, or the last success or the last attempt through
    // this method is younger than minAge. True if it started.
    bool syncIfStale(const std::string& username, std::chrono::sys_seconds now, std::chrono::seconds minAge);
    ImportStatus status() const;

   private:
    bool tryStart();
    FetchResult fetchWithRetry(const std::string& url);
    void setStatus(const std::string& state, const std::string& message, int done, int total);
    int insertMonth(const std::string& username, const Json::Value& month, std::chrono::sys_seconds now);

    drogon::orm::DbClientPtr db_;
    std::shared_ptr<HttpFetcher> fetcher_;
    const OpeningBook& book_;
    std::function<void()> onNewGames_;
    std::function<void(std::chrono::seconds)> sleep_;
    mutable std::mutex mu_;
    std::mutex threadMu_;  // guards thread_ (never held by run())
    std::thread thread_;
    std::atomic<bool> stop_{false};
    ImportStatus status_{"idle", "", 0, 0};
    std::optional<std::chrono::sys_seconds> lastAttempt_;  // guarded by mu_
};
