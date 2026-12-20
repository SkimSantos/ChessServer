#include "repertoire/RepertoireController.hpp"

#include <algorithm>
#include <cctype>

#include "repertoire/RepertoireRepo.hpp"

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

HttpResponsePtr noContent() {
    auto resp = HttpResponse::newHttpResponse();
    resp->setStatusCode(drogon::k204NoContent);
    return resp;
}

bool parseId(const std::string& s, long long& out) {
    if (s.empty() || s.size() > 18 || !std::all_of(s.begin(), s.end(), [](unsigned char c) { return std::isdigit(c); }))
        return false;
    out = std::stoll(s);
    return true;
}

Json::Value nodeJson(const RepNode& n) {
    Json::Value o;
    o["id"] = static_cast<Json::Int64>(n.id);
    o["parentId"] = n.parentId ? Json::Value(static_cast<Json::Int64>(*n.parentId)) : Json::Value(Json::nullValue);
    o["epdBefore"] = n.epdBefore;
    o["san"] = n.san;
    o["uci"] = n.uci;
    o["fenAfter"] = n.fenAfter;
    o["isUserMove"] = n.isUserMove;
    o["isMain"] = n.isMain;
    return o;
}

std::string iso(std::chrono::sys_seconds t) {
    auto tt = std::chrono::system_clock::to_time_t(t);
    char buf[32];
    std::tm tm{};
    gmtime_r(&tt, &tm);
    std::strftime(buf, sizeof buf, "%Y-%m-%dT%H:%M:%SZ", &tm);
    return buf;
}

Json::Value infoJson(const RepertoireInfo& r) {
    Json::Value o;
    o["id"] = r.id;
    o["name"] = r.name;
    o["color"] = std::string(1, r.color);
    o["generated"] = r.generated;
    return o;
}

const char* kindName(DeviationKind k) {
    switch (k) {
        case DeviationKind::UserDeviated: return "user_deviated";
        case DeviationKind::OpponentNewMove: return "opponent_new_move";
        case DeviationKind::EndOfRepertoire: return "end_of_repertoire";
    }
    return "";
}

// Wraps a handler: parses the {id} (and optional {nodeId}) path values, maps NotFound to 404 and
// std::invalid_argument to 400, anything else to 500.
using Handler = std::function<HttpResponsePtr(const HttpRequestPtr&, int repId, long long nodeId)>;

void route(const std::string& path, drogon::HttpMethod method, bool hasNode, Handler h) {
    auto run = [h](const HttpRequestPtr& req, Callback&& cb, const std::string& idStr, const std::string& nodeStr) {
        long long id = 0, node = 0;
        if (!parseId(idStr, id) || id > 2000000000 || (!nodeStr.empty() && !parseId(nodeStr, node)))
            return cb(jsonError("not found", drogon::k404NotFound));
        try {
            cb(h(req, static_cast<int>(id), node));
        } catch (const NotFound& e) {
            cb(jsonError(e.what(), drogon::k404NotFound));
        } catch (const std::invalid_argument& e) {
            cb(jsonError(e.what(), drogon::k400BadRequest));
        } catch (const std::exception&) {
            cb(jsonError("query failed", drogon::k500InternalServerError));
        }
    };
    if (hasNode)
        drogon::app().registerHandler(
            path, [run](const HttpRequestPtr& req, Callback&& cb, const std::string& a, const std::string& b) {
                run(req, std::move(cb), a, b);
            },
            {method});
    else
        drogon::app().registerHandler(
            path, [run](const HttpRequestPtr& req, Callback&& cb, const std::string& a) {
                run(req, std::move(cb), a, "");
            },
            {method});
}
}  // namespace

