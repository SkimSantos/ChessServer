#include "stats/StatsController.hpp"

#include <drogon/drogon.h>

#include "settings/Settings.hpp"
#include "stats/Stats.hpp"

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

Json::Value tallyJson(const Tally& t) {
    Json::Value o;
    o["moves"] = t.moves;
    o["correct"] = t.correct;
    o["inaccuracies"] = t.inaccuracies;
    o["wrong"] = t.wrong;
    return o;
}

Json::Value groupsJson(const std::vector<ErrorGroup>& groups) {
    Json::Value arr(Json::arrayValue);
    for (const auto& g : groups) {
        Json::Value o;
        o["label"] = g.label;
        o["repertoireId"] = g.repertoireId ? Json::Value(*g.repertoireId) : Json::Value(Json::nullValue);
        o["repertoire"] = g.repertoire;
        o["moves"] = g.moves;
        o["wrong"] = g.wrong;
        arr.append(o);
    }
    return arr;
}
}  // namespace

void registerStatsRoutes(const drogon::orm::DbClientPtr& db) {
    // Auth is enforced by the /api/* gate (see auth/AuthFilter.hpp).
    drogon::app().registerHandler(
        "/api/stats",
        [db](const HttpRequestPtr& req, Callback&& cb) {
            auto raw = req->getParameter("last");
            int last = 100;
            if (!raw.empty()) {
                if (raw == "50") last = 50;
                else if (raw == "100") last = 100;
                else if (raw == "250") last = 250;
                else if (raw == "500") last = 500;
                else return cb(jsonError("last must be 50, 100, 250 or 500", drogon::k400BadRequest));
            }
            try {
                Json::Value body;
                body["last"] = last;
                Json::Value games;
                games["total"] = tallyJson(Tally{});
                games["phases"] = Json::Value(Json::arrayValue);
                if (auto name = currentUsername(db)) {
                    auto gs = gameStats(db, *name, last);
                    games["total"] = tallyJson(gs.total);
                    for (const auto& [phase, t] : gs.phases) {
                        auto o = tallyJson(t);
                        o["phase"] = phaseName(phase);
                        games["phases"].append(o);
                    }
                }
                body["games"] = games;
                auto ts = trainingStats(db, last);
                body["training"]["puzzle"] = tallyJson(ts.puzzle);
                body["training"]["drill"] = tallyJson(ts.drill);
                body["training"]["mistakes"] = tallyJson(ts.mistakes);
                body["training"]["motifs"] = groupsJson(ts.motifs);
                body["training"]["lines"] = groupsJson(ts.lines);
                cb(HttpResponse::newHttpJsonResponse(body));
            } catch (const std::exception&) {
                cb(jsonError("query failed", drogon::k500InternalServerError));
            }
        },
        {drogon::Get});
}
