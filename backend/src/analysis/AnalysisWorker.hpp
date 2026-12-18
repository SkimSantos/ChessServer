#pragma once

#include <drogon/orm/DbClient.h>

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

#include "analysis/AnalyseGame.hpp"
#include "engine/Engine.hpp"

// Background analysis of pending games, newest end_time first. Each worker thread owns one
// engine, created lazily through `makeEngine` and recreated after any failure.
class AnalysisWorker {
   public:
    AnalysisWorker(drogon::orm::DbClientPtr db, std::function<std::unique_ptr<Engine>()> makeEngine, int depth,
                   int count);
    ~AnalysisWorker();
    AnalysisWorker(const AnalysisWorker&) = delete;
    AnalysisWorker& operator=(const AnalysisWorker&) = delete;

    // Resets in_progress games to pending, then starts `count` worker threads.
    void start();
    // Async-signal-safe (atomics only): raises the stop flag; workers finish or abandon the
    // current game (it goes back to pending) at the next engine call.
    void requestStop() { stop_ = true; }
    // Requests stop, wakes idle workers and joins them.
    void stop();
    // Tells idle workers that new pending games may exist.
    void wake();

    // Claims the newest pending game (FOR UPDATE SKIP LOCKED), analyses and persists it.
    // False if no game was pending. Uses an engine owned by this object (not by a worker thread).
    bool processOne();

    // Called after a game is analysed and committed (Task 13 assigns it to a repertoire).
    std::function<void(int64_t)> onAnalyzed = [](int64_t) {};

   private:
    enum class Outcome { None, Analysed, Failed };
    Outcome processWith(std::unique_ptr<Engine>& engine);
    void persist(int64_t gameId, const std::vector<MoveAnalysis>& moves);
    void loop();

    drogon::orm::DbClientPtr db_;
    std::function<std::unique_ptr<Engine>()> makeEngine_;
    int depth_, count_;
    std::atomic<bool> stop_{false};
    std::mutex mu_;
    std::condition_variable cv_;
    uint64_t wakeGen_ = 0;  // guarded by mu_
    std::mutex engineMu_;   // guards engine_ (processOne callers)
    std::unique_ptr<Engine> engine_;
    std::vector<std::thread> threads_;
};