void registerRepertoireRoutes(std::shared_ptr<RepertoireRepo> repo) {
    // Auth is enforced by the /api/* gate (see auth/AuthFilter.hpp).
    drogon::app().registerHandler(
        "/api/repertoires",
        [repo](const HttpRequestPtr&, Callback&& cb) {
            try {
                Json::Value arr(Json::arrayValue);
                for (const auto& r : repo->list()) arr.append(infoJson(r));
                cb(HttpResponse::newHttpJsonResponse(arr));
            } catch (const std::exception&) {
                cb(jsonError("query failed", drogon::k500InternalServerError));
            }
        },
        {drogon::Get});

    drogon::app().registerHandler(
        "/api/repertoires",
        [repo](const HttpRequestPtr& req, Callback&& cb) {
            auto json = req->getJsonObject();
            std::string name, color;
            if (json && json->isObject()) {
                if ((*json)["name"].isString()) name = (*json)["name"].asString();
                if ((*json)["color"].isString()) color = (*json)["color"].asString();
            }
            auto b = name.find_first_not_of(" \t\r\n");
            name = b == std::string::npos ? "" : name.substr(b, name.find_last_not_of(" \t\r\n") - b + 1);
            if (name.empty()) return cb(jsonError("name is required", drogon::k400BadRequest));
            if (name.size() > 100) return cb(jsonError("name must be at most 100 characters", drogon::k400BadRequest));
            if (color != "w" && color != "b") return cb(jsonError("color must be w or b", drogon::k400BadRequest));
            try {
                cb(HttpResponse::newHttpJsonResponse(infoJson(repo->create(name, color[0]))));
            } catch (const std::exception&) {
                cb(jsonError("query failed", drogon::k500InternalServerError));
            }
        },
        {drogon::Post});

    // Body {mode: "color"|"family", threshold: "mistake"|"inaccuracy"}, both optional.
    drogon::app().registerHandler(
        "/api/repertoires/generate",
        [repo](const HttpRequestPtr& req, Callback&& cb) {
            auto json = req->getJsonObject();
            std::string mode = "color", threshold = "mistake";
            if (json && json->isObject()) {
                if ((*json)["mode"].isString()) mode = (*json)["mode"].asString();
                if ((*json)["threshold"].isString()) threshold = (*json)["threshold"].asString();
            }
            if (mode != "color" && mode != "family")
                return cb(jsonError("mode must be color or family", drogon::k400BadRequest));
            if (threshold != "mistake" && threshold != "inaccuracy")
                return cb(jsonError("threshold must be mistake or inaccuracy", drogon::k400BadRequest));
            try {
                auto res = repo->generate(mode == "family",
                                          threshold == "mistake" ? Threshold::Mistake : Threshold::Inaccuracy);
                Json::Value body;
                body["created"] = Json::Value(Json::arrayValue);
                for (const auto& [info, nodes] : res.created) {
                    Json::Value o = infoJson(info);
                    o["nodes"] = nodes;
                    body["created"].append(o);
                }
                body["pendingGames"] = res.pendingGames;
                cb(HttpResponse::newHttpJsonResponse(body));
            } catch (const std::invalid_argument& e) {
                cb(jsonError(e.what(), drogon::k400BadRequest));
            } catch (const std::exception&) {
                cb(jsonError("query failed", drogon::k500InternalServerError));
            }
        },
        {drogon::Post});

    route("/api/repertoires/{id}", drogon::Delete, false, [repo](const HttpRequestPtr&, int id, long long) {
        auto lock = repo->lockMutations();
        repo->deleteRepertoire(id);
        repo->reassignAll();
        return noContent();
    });

    route("/api/repertoires/{id}/tree", drogon::Get, false, [repo](const HttpRequestPtr&, int id, long long) {
        auto info = repo->info(id);
        if (!info) throw NotFound("repertoire not found");
        Json::Value body = infoJson(*info);
        auto states = repo->drillStates(id);
        body["nodes"] = Json::Value(Json::arrayValue);
        for (const auto& n : repo->load(id).nodes) {
            Json::Value o = nodeJson(n);
            auto it = states.find(n.id);
            if (it == states.end()) {
                o["drill"] = Json::Value(Json::nullValue);
            } else {
                o["drill"]["box"] = it->second.box;
                o["drill"]["dueAt"] = iso(it->second.dueAt);
                o["drill"]["attempts"] = it->second.attempts;
                o["drill"]["failures"] = it->second.failures;
            }
            body["nodes"].append(o);
        }
        return HttpResponse::newHttpJsonResponse(body);
    });

    route("/api/repertoires/{id}/moves", drogon::Post, false, [repo](const HttpRequestPtr& req, int id, long long) {
        auto json = req->getJsonObject();
        if (!json || !json->isObject() || !(*json)["uci"].isString())
            return jsonError("uci is required", drogon::k400BadRequest);
        std::optional<int64_t> parent;
        const auto& p = (*json)["parentId"];
        if (json->isMember("parentId") && !p.isNull()) {
            if (!p.isIntegral()) return jsonError("parentId must be an integer or null", drogon::k400BadRequest);
            parent = p.asInt64();
        }
        auto lock = repo->lockMutations();
        auto r = repo->addMove(id, parent, (*json)["uci"].asString());
        repo->reassignAll();
        Json::Value body;
        body["node"] = nodeJson(r.node);
        body["warning"] = r.warning ? Json::Value(*r.warning) : Json::Value(Json::nullValue);
        return HttpResponse::newHttpJsonResponse(body);
    });

    route("/api/repertoires/{id}/nodes/{nodeId}", drogon::Delete, true,
          [repo](const HttpRequestPtr&, int id, long long node) {
              auto lock = repo->lockMutations();
              repo->deleteNode(id, node);
              repo->reassignAll();
              return noContent();
          });

    route("/api/repertoires/{id}/nodes/{nodeId}/main", drogon::Post, true,
          [repo](const HttpRequestPtr&, int id, long long node) {
              auto lock = repo->lockMutations();
              repo->setMain(id, node);
              repo->reassignAll();
              return noContent();
          });

    route("/api/repertoires/{id}/drill/next", drogon::Get, false, [repo](const HttpRequestPtr&, int id, long long) {
        Json::Value body;
        body["line"] = Json::Value(Json::arrayValue);
        for (const auto& n : repo->nextLine(id)) body["line"].append(nodeJson(n));
        return HttpResponse::newHttpJsonResponse(body);
    });

    route("/api/repertoires/{id}/drill/answer", drogon::Post, false,
          [repo](const HttpRequestPtr& req, int id, long long) {
              auto json = req->getJsonObject();
              if (!json || !json->isObject() || !(*json)["nodeId"].isIntegral() || !(*json)["correct"].isBool())
                  return jsonError("nodeId and correct are required", drogon::k400BadRequest);
              repo->answer(id, (*json)["nodeId"].asInt64(), (*json)["correct"].asBool());
              return noContent();
          });

    route("/api/repertoires/{id}/mistakes", drogon::Get, false, [repo](const HttpRequestPtr&, int id, long long) {
        Json::Value body;
        body["items"] = Json::Value(Json::arrayValue);
        for (const auto& it : repo->mistakes(id)) {
            Json::Value o;
            o["epd"] = it.epd;
            o["fen"] = it.fen;
            o["answerUci"] = it.answerUci;
            o["answerSan"] = it.answerSan;
            o["count"] = it.count;
            o["gameCount"] = it.gameCount;
            o["drillFailures"] = it.drillFailures;
            o["lastSeen"] = it.lastSeen.empty() ? Json::Value(Json::nullValue) : Json::Value(it.lastSeen);
            o["kinds"] = Json::Value(Json::arrayValue);
            for (auto k : it.kinds) o["kinds"].append(mistakeKindName(k));
            o["moves"] = Json::Value(Json::arrayValue);
            for (const auto& m : it.moves) {
                Json::Value mv;
                mv["uci"] = m.uci;
                mv["san"] = m.san;
                o["moves"].append(mv);
            }
            body["items"].append(o);
        }
        return HttpResponse::newHttpJsonResponse(body);
    });

    route("/api/repertoires/{id}/mistakes/answer", drogon::Post, false,
          [repo](const HttpRequestPtr& req, int id, long long) {
              auto json = req->getJsonObject();
              if (!json || !json->isObject() || !(*json)["epd"].isString() || !(*json)["uci"].isString() ||
                  !(*json)["correct"].isBool())
                  return jsonError("epd, uci and correct are required", drogon::k400BadRequest);
              auto epd = (*json)["epd"].asString();
              auto uci = (*json)["uci"].asString();
              if (epd.empty() || epd.size() > 100 || uci.size() < 4 || uci.size() > 5)
                  return jsonError("invalid epd or uci", drogon::k400BadRequest);
              repo->answerMistake(id, epd, uci, (*json)["correct"].asBool());
              return noContent();
          });

    route("/api/repertoires/{id}/check", drogon::Get, false, [repo](const HttpRequestPtr&, int id, long long) {
        auto [games, summary] = repo->check(id);
        Json::Value body;
        body["games"] = Json::Value(Json::arrayValue);
        for (const auto& g : games) {
            Json::Value o;
            o["gameId"] = static_cast<Json::Int64>(g.gameId);
            o["url"] = g.url;
            o["endTime"] = g.endTime;
            o["ply"] = g.deviation.ply;
            o["kind"] = kindName(g.deviation.kind);
            o["played"] = g.deviation.played;
            o["expectedSan"] = g.deviation.expectedSan ? Json::Value(*g.deviation.expectedSan) : Json::Value(Json::nullValue);
            body["games"].append(o);
        }
        body["summary"]["userDeviations"] = summary.userDeviations;
        body["summary"]["opponentNew"] = summary.opponentNew;
        if (summary.mostCommon) {
            body["summary"]["mostCommon"]["ply"] = summary.mostCommon->ply;
            body["summary"]["mostCommon"]["family"] = summary.mostCommon->family;
            body["summary"]["mostCommon"]["count"] = summary.mostCommon->count;
        } else {
            body["summary"]["mostCommon"] = Json::Value(Json::nullValue);
        }
        return HttpResponse::newHttpJsonResponse(body);
    });
}
