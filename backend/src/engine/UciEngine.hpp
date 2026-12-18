#pragma once

#include <sys/types.h>

#include <chrono>
#include <string>

#include "engine/Engine.hpp"

// Drives a Stockfish (UCI) child process. Not thread-safe: use one per thread.
class UciEngine : public Engine {
   public:
    UciEngine(std::string path, int threads, int hashMb,
              std::chrono::seconds timeout = std::chrono::seconds(60));
    ~UciEngine() override;
    UciEngine(const UciEngine&) = delete;
    UciEngine& operator=(const UciEngine&) = delete;

    // Throws std::runtime_error on spawn failure, crash or timeout.
    EngineResult analyse(const std::string& fen, int depth) override;
    void newGame() override { newGamePending_ = true; }  // sent before the next analyse

   private:
    void spawn();
    void killChild();
    void send(const std::string& line);
    // Reads one line (without '\n'); throws on EOF/timeout after the deadline.
    std::string readLine(std::chrono::steady_clock::time_point deadline);
    void waitFor(const std::string& token, std::chrono::steady_clock::time_point deadline);

    std::string path_;
    int threads_, hashMb_;
    std::chrono::seconds timeout_;
    pid_t pid_ = -1;
    int in_ = -1;   // parent writes -> engine stdin
    int out_ = -1;  // parent reads <- engine stdout
    std::string buf_;
    bool newGamePending_ = true;
};
