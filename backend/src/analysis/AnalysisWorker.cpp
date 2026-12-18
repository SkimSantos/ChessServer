#include "analysis/AnalysisWorker.hpp"

#include <chrono>
#include <future>
#include <iostream>
#include <stdexcept>

#include "chess/Pgn.hpp"

namespace {
constexpr int kMaxAttempts = 3;
constexpr auto kIdleWait = std::chrono::seconds(30);
constexpr auto kFailureBackoff = std::chrono::seconds(5);
constexpr auto kCommitWait = std::chrono::seconds(60);

struct StopRequested : std::exception {
    const char* what() const noexcept override { return "analysis stopped"; }
};

// Forwards to the real engine but aborts the game (by throwing) once stop is requested.
class StopAwareEngine : public Engine {
   public:
    StopAwareEngine(Engine& inner, const std::atomic<bool>& stop) : inner_(inner), stop_(stop) {}
    void newGame() override { inner_.newGame(); }
    EngineResult analyse(const std::string& fen, int depth) override {
        if (stop_) throw StopRequested();
        return inner_.analyse(fen, depth);
    }

   private:
    Engine& inner_;
    const std::atomic<bool>& stop_;
};

std::string joinPv(const std::vector<std::string>& pv) {
    std::string s;
    for (const auto& m : pv) {
        if (!s.empty()) s += ' ';
        s += m;
    }
    return s;
}
}  // namespace

AnalysisWorker::AnalysisWorker(drogon::orm::DbClientPtr db, std::function<std::unique_ptr<Engine>()> makeEngine,
                               int depth, int count)
    : db_(std::move(db)), makeEngine_(std::move(makeEngine)), depth_(depth), count_(count) {}

AnalysisWorker::~AnalysisWorker() { stop(); }

void AnalysisWorker::start() {
    db_->execSqlSync("update games set status='pending' where status='in_progress'");
    for (int i = 0; i < count_; ++i) threads_.emplace_back([this] { loop(); });
}

void AnalysisWorker::stop() {
    {
        std::lock_guard<std::mutex> lk(mu_);
        stop_ = true;
    }
    cv_.notify_all();
    for (auto& t : threads_)
        if (t.joinable()) t.join();
    threads_.clear();
}

void AnalysisWorker::wake() {
    {
        std::lock_guard<std::mutex> lk(mu_);
        ++wakeGen_;
    }
    cv_.notify_all();
}

bool AnalysisWorker::processOne() {
    std::lock_guard<std::mutex> lk(engineMu_);
    return processWith(engine_) != Outcome::None;
}

void AnalysisWorker::loop() {
    std::unique_ptr<Engine> engine;  // one engine per worker thread
    while (!stop_) {
        uint64_t seen;
        {
            std::lock_guard<std::mutex> lk(mu_);
            seen = wakeGen_;
        }
        Outcome outcome = Outcome::Failed;
        try {
            outcome = processWith(engine);
        } catch (const std::exception& e) {  // e.g. the database is unreachable
            std::cerr << "analysis: " << e.what() << std::endl;
        }
        if (stop_ || outcome == Outcome::Analysed) continue;
        std::unique_lock<std::mutex> lk(mu_);
        if (outcome == Outcome::Failed)  // back off so a broken engine does not burn every game's attempts
            cv_.wait_for(lk, kFailureBackoff, [&] { return stop_.load(); });
        else
            cv_.wait_for(lk, kIdleWait, [&] { return stop_ || wakeGen_ != seen; });
    }
}

AnalysisWorker::Outcome AnalysisWorker::processWith(std::unique_ptr<Engine>& engine) {
    auto claimed = db_->execSqlSync(
        "update games set status='in_progress' where id = ("
        " select id from games where status='pending' order by end_time desc limit 1 for update skip locked)"
        " returning id, pgn, user_color");
    if (claimed.empty()) return Outcome::None;
    const auto gameId = claimed[0]["id"].as<int64_t>();
    const auto pgn = claimed[0]["pgn"].as<std::string>();
    const auto color = claimed[0]["user_color"].as<std::string>();

    try {
        if (!engine) engine = makeEngine_();
        StopAwareEngine guarded(*engine, stop_);
        auto moves = analyseGame(parseAndReplay(pgn), guarded, depth_, color.empty() ? 'w' : color[0]);
        persist(gameId, moves);
    } catch (const StopRequested&) {
        db_->execSqlSync("update games set status='pending' where id=$1 and status='in_progress'", gameId);
        return Outcome::Failed;
    } catch (const std::exception& e) {
        std::cerr << "analysis: game " << gameId << " failed: " << e.what() << std::endl;
        engine.reset();  // recreated on the next game
        db_->execSqlSync(
            "update games set attempts = attempts + 1,"
            " status = case when attempts + 1 >= $2 then 'failed' else 'pending' end where id=$1",
            gameId, kMaxAttempts);
        return Outcome::Failed;
    }
    if (onAnalyzed) onAnalyzed(gameId);
    return Outcome::Analysed;
}

void AnalysisWorker::persist(int64_t gameId, const std::vector<MoveAnalysis>& moves) {
    auto committed = std::make_shared<std::promise<bool>>();
    auto done = committed->get_future();
    auto trans = db_->newTransaction([committed](bool ok) { committed->set_value(ok); });
    try {
        trans->execSqlSync("delete from moves where game_id=$1", gameId);
        for (const auto& m : moves) {
            std::optional<std::string> kind = m.tacticKind, motif, sub;
            if (m.tactic) {
                motif = m.tactic->motif;
                if (!m.tactic->sub.empty()) sub = m.tactic->sub;
            }
            trans->execSqlSync(
                "insert into moves(game_id, ply, san, uci, fen_before, eval_before, eval_after, mate_before,"
                " mate_after, best_uci, pv, win_drop, grade, tactic_kind, tactic_motif, tactic_sub, clock_ms)"
                " values($1,$2,$3,$4,$5,$6,$7,$8,$9,nullif($10,''),$11,$12,$13,$14,$15,$16,$17)",
                gameId, m.ply, m.san, m.uci, m.fenBefore, m.evalBefore, m.evalAfter, m.mateBefore, m.mateAfter,
                m.bestUci, joinPv(m.pv), static_cast<float>(m.winDrop), toString(m.grade), kind, motif, sub,
                m.clockMs);
        }
        trans->execSqlSync("update games set status='analyzed', analyzed_at=now() where id=$1", gameId);
    } catch (...) {
        trans->rollback();
        throw;
    }
    trans.reset();  // commits
    if (done.wait_for(kCommitWait) != std::future_status::ready || !done.get())
        throw std::runtime_error("commit failed");
}
