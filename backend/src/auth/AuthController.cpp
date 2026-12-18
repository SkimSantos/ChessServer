#include "auth/AuthController.hpp"

#include <drogon/drogon.h>

#include <chrono>
#include <memory>

#include "auth/AuthFilter.hpp"
#include "auth/RateLimiter.hpp"

using drogon::HttpRequestPtr;
using drogon::HttpResponse;
using drogon::HttpResponsePtr;
using Callback = std::function<void(const HttpResponsePtr&)>;

namespace {
HttpResponsePtr jsonResponse(const Json::Value& body, drogon::HttpStatusCode code = drogon::k200OK) {
    auto resp = HttpResponse::newHttpJsonResponse(body);
    resp->setStatusCode(code);
    return resp;
}
}  // namespace

void registerAuthRoutes(const std::string& appPassword) {
    // 5 attempts / minute / IP. peerAddr (not X-Forwarded-For) so the key cannot be spoofed.
    auto limiter = std::make_shared<RateLimiter>(5, std::chrono::seconds(60));

    drogon::app().registerHandler(
        "/api/login",
        [limiter, appPassword](const HttpRequestPtr& req, Callback&& cb) {
            Json::Value err;
            if (!limiter->allow(req->peerAddr().toIp(), std::chrono::steady_clock::now())) {
                err["error"] = "too many attempts";
                return cb(jsonResponse(err, drogon::k429TooManyRequests));
            }
            auto json = req->getJsonObject();
            std::string given = json && json->isMember("password") && (*json)["password"].isString()
                                    ? (*json)["password"].asString()
                                    : "";
            if (!passwordMatches(given, appPassword)) {
                err["error"] = "invalid password";
                return cb(jsonResponse(err, drogon::k401Unauthorized));
            }
            // New session id on login against session fixation: Drogon swaps the id after this
            // handler and sends the new cookie; isAuthenticated refuses the old id (see AuthFilter).
            req->session()->insert("auth", true);
            req->session()->changeSessionIdToClient();
            Json::Value ok;
            ok["ok"] = true;
            cb(jsonResponse(ok));
        },
        {drogon::Post});

    drogon::app().registerHandler(
        "/api/logout",
        [](const HttpRequestPtr& req, Callback&& cb) {
            req->session()->clear();
            req->session()->changeSessionIdToClient();
            Json::Value ok;
            ok["ok"] = true;
            cb(jsonResponse(ok));
        },
        {drogon::Post});

    drogon::app().registerHandler(
        "/api/session",
        [](const HttpRequestPtr& req, Callback&& cb) {
            Json::Value body;
            body["authenticated"] = isAuthenticated(req);
            cb(jsonResponse(body));
        },
        {drogon::Get});
}
