#include "engine/UciEngine.hpp"

#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <sstream>
#include <stdexcept>
#include <thread>
#include <utility>

extern char** environ;

namespace {
using Clock = std::chrono::steady_clock;

void ignoreSigpipeOnce() {
    static const bool done = [] {
        signal(SIGPIPE, SIG_IGN);
        return true;
    }();
    (void)done;
}

}  // namespace

UciEngine::UciEngine(std::string path, int threads, int hashMb, std::chrono::seconds timeout)
    : path_(std::move(path)), threads_(threads), hashMb_(hashMb), timeout_(timeout) {
    ignoreSigpipeOnce();
}

UciEngine::~UciEngine() {
    if (pid_ > 0) {
        try {
            send("quit");
        } catch (...) {
        }
        for (int i = 0; i < 20; ++i) {  // wait up to ~200ms
            int st;
            if (waitpid(pid_, &st, WNOHANG) != 0) {
                pid_ = -1;
                break;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
    }
    killChild();
}

void UciEngine::killChild() {
    if (in_ >= 0) close(in_);
    if (out_ >= 0) close(out_);
    in_ = out_ = -1;
    if (pid_ > 0) {
        kill(pid_, SIGKILL);
        int st;
        while (waitpid(pid_, &st, 0) < 0 && errno == EINTR) {
        }
        pid_ = -1;
    }
    buf_.clear();
}

void UciEngine::send(const std::string& line) {
    std::string data = line + "\n";
    size_t off = 0;
    while (off < data.size()) {
        ssize_t n = write(in_, data.data() + off, data.size() - off);
        if (n < 0) {
            if (errno == EINTR) continue;
            throw std::runtime_error(std::string("engine write failed: ") + std::strerror(errno));
        }
        off += static_cast<size_t>(n);
    }
}

std::string UciEngine::readLine(Clock::time_point deadline) {
    for (;;) {
        auto nl = buf_.find('\n');
        if (nl != std::string::npos) {
            std::string line = buf_.substr(0, nl);
            buf_.erase(0, nl + 1);
            if (!line.empty() && line.back() == '\r') line.pop_back();
            return line;
        }
        auto left = std::chrono::duration_cast<std::chrono::milliseconds>(deadline - Clock::now()).count();
        if (left <= 0) throw std::runtime_error("engine timed out");
        pollfd p{out_, POLLIN, 0};
        int rc = poll(&p, 1, static_cast<int>(left));
        if (rc < 0) {
            if (errno == EINTR) continue;
            throw std::runtime_error(std::string("engine poll failed: ") + std::strerror(errno));
        }
        if (rc == 0) throw std::runtime_error("engine timed out");
        char tmp[4096];
        ssize_t n = read(out_, tmp, sizeof tmp);
        if (n < 0) {
            if (errno == EINTR) continue;
            throw std::runtime_error(std::string("engine read failed: ") + std::strerror(errno));
        }
        if (n == 0) throw std::runtime_error("engine closed its output (crashed?)");
        buf_.append(tmp, static_cast<size_t>(n));
    }
}

void UciEngine::waitFor(const std::string& token, Clock::time_point deadline) {
    for (;;)
        if (readLine(deadline) == token) return;
}

void UciEngine::spawn() {
    int toChild[2], fromChild[2];
    // O_CLOEXEC on every end: another thread's concurrent spawn must not inherit them.
    // The dup2 file actions below clear it on the child's own 0/1.
    if (pipe2(toChild, O_CLOEXEC) < 0) throw std::runtime_error("pipe failed");
    if (pipe2(fromChild, O_CLOEXEC) < 0) {
        close(toChild[0]);
        close(toChild[1]);
        throw std::runtime_error("pipe failed");
    }

    posix_spawn_file_actions_t fa;
    posix_spawn_file_actions_init(&fa);
    posix_spawn_file_actions_adddup2(&fa, toChild[0], STDIN_FILENO);
    posix_spawn_file_actions_adddup2(&fa, fromChild[1], STDOUT_FILENO);
    posix_spawn_file_actions_addclose(&fa, toChild[0]);
    posix_spawn_file_actions_addclose(&fa, fromChild[1]);
    posix_spawn_file_actions_addopen(&fa, STDERR_FILENO, "/dev/null", O_WRONLY, 0);

    char* argv[] = {const_cast<char*>(path_.c_str()), nullptr};
    pid_t pid;
    int rc = posix_spawn(&pid, path_.c_str(), &fa, nullptr, argv, environ);
    posix_spawn_file_actions_destroy(&fa);
    close(toChild[0]);
    close(fromChild[1]);
    if (rc != 0) {
        close(toChild[1]);
        close(fromChild[0]);
        throw std::runtime_error("cannot start engine '" + path_ + "': " + std::strerror(rc));
    }
    pid_ = pid;
    newGamePending_ = true;  // a fresh process starts a fresh game
    in_ = toChild[1];
    out_ = fromChild[0];
    buf_.clear();

    try {
        auto deadline = Clock::now() + timeout_;
        send("uci");
        waitFor("uciok", deadline);
        send("setoption name Threads value " + std::to_string(threads_));
        send("setoption name Hash value " + std::to_string(hashMb_));
        send("isready");
        waitFor("readyok", deadline);
    } catch (...) {
        killChild();
        throw;
    }
}

EngineResult UciEngine::analyse(const std::string& fen, int depth) {
    if (pid_ <= 0) spawn();
    try {
        auto deadline = Clock::now() + timeout_;
        if (newGamePending_) {
            send("ucinewgame");
            newGamePending_ = false;
        }
        send("isready");
        waitFor("readyok", deadline);
        send("position fen " + fen);
        send("go depth " + std::to_string(depth));

        EngineResult r;
        for (;;) {
            std::string line = readLine(deadline);
            std::istringstream ss(line);
            std::string tok;
            ss >> tok;
            if (tok == "bestmove") {
                std::string mv;
                ss >> mv;
                r.bestUci = (mv == "(none)" || mv == "0000") ? "" : mv;
                return r;
            }
            if (tok != "info") continue;
            std::vector<std::string> t;
            while (ss >> tok) t.push_back(tok);
            if (!t.empty() && t[0] == "string") continue;
            std::optional<int> cp, mate;
            std::vector<std::string> pv;
            bool bound = false, hasScore = false;
            for (size_t i = 0; i < t.size(); ++i) {
                if (t[i] == "score" && i + 2 < t.size()) {
                    int v = std::atoi(t[i + 2].c_str());
                    if (t[i + 1] == "cp") cp = v;
                    else if (t[i + 1] == "mate") mate = v;
                    hasScore = true;
                    i += 2;
                    if (i + 1 < t.size() && (t[i + 1] == "lowerbound" || t[i + 1] == "upperbound")) bound = true;
                } else if (t[i] == "pv") {
                    for (size_t j = i + 1; j < t.size() && pv.size() < 6; ++j) pv.push_back(t[j]);
                    break;
                }
            }
            if (!hasScore || bound || pv.empty()) continue;
            r.cp = cp;
            r.mate = mate;
            r.pv = std::move(pv);
        }
    } catch (...) {
        killChild();
        throw;
    }
}
