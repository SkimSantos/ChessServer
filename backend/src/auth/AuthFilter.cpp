#include "auth/AuthFilter.hpp"

#include <drogon/drogon.h>

#include <algorithm>
#include <cctype>

bool passwordMatches(std::string_view given, std::string_view expected) {
    // Fold the length difference in and compare over the longer length, so timing does not
    // reveal where (or whether) the strings differ.
    unsigned diff = given.size() != expected.size();
    const size_t n = std::max(given.size(), expected.size());
    for (size_t i = 0; i < n; ++i) {
        unsigned char a = i < given.size() ? static_cast<unsigned char>(given[i]) : 0;
        unsigned char b = i < expected.size() ? static_cast<unsigned char>(expected[i]) : 0;
        diff |= a ^ b;
    }
    return diff == 0;
}

bool sessionGrantsAuth(bool authFlag, std::string_view cookieId, std::string_view sessionId) {
    return authFlag && !cookieId.empty() && cookieId == sessionId;
}

bool isAuthenticated(const drogon::HttpRequestPtr& req) {
    auto session = req->session();
    return session && sessionGrantsAuth(session->getOptional<bool>("auth").value_or(false),
                                        req->getCookie(kSessionCookie), session->sessionId());
}

namespace {
std::string lower(std::string_view v) {
    std::string s(v);
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return std::tolower(c); });
    return s;
}
}  // namespace

bool isPublicApiPath(const std::string& path) {
    const auto p = lower(path);
    return p == "/api/health" || p == "/api/login" || p == "/api/session";
}

// Drogon lower-cases paths when routing, so the decision must be case-insensitive too.
bool requiresAuth(std::string_view path) {
    const auto p = lower(path);
    return p.rfind("/api/", 0) == 0 && !isPublicApiPath(p);
}

drogon::HttpResponsePtr unauthorizedResponse() {
    Json::Value body;
    body["error"] = "unauthorized";
    auto resp = drogon::HttpResponse::newHttpJsonResponse(body);
    resp->setStatusCode(drogon::k401Unauthorized);
    return resp;
}

void AuthFilter::doFilter(const drogon::HttpRequestPtr& req, drogon::FilterCallback&& fcb,
                          drogon::FilterChainCallback&& fccb) {
    if (isAuthenticated(req)) {
        fccb();
    } else {
        fcb(unauthorizedResponse());
    }
}

void registerAuthFilter() { drogon::app().registerFilter(std::make_shared<AuthFilter>()); }

void installApiAuthGate() {
    drogon::app().registerPreRoutingAdvice([](const drogon::HttpRequestPtr& req, drogon::AdviceCallback&& cb,
                                              drogon::AdviceChainCallback&& chain) {
        if (requiresAuth(req->path()) && !isAuthenticated(req)) {
            cb(unauthorizedResponse());
        } else {
            chain();
        }
    });
}
