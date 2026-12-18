#include "games/GamesController.hpp"

#include <drogon/drogon.h>

#include <algorithm>
#include <sstream>

#include "insights/InsightsController.hpp"
#include "settings/Settings.hpp"

using drogon::HttpRequestPtr;
using drogon::HttpResponse;
using drogon::HttpResponsePtr;
using Callback = std::function<void(const HttpResponsePtr&)>;
using drogon::orm::Result;

namespace {
constexpr int kDefaultLimit = 50, kMaxLimit = 200;

HttpResponsePtr jsonError(const std::string& msg, drogon::HttpStatusCode code) {
    Json::Value body;
    body["error"] = msg;
    auto resp = HttpResponse::newHttpJsonResponse(body);
    resp->setStatusCode(code);
    return resp;
}

// Parses a non-negative integer query value; false when present but malformed.
bool parseCount(const std::string& s, int fallback, int max, int& out) {
    if (s.empty()) {
        out = fallback;
        return true;
    }
    if (s.size() > 9 || !std::all_of(s.begin(), s.end(), [](unsigned char c) { return std::isdigit(c); }))
        return false;
    out = std::min(std::stoi(s), max);
    return true;
}

// Selected columns shared by the list and the detail query (alias g).
const char* const kGameCols =
    "g.id, g.chesscom_url, g.white, g.black, g.user_color, g.result, g.time_class,"
    " to_char(g.end_time at time zone 'UTC', 'YYYY-MM-DD\"T\"HH24:MI:SS\"Z\"') as end_iso,"
    " g.opening_family, g.opening_variation, g.status";

template <class T>
Json::Value nullable(const drogon::orm::Field& f) {
    return f.isNull() ? Json::Value(Json::nullValue) : Json::Value(f.as<T>());
}

Json::Value gameJson(const drogon::orm::Row& r) {
    Json::Value o;
    o["id"] = static_cast<Json::Int64>(r["id"].as<long long>());
    o["url"] = r["chesscom_url"].as<std::string>();
    o["white"] = r["white"].as<std::string>();
    o["black"] = r["black"].as<std::string>();
    o["userColor"] = r["user_color"].as<std::string>();
    o["result"] = r["result"].as<std::string>();
    o["timeClass"] = nullable<std::string>(r["time_class"]);
    o["endTime"] = r["end_iso"].as<std::string>();
    o["family"] = nullable<std::string>(r["opening_family"]);
    o["variation"] = nullable<std::string>(r["opening_variation"]);
    o["status"] = r["status"].as<std::string>();
    return o;
}

Json::Value pvJson(const drogon::orm::Field& f) {
    Json::Value arr(Json::arrayValue);
    if (f.isNull()) return arr;
    std::istringstream in(f.as<std::string>());
    for (std::string tok; in >> tok;) arr.append(tok);
    return arr;
}
}  // namespace

void registerGamesRoutes(const drogon::orm::DbClientPtr& db) {
    drogon::app().registerHandler(
        "/api/games",
        [db](const HttpRequestPtr& req, Callback&& cb) {
            try {
                Json::Value body;
                body["items"] = Json::Value(Json::arrayValue);
                body["total"] = 0;
                auto name = currentUsername(db);
                if (!name) return cb(HttpResponse::newHttpJsonResponse(body));
                int limit = 0, offset = 0;
                if (!parseCount(req->getParameter("limit"), kDefaultLimit, kMaxLimit, limit) ||
                    !parseCount(req->getParameter("offset"), 0, 1'000'000'000, offset))
                    return cb(jsonError("limit and offset must be non-negative integers", drogon::k400BadRequest));
                std::string err;
                auto f = parseInsightFilter(req, *name, err);
                if (!f) return cb(jsonError(err, drogon::k400BadRequest));
                auto a = filterArgs(*f);

                std::string where = kGameListFilterSql;  // no 365-day clamp: aged-out games stay listed
                body["total"] = static_cast<int>(
                    db->execSqlSync("select count(*) from games g where " + where, a.username, a.color, a.timeClass,
                                    a.from, a.to)[0][0]
                        .as<long long>());
                auto rows = db->execSqlSync(std::string("select ") + kGameCols + " from games g where " + where +
                                                " order by g.end_time desc, g.id desc limit $6::int offset $7::int",
                                            a.username, a.color, a.timeClass, a.from, a.to, limit, offset);
                for (const auto& r : rows) body["items"].append(gameJson(r));
                cb(HttpResponse::newHttpJsonResponse(body));
            } catch (const std::exception&) {
                cb(jsonError("query failed", drogon::k500InternalServerError));
            }
        },
        {drogon::Get});

    drogon::app().registerHandler(
        "/api/games/{id}",
        [db](const HttpRequestPtr&, Callback&& cb, const std::string& idStr) {
            try {
                auto name = currentUsername(db);
                if (!name || idStr.empty() || idStr.size() > 18 ||
                    !std::all_of(idStr.begin(), idStr.end(), [](unsigned char c) { return std::isdigit(c); }))
                    return cb(jsonError("game not found", drogon::k404NotFound));
                long long id = std::stoll(idStr);
                auto rows = db->execSqlSync(std::string("select ") + kGameCols +
                                                ", g.pgn, g.white_elo, g.black_elo from games g"
                                                " where g.id = $1 and g.username = $2",
                                            id, *name);
                if (rows.empty()) return cb(jsonError("game not found", drogon::k404NotFound));
                Json::Value body = gameJson(rows[0]);
                body["pgn"] = rows[0]["pgn"].as<std::string>();
                body["whiteElo"] = nullable<int>(rows[0]["white_elo"]);
                body["blackElo"] = nullable<int>(rows[0]["black_elo"]);
                body["moves"] = Json::Value(Json::arrayValue);
                auto moves = db->execSqlSync(
                    "select ply, san, uci, fen_before, eval_before, eval_after, mate_before, mate_after, best_uci,"
                    " pv, win_drop, grade, tactic_kind, tactic_motif, tactic_sub, clock_ms"
                    " from moves where game_id = $1 order by ply",
                    id);
                for (const auto& m : moves) {
                    Json::Value o;
                    o["ply"] = m["ply"].as<int>();
                    o["san"] = m["san"].as<std::string>();
                    o["uci"] = m["uci"].as<std::string>();
                    o["fenBefore"] = m["fen_before"].as<std::string>();
                    o["evalBefore"] = nullable<int>(m["eval_before"]);
                    o["evalAfter"] = nullable<int>(m["eval_after"]);
                    o["mateBefore"] = nullable<int>(m["mate_before"]);
                    o["mateAfter"] = nullable<int>(m["mate_after"]);
                    o["bestUci"] = nullable<std::string>(m["best_uci"]);
                    o["pv"] = pvJson(m["pv"]);
                    o["winDrop"] = nullable<double>(m["win_drop"]);
                    o["grade"] = nullable<std::string>(m["grade"]);
                    o["tacticKind"] = nullable<std::string>(m["tactic_kind"]);
                    o["tacticMotif"] = nullable<std::string>(m["tactic_motif"]);
                    o["tacticSub"] = nullable<std::string>(m["tactic_sub"]);
                    o["clockMs"] = nullable<int>(m["clock_ms"]);
                    body["moves"].append(o);
                }
                cb(HttpResponse::newHttpJsonResponse(body));
            } catch (const std::exception&) {
                cb(jsonError("query failed", drogon::k500InternalServerError));
            }
        },
        {drogon::Get});
}
