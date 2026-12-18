#pragma once

#include <drogon/HttpResponse.h>

#include <filesystem>
#include <string>

// True when a GET for `urlPath` should be answered with index.html (SPA client-side route):
// not under /api/, not "/", and no regular file of that name inside `publicDir`.
bool shouldServeIndex(const std::filesystem::path& publicDir, const std::string& urlPath);

// `publicDir`/index.html with Cache-Control: no-cache, so a redeploy's new asset names are picked up.
drogon::HttpResponsePtr indexResponse(const std::string& publicDir);

// Serves `publicDir` as the document root; unknown non-/api GETs get index.html.
// /api/* misses are left to the router (JSON 404/401 as before).
void registerStaticFiles(const std::string& publicDir);
