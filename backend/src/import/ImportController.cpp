#include "import/ImportController.hpp"

#include <drogon/drogon.h>

#include <chrono>
#include <iostream>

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

static Json::Value isoOrNull(std::optional<std::chrono::sys_seconds> t) {
    if (!t) return Json::Value(Json::nullValue);
    auto tt = std::chrono::system_clock::to_time_t(*t);
    std::tm tm{};
    gmtime_r(&tt, &tm);
    char buf[32];
    std::strftime(buf, sizeof buf, "%Y-%m-%dT%H:%M:%SZ", &tm);
    return Json::Value(buf);
}

void registerImportRoutes(const drogon::orm::DbClientPtr& db, const std::shared_ptr<ImportService>& service) {
    // Auth is enforced by the /api/* gate (see auth/AuthFilter.hpp).
    drogon::app().registerHandler(
        "/api/import",
        [db, service](const HttpRequestPtr&, Callback&& cb) {
            auto name = currentUsername(db);
            if (!name) return cb(jsonError("no username set", drogon::k400BadRequest));
            try {
                // The service owns the thread: DrogonHttpFetcher::get is synchronous and must not run on an IO loop.
                if (!service->start(*name, std::chrono::floor<std::chrono::seconds>(std::chrono::system_clock::now())))
                    return cb(jsonError("import already running", drogon::k409Conflict));
            } catch (const std::exception&) {
                return cb(jsonError("could not start import", drogon::k500InternalServerError));
            }
            Json::Value body;
            body["started"] = true;
            auto resp = HttpResponse::newHttpJsonResponse(body);
            resp->setStatusCode(drogon::k202Accepted);
            cb(resp);
        },
        {drogon::Post});

    // Called when the site opens: syncs unless a sync ran or was tried within kSyncCooldown.
    drogon::app().registerHandler(
        "/api/import/sync",
        [db, service](const HttpRequestPtr&, Callback&& cb) {
            auto name = currentUsername(db);
            Json::Value body;
            body["started"] = false;
            body["lastSync"] = Json::Value(Json::nullValue);
            if (!name) return cb(HttpResponse::newHttpJsonResponse(body));
            try {
                body["started"] = service->syncIfStale(
                    *name, std::chrono::floor<std::chrono::seconds>(std::chrono::system_clock::now()), kSyncCooldown);
            } catch (const std::exception&) {
                return cb(jsonError("could not start import", drogon::k500InternalServerError));
            }
            body["lastSync"] = isoOrNull(service->lastSync(*name));
            cb(HttpResponse::newHttpJsonResponse(body));
        },
        {drogon::Post});

    drogon::app().registerHandler(
        "/api/import/status",
        [db, service](const HttpRequestPtr&, Callback&& cb) {
            auto st = service->status();
            Json::Value body;
            body["state"] = st.state;
            body["message"] = st.message;
            body["monthsDone"] = st.monthsDone;
            body["monthsTotal"] = st.monthsTotal;
            body["lastSync"] = Json::Value(Json::nullValue);
            Json::Value games;
            games["total"] = games["pending"] = games["analyzed"] = games["failed"] = 0;
            if (auto name = currentUsername(db)) {
                body["lastSync"] = isoOrNull(service->lastSync(*name));
                for (const auto& row :
                     db->execSqlSync("select status, count(*) from games where username=$1 group by status", *name)) {
                    auto s = row[0].as<std::string>();
                    int n = static_cast<int>(row[1].as<long long>());
                    games["total"] = games["total"].asInt() + n;
                    if (s == "pending" || s == "in_progress") games["pending"] = games["pending"].asInt() + n;
                    else if (s == "analyzed") games["analyzed"] = n;
                    else if (s == "failed") games["failed"] = n;
                }
            }
            body["games"] = games;
            cb(HttpResponse::newHttpJsonResponse(body));
        },
        {drogon::Get});
}

void scheduleAutoSync(const drogon::orm::DbClientPtr& db, const std::shared_ptr<ImportService>& service) {
    using namespace std::chrono_literals;
    auto tick = [db, service] {
        try {
            auto name = currentUsername(db);
            if (name)
                service->syncIfStale(*name, std::chrono::floor<std::chrono::seconds>(std::chrono::system_clock::now()),
                                     kSyncCooldown);
        } catch (const std::exception& e) {
            std::cerr << "auto sync failed to start: " << e.what() << std::endl;
        }
    };
    drogon::app().registerBeginningAdvice([tick] {
        auto* loop = drogon::app().getLoop();
        loop->runAfter(60s, tick);
        loop->runEvery(6h, tick);
    });
}
