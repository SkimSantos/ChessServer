#include "settings/SettingsController.hpp"

#include <drogon/drogon.h>

#include "settings/Settings.hpp"

using drogon::HttpRequestPtr;
using drogon::HttpResponse;
using drogon::HttpResponsePtr;
using Callback = std::function<void(const HttpResponsePtr&)>;

void registerSettingsRoutes(const drogon::orm::DbClientPtr& db) {
    // Auth is enforced by the /api/* gate (see auth/AuthFilter.hpp).
    drogon::app().registerHandler(
        "/api/settings",
        [db](const HttpRequestPtr&, Callback&& cb) {
            Json::Value body;
            auto name = currentUsername(db);
            body["username"] = name ? Json::Value(*name) : Json::Value(Json::nullValue);
            cb(HttpResponse::newHttpJsonResponse(body));
        },
        {drogon::Get});

    drogon::app().registerHandler(
        "/api/settings",
        [db](const HttpRequestPtr& req, Callback&& cb) {
            auto json = req->getJsonObject();
            std::string raw = json && json->isMember("username") && (*json)["username"].isString()
                                  ? (*json)["username"].asString()
                                  : "";
            Json::Value body;
            if (!setUsername(db, raw)) {
                body["error"] = "invalid username";
                auto resp = HttpResponse::newHttpJsonResponse(body);
                resp->setStatusCode(drogon::k400BadRequest);
                return cb(resp);
            }
            body["username"] = *currentUsername(db);
            cb(HttpResponse::newHttpJsonResponse(body));
        },
        {drogon::Put});
}
