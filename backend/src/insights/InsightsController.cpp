#include "insights/InsightsController.hpp"

#include <cstdio>

#include "settings/Settings.hpp"

using drogon::HttpRequestPtr;
using drogon::HttpResponse;
using drogon::HttpResponsePtr;
using Callback = std::function<void(const HttpResponsePtr&)>;

static HttpResponsePtr jsonError(const std::string& msg, drogon::HttpStatusCode code) {
    Json::Value body;
    body["error"] = msg;
    auto resp = HttpResponse::newHttpJsonResponse(body);
    resp->setStatusCode(code);
    return resp;
}

static std::optional<std::chrono::sys_days> parseDate(const std::string& s) {
    int y = 0;
    unsigned m = 0, d = 0;
    char tail = 0;
    if (s.size() != 10 || std::sscanf(s.c_str(), "%4d-%2u-%2u%c", &y, &m, &d, &tail) != 3) return std::nullopt;
    std::chrono::year_month_day ymd{std::chrono::year{y}, std::chrono::month{m}, std::chrono::day{d}};
    if (!ymd.ok()) return std::nullopt;
    return std::chrono::sys_days{ymd};
}

std::optional<InsightFilter> parseInsightFilter(const HttpRequestPtr& req, const std::string& username,
                                                std::string& error) {
    InsightFilter f;
    f.username = username;
    auto color = req->getParameter("color");
    if (!color.empty()) {
        if (color != "w" && color != "b") {
            error = "color must be w or b";
            return std::nullopt;
        }
        f.color = color[0];
    }
    auto tc = req->getParameter("timeClass");
    if (!tc.empty()) f.timeClass = tc;
    for (const char* key : {"from", "to"}) {
        auto v = req->getParameter(key);
        if (v.empty()) continue;
        auto d = parseDate(v);
        if (!d) {
            error = std::string(key) + " must be YYYY-MM-DD";
            return std::nullopt;
        }
        (std::string(key) == "from" ? f.from : f.to) = d;
    }
    return f;
}

void registerInsightsRoutes(const drogon::orm::DbClientPtr& db) {
    auto repo = std::make_shared<InsightsRepo>(db);

    // Shared wrapper: resolves username and filter; with no username, answers `emptyBody`.
    auto route = [db](const std::string& path, Json::Value emptyBody,
                      std::function<Json::Value(const HttpRequestPtr&, const InsightFilter&)> build) {
        drogon::app().registerHandler(
            path,
            [db, emptyBody, build](const HttpRequestPtr& req, Callback&& cb) {
                try {
                    auto name = currentUsername(db);
                    if (!name) return cb(HttpResponse::newHttpJsonResponse(emptyBody));
                    std::string err;
                    auto f = parseInsightFilter(req, *name, err);
                    if (!f) return cb(jsonError(err, drogon::k400BadRequest));
                    cb(HttpResponse::newHttpJsonResponse(build(req, *f)));
                } catch (const std::exception&) {
                    cb(jsonError("query failed", drogon::k500InternalServerError));
                }
            },
            {drogon::Get});
    };

    Json::Value emptyArr(Json::arrayValue);

    route("/api/insights/openings", emptyArr, [repo](const HttpRequestPtr& req, const InsightFilter& f) {
        Json::Value arr(Json::arrayValue);
        for (const auto& r : repo->openings(f, req->getParameter("group") == "variation")) {
            Json::Value o;
            o["family"] = r.family;
            o["variation"] = r.variation;
            o["color"] = r.color;
            o["games"] = r.games;
            o["wins"] = r.wins;
            o["draws"] = r.draws;
            o["losses"] = r.losses;
            o["scorePct"] = r.scorePct;
            arr.append(o);
        }
        return arr;
    });

    Json::Value emptyTiming(Json::arrayValue);
    for (int i = 0; i < 16; ++i) {
        Json::Value o;
        o["movesAfterExit"] = i;
        o["firstMistakes"] = 0;
        o["firstBlunders"] = 0;
        emptyTiming.append(o);
    }
    route("/api/insights/blunder-timing", emptyTiming, [repo](const HttpRequestPtr& req, const InsightFilter& f) {
        auto family = req->getParameter("family");
        Json::Value arr(Json::arrayValue);
        for (const auto& b : repo->blunderTiming(
                 f, family.empty() ? std::nullopt : std::optional<std::string>(family),
                 req->getParameter("relativeTo") == "repertoire")) {
            Json::Value o;
            o["movesAfterExit"] = b.movesAfterExit;
            o["firstMistakes"] = b.firstMistakes;
            o["firstBlunders"] = b.firstBlunders;
            arr.append(o);
        }
        return arr;
    });

    route("/api/insights/tactics", emptyArr, [repo](const HttpRequestPtr&, const InsightFilter& f) {
        Json::Value arr(Json::arrayValue);
        for (const auto& t : repo->tactics(f)) {
            Json::Value o;
            o["kind"] = t.kind;
            o["motif"] = t.motif;
            o["sub"] = t.sub;
            o["count"] = t.count;
            o["avgDrop"] = t.avgDrop;
            arr.append(o);
        }
        return arr;
    });

    Json::Value emptySummary;
    emptySummary["items"] = Json::Value(Json::arrayValue);
    emptySummary["coverage"]["analyzed"] = 0;
    emptySummary["coverage"]["total"] = 0;
    route("/api/insights/summary", emptySummary, [repo](const HttpRequestPtr&, const InsightFilter& f) {
        Json::Value body;
        body["items"] = Json::Value(Json::arrayValue);
        for (const auto& s : repo->summary(f)) {
            Json::Value o;
            o["type"] = s.type;
            o["label"] = s.label;
            o["count"] = s.count;
            o["metric"] = s.metric;
            body["items"].append(o);
        }
        auto c = repo->coverage(f);
        body["coverage"]["analyzed"] = c.analyzed;
        body["coverage"]["total"] = c.total;
        return body;
    });
}
