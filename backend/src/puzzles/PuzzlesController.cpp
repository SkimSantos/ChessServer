#include "puzzles/PuzzlesController.hpp"

#include <algorithm>
#include <cctype>
#include <set>

#include "puzzles/PuzzleRepo.hpp"
#include "settings/Settings.hpp"

using drogon::HttpRequestPtr;
using drogon::HttpResponse;
using drogon::HttpResponsePtr;
using Callback = std::function<void(const HttpResponsePtr&)>;

namespace {
HttpResponsePtr jsonError(const std::string& msg, drogon::HttpStatusCode code) {
    Json::Value body;
    body["error"] = msg;
    auto resp = HttpResponse::newHttpJsonResponse(body);
    resp->setStatusCode(code);
    return resp;
}

bool parseId(const std::string& s, long long& out) {
    if (s.empty() || s.size() > 18 || !std::all_of(s.begin(), s.end(), [](unsigned char c) { return std::isdigit(c); }))
        return false;
    out = std::stoll(s);
    return true;
}
}  // namespace

void registerPuzzlesRoutes(const drogon::orm::DbClientPtr& db) {
    auto repo = std::make_shared<PuzzleRepo>(db);

    drogon::app().registerHandler(
        "/api/puzzles",
        [db, repo](const HttpRequestPtr& req, Callback&& cb) {
            try {
                static const std::set<std::string> kMotifs{"mate", "fork", "pin", "skewer",
                                                           "discovered", "hanging", "other"};
                auto motif = req->getParameter("motif");
                if (!motif.empty() && !kMotifs.count(motif))
                    return cb(jsonError("unknown motif", drogon::k400BadRequest));
                auto name = currentUsername(db);
                std::optional<Puzzle> p;
                if (name) p = repo->next(*name, motif.empty() ? std::nullopt : std::optional<std::string>(motif));
                if (!p) {
                    auto resp = HttpResponse::newHttpResponse();
                    resp->setStatusCode(drogon::k204NoContent);
                    return cb(resp);
                }
                Json::Value body;
                body["gameId"] = static_cast<Json::Int64>(p->gameId);
                body["ply"] = p->ply;
                body["fen"] = p->fen;
                body["motif"] = p->motif;
                body["sub"] = p->sub;
                body["solution"] = Json::Value(Json::arrayValue);
                for (const auto& m : p->solution) body["solution"].append(m);
                cb(HttpResponse::newHttpJsonResponse(body));
            } catch (const std::exception&) {
                cb(jsonError("query failed", drogon::k500InternalServerError));
            }
        },
        {drogon::Get});

    drogon::app().registerHandler(
        "/api/puzzles/{gameId}/{ply}/attempt",
        [db, repo](const HttpRequestPtr& req, Callback&& cb, const std::string& gameIdStr,
                   const std::string& plyStr) {
            try {
                auto json = req->getJsonObject();
                if (!json || !json->isObject() || !json->isMember("solved") || !(*json)["solved"].isBool())
                    return cb(jsonError("solved must be a boolean", drogon::k400BadRequest));
                long long gameId = 0, ply = 0;
                auto name = currentUsername(db);
                if (!parseId(gameIdStr, gameId) || !parseId(plyStr, ply) || ply > 100000 || !name ||
                    !repo->isPuzzle(*name, gameId, static_cast<int>(ply)))
                    return cb(jsonError("puzzle not found", drogon::k404NotFound));
                int correctMoves = 0;
                if (json->isMember("correctMoves")) {
                    if (!(*json)["correctMoves"].isIntegral())
                        return cb(jsonError("correctMoves must be an integer", drogon::k400BadRequest));
                    correctMoves = static_cast<int>(std::clamp<Json::Int64>((*json)["correctMoves"].asInt64(), 0, 10));
                }
                repo->recordAttempt(gameId, static_cast<int>(ply), (*json)["solved"].asBool(), correctMoves);
                auto resp = HttpResponse::newHttpResponse();
                resp->setStatusCode(drogon::k204NoContent);
                cb(resp);
            } catch (const std::exception&) {
                cb(jsonError("query failed", drogon::k500InternalServerError));
            }
        },
        {drogon::Post});
}
