#include "web/StaticFiles.hpp"

#include <drogon/drogon.h>

#include <algorithm>
#include <cctype>

namespace fs = std::filesystem;

bool shouldServeIndex(const fs::path& publicDir, const std::string& urlPath) {
    std::string p = urlPath;
    std::transform(p.begin(), p.end(), p.begin(), [](unsigned char c) { return std::tolower(c); });
    if (p == "/api" || p.rfind("/api/", 0) == 0) return false;
    if (p.empty() || p == "/") return false;  // the home page is index.html already

    std::error_code ec;
    const fs::path root = fs::weakly_canonical(publicDir, ec);
    if (ec) return true;
    const fs::path file = fs::weakly_canonical(root / fs::path(urlPath).relative_path(), ec);
    if (ec) return true;
    // A path escaping the root (..) is never a file we serve.
    auto [rootEnd, fileIt] = std::mismatch(root.begin(), root.end(), file.begin(), file.end());
    if (rootEnd != root.end()) return true;
    return !fs::is_regular_file(file, ec);
}

drogon::HttpResponsePtr indexResponse(const std::string& publicDir) {
    auto resp = drogon::HttpResponse::newFileResponse(publicDir + "/index.html");
    resp->addHeader("Cache-Control", "no-cache");
    return resp;
}

void registerStaticFiles(const std::string& publicDir) {
    drogon::app().setDocumentRoot(publicDir);
    // Drogon's default allow-list plus wasm (the in-browser Stockfish engine).
    drogon::app().setFileTypes({"html", "js", "css", "xml", "xsl", "txt", "svg", "ttf", "otf", "woff2", "woff",
                                "eot", "png", "jpg", "jpeg", "gif", "bmp", "ico", "icns", "wasm"});
    drogon::app().registerPreRoutingAdvice([publicDir](const drogon::HttpRequestPtr& req,
                                                       drogon::AdviceCallback&& cb,
                                                       drogon::AdviceChainCallback&& chain) {
        if (req->method() == drogon::Get &&
            (req->path() == "/" || req->path() == "/index.html" || shouldServeIndex(publicDir, req->path()))) {
            cb(indexResponse(publicDir));
        } else {
            chain();
        }
    });
}
