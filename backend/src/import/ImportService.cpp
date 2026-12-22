#include "import/ImportService.hpp"

#include <drogon/drogon.h>

#include <iostream>
#include <set>

#include "chess/Pgn.hpp"
#include "import/ChessCom.hpp"

using namespace std::chrono;

ImportService::ImportService(drogon::orm::DbClientPtr db, std::shared_ptr<HttpFetcher> fetcher,
                             const OpeningBook& book, std::function<void()> onNewGames,
                             std::function<void(seconds)> sleep)
    : db_(std::move(db)),
      fetcher_(std::move(fetcher)),
      book_(book),
      onNewGames_(std::move(onNewGames)),
      sleep_(std::move(sleep)) {}

ImportStatus ImportService::status() const {
    std::lock_guard<std::mutex> lk(mu_);
    return status_;
}

void ImportService::setStatus(const std::string& state, const std::string& message, int done, int total) {
    std::lock_guard<std::mutex> lk(mu_);
    status_ = {state, message, done, total};
}

ImportService::~ImportService() { stop(); }

void ImportService::stop() {
    requestStop();
    std::lock_guard<std::mutex> lk(threadMu_);
    if (thread_.joinable()) thread_.join();
}

void ImportService::wait() {
    std::lock_guard<std::mutex> lk(threadMu_);
    if (thread_.joinable()) thread_.join();
}

namespace {
std::string lastSyncKey(const std::string& username) { return "last_sync:" + username; }
}  // namespace

std::optional<sys_seconds> ImportService::lastSync(const std::string& username) {
    auto r = db_->execSqlSync("select value from settings where key = $1", lastSyncKey(username));
    if (r.empty()) return std::nullopt;
    try {
        return sys_seconds{seconds{std::stoll(r[0][0].as<std::string>())}};
    } catch (const std::exception&) {
        return std::nullopt;
    }
}

bool ImportService::syncIfStale(const std::string& username, sys_seconds now, seconds minAge) {
    auto fresh = [&](std::optional<sys_seconds> t) { return t && now - *t < minAge; };
    if (fresh(lastSync(username))) return false;
    {
        std::lock_guard<std::mutex> lk(mu_);
        if (status_.state == "running" || fresh(lastAttempt_)) return false;
        lastAttempt_ = now;  // recorded before starting so a start that throws still cools down
    }
    return start(username, now);
}

bool ImportService::start(const std::string& username, sys_seconds now) {
    if (!tryStart()) return false;
    try {
        std::lock_guard<std::mutex> lk(threadMu_);
        if (thread_.joinable()) thread_.join();  // previous run already finished
        if (stop_) {
            setStatus("idle", "", 0, 0);
            return true;
        }
        thread_ = std::thread([this, username, now] { run(username, now); });
    } catch (const std::exception& e) {
        setStatus("error", std::string("could not start import: ") + e.what(), 0, 0);
        throw;
    }
    return true;
}

bool ImportService::tryStart() {
    std::lock_guard<std::mutex> lk(mu_);
    if (status_.state == "running") return false;
    status_ = {"running", "", 0, 0};
    return true;
}

FetchResult ImportService::fetchWithRetry(const std::string& url) {
    FetchResult r = fetcher_->get(url);
    for (int wait = 2, tries = 0; r.status == 429 && tries < 3 && !stop_; wait *= 2, ++tries) {
        sleep_(seconds(wait));
        r = fetcher_->get(url);
    }
    return r;
}

int ImportService::insertMonth(const std::string& username, const Json::Value& month, sys_seconds now) {
    int inserted = 0;
    for (const auto& g : parseMonth(month, username, now)) {
        if (stop_) break;
        try {
            auto parsed = parseAndReplay(g.pgn);
            auto info = book_.identify(parsed.plies);
            auto eco = parsed.headers.count("ECO") ? parsed.headers["ECO"] : std::string();
            auto r = db_->execSqlSync(
                "insert into games(username, chesscom_url, pgn, user_color, white, black, white_elo, black_elo,"
                " result, time_class, end_time, eco, opening_family, opening_variation, book_exit_ply, status)"
                " values($1,$2,$3,$4,$5,$6,$7,$8,$9,$10,to_timestamp($11::bigint),nullif($12,''),$13,$14,$15,'pending')"
                " on conflict (chesscom_url) do nothing",
                username, g.url, g.pgn, std::string(1, g.userColor), g.white, g.black, g.whiteElo, g.blackElo,
                std::string(1, g.result), g.timeClass, static_cast<long long>(g.endTime.time_since_epoch().count()),
                eco, info.family, info.variation, info.bookExitPly);
            inserted += static_cast<int>(r.affectedRows());
        } catch (const std::invalid_argument& e) {
            std::cerr << "import: skipping unreplayable game " << g.url << ": " << e.what() << std::endl;
        }
    }
    return inserted;
}

