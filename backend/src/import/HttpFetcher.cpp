#include "import/HttpFetcher.hpp"

#include <drogon/drogon.h>

DrogonHttpFetcher::DrogonHttpFetcher() { loopThread_.run(); }

FetchResult DrogonHttpFetcher::get(const std::string& url) {
    auto schemeEnd = url.find("://");
    if (schemeEnd == std::string::npos) return {0, ""};
    auto pathStart = url.find('/', schemeEnd + 3);
    std::string origin = url.substr(0, pathStart);
    std::string path = pathStart == std::string::npos ? "/" : url.substr(pathStart);

    auto client = drogon::HttpClient::newHttpClient(origin, loopThread_.getLoop());
    client->enableCookies(false);
    auto req = drogon::HttpRequest::newHttpRequest();
    req->setMethod(drogon::Get);
    req->setPath(path);
    req->addHeader("User-Agent", "chessTrain/1.0");
    req->addHeader("Accept", "application/json");
    struct State {
        bool done = false;
        FetchResult r{0, ""};
    };
    auto state = std::make_shared<State>();
    if (cancelled_) return {0, ""};
    // Async send + wait so cancel() can abandon a request without waiting for its timeout.
    client->sendRequest(
        req,
        [this, state, client](drogon::ReqResult result, const drogon::HttpResponsePtr& resp) {
            std::lock_guard<std::mutex> lk(mu_);
            if (result == drogon::ReqResult::Ok && resp)
                state->r = {static_cast<int>(resp->statusCode()), std::string(resp->body())};
            state->done = true;
            cv_.notify_all();
        },
        30.0);
    std::unique_lock<std::mutex> lk(mu_);
    // Slices, because cancel() cannot notify (it runs in signal context).
    while (!state->done && !cancelled_) cv_.wait_for(lk, std::chrono::milliseconds(100));
    if (!state->done) return {0, ""};
    return state->r;
}

void DrogonHttpFetcher::cancel() {
    cancelled_ = true;
}
