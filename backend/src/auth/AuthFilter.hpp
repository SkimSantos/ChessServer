#pragma once

// HOW TO PROTECT A ROUTE
//   Every `/api/*` path is protected by default: main.cpp installs a sync advice that applies
//   `isAuthenticated` to all `/api/` requests (including unknown paths) except the public list in
//   AuthFilter.cpp (`/api/health`, `/api/login`, `/api/session`). So a new controller needs
//   nothing: just register its handler under `/api/...`.
//   To make a route public, add its path to `isPublicApiPath` in AuthFilter.cpp.
//   `AuthFilter` is additionally registered (registerAuthFilter) so a route may also name it
//   explicitly: `app().registerHandler(path, handler, {drogon::Get, "AuthFilter"});`

#include <drogon/HttpFilter.h>

#include <string>
#include <string_view>

// Constant-time comparison (does not short-circuit on the first differing byte).
bool passwordMatches(std::string_view given, std::string_view expected);

// Name of the session cookie (main.cpp passes it to enableSession).
inline constexpr const char* kSessionCookie = "JSESSIONID";

// The auth decision: the session is flagged authenticated and the request reached it under the
// session's current id. Login rotates the id (changeSessionIdToClient), but Drogon keeps the old
// id mapped to the same session for ~10 s, so a planted pre-login id must be refused here.
bool sessionGrantsAuth(bool authFlag, std::string_view cookieId, std::string_view sessionId);

// True when the request's session has "auth" == true and was found under its current id.
bool isAuthenticated(const drogon::HttpRequestPtr& req);

// Case-insensitive gate decision: true for /api/* paths that are not public.
bool requiresAuth(std::string_view path);

// Paths under /api/ that never require authentication.
bool isPublicApiPath(const std::string& path);

drogon::HttpResponsePtr unauthorizedResponse();

class AuthFilter : public drogon::HttpFilter<AuthFilter, false> {
public:
    void doFilter(const drogon::HttpRequestPtr& req, drogon::FilterCallback&& fcb,
                  drogon::FilterChainCallback&& fccb) override;
};

// Registers the AuthFilter instance (needed because the filter lives in a static library).
void registerAuthFilter();

// Installs default-deny for /api/* (see top of file). Call once before app().run().
void installApiAuthGate();