void ImportService::run(const std::string& username, sys_seconds now) {
    setStatus("running", "", 0, 0);
    try {
        const std::string archivesUrl = "https://api.chess.com/pub/player/" + username + "/games/archives";
        auto ar = fetchWithRetry(archivesUrl);
        if (stop_) return setStatus("idle", "stopped", 0, 0);
        if (ar.status == 404 || ar.status == 410) return setStatus("error", "user not found", 0, 0);
        if (ar.status != 200) return setStatus("error", "chess.com request failed (" + std::to_string(ar.status) + ")", 0, 0);

        Json::Value root;
        Json::CharReaderBuilder rb;
        std::string errs;
        std::istringstream in(ar.body);
        if (!Json::parseFromStream(rb, in, &root, &errs)) return setStatus("error", "invalid response from chess.com", 0, 0);
        std::vector<std::string> urls;
        for (const auto& a : root["archives"]) urls.push_back(a.asString());

        auto today = floor<days>(now);
        auto window = archivesInWindow(urls, today);
        year_month_day ymd{today};
        char suffix[16];
        std::snprintf(suffix, sizeof suffix, "/%04d/%02u", static_cast<int>(ymd.year()),
                      static_cast<unsigned>(ymd.month()));
        const std::string currentSuffix = suffix;

        if (stop_) return setStatus("idle", "stopped", 0, 0);
        std::set<std::string> done;
        // A past month is final only if imported after it ended; earlier imports may miss games.
        for (const auto& row : db_->execSqlSync(
                 "select month_url, extract(epoch from imported_at)::bigint from import_months where username=$1",
                 username)) {
            auto url = row[0].as<std::string>();
            if (monthComplete(url, sys_seconds{seconds{row[1].as<long long>()}})) done.insert(url);
        }

        std::vector<std::string> todo;
        for (auto it = window.rbegin(); it != window.rend(); ++it) {  // newest first
            bool isCurrent = it->size() >= currentSuffix.size() &&
                             it->compare(it->size() - currentSuffix.size(), currentSuffix.size(), currentSuffix) == 0;
            if (isCurrent || !done.count(*it)) todo.push_back(*it);
        }

        int total = static_cast<int>(todo.size()), count = 0;
        setStatus("running", "", 0, total);
        for (const auto& url : todo) {
            if (stop_) return setStatus("idle", "stopped", count, total);
            const std::string monthLabel = url.substr(url.size() >= 7 ? url.size() - 7 : 0);
            auto mr = fetchWithRetry(url);
            if (stop_) return setStatus("idle", "stopped", count, total);
            if (mr.status == 404 || mr.status == 410) {
                std::cerr << "import: month " << url << " not available (" << mr.status << "), skipping" << std::endl;
                setStatus("running", "", ++count, total);
                continue;
            }
            if (mr.status != 200)
                return setStatus("error",
                                 "chess.com request failed (" + std::to_string(mr.status) + ") for " + monthLabel, count,
                                 total);
            Json::Value month;
            std::istringstream min(mr.body);
            if (!Json::parseFromStream(rb, min, &month, &errs))
                return setStatus("error", "invalid response from chess.com", count, total);
            if (insertMonth(username, month, now) > 0 && onNewGames_) onNewGames_();
            if (stop_) return setStatus("idle", "stopped", count, total);  // partial month: not recorded
            db_->execSqlSync(
                "insert into import_months(username, month_url, imported_at) values($1,$2,to_timestamp($3)) "
                "on conflict (username, month_url) do update set imported_at=excluded.imported_at",
                username, url, static_cast<double>(now.time_since_epoch().count()));
            setStatus("running", "", ++count, total);
        }
        db_->execSqlSync(
            "insert into settings(key, value) values($1, $2) on conflict (key) do update set value = excluded.value",
            lastSyncKey(username), std::to_string(now.time_since_epoch().count()));
        setStatus("idle", "", count, total);
    } catch (const std::exception& e) {
        setStatus("error", e.what(), 0, 0);
    } catch (...) {
        setStatus("error", "unknown error", 0, 0);
    }
}
