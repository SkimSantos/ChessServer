#include <drogon/drogon.h>

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <thread>
#include <iostream>
#include <functional>
#include <vector>

#include "Config.hpp"
#include "analysis/AnalysisWorker.hpp"
#include "auth/AuthController.hpp"
#include "auth/AuthFilter.hpp"
#include "db/ConnString.hpp"
#include "db/Migrations.hpp"
#include "engine/UciEngine.hpp"
#include "games/GamesController.hpp"
#include "import/HttpFetcher.hpp"
#include "import/ImportController.hpp"
#include "import/ImportService.hpp"
#include "insights/InsightsController.hpp"
#include "openings/OpeningBook.hpp"
#include "puzzles/PuzzlesController.hpp"
#include "repertoire/RepertoireController.hpp"
#include "repertoire/RepertoireRepo.hpp"
#include "settings/SettingsController.hpp"
#include "stats/StatsController.hpp"
#include "web/StaticFiles.hpp"

namespace {
constexpr int kEngineHashMb = 64;
// HTTP event-loop threads. Handlers run blocking DB work (e.g. a repertoire reassignment), so one
// slow request must not stall every other request.
constexpr int kIoThreads = 4;
// The bundled lichess TSVs hold ~3,500 openings and many more positions; far fewer means the
// files are missing or truncated and every game would be labelled "Unknown".
constexpr size_t kMinBookPositions = 1000;
// Drogon's default upload dir lives under the (read-only, root-owned) document root.
constexpr const char* kUploadPath = "/tmp/chesstrain-uploads";
}  // namespace

int main() {
    Config config;
    try {
        config = loadConfig([](const char* key) { return std::getenv(key); });
    } catch (const std::exception& e) {
        std::cerr << "Configuration error: " << e.what() << std::endl;
        return 1;
    }

    drogon::orm::DbClientPtr db;
    try {
        // One connection per analysis worker, one for the importer, one per IO thread, one spare.
        db = drogon::orm::DbClient::newPgClient(pgConnString(config), config.analysisWorkers + 1 + kIoThreads + 1);
        runMigrations(db, "/app/sql");
    } catch (const std::exception& e) {
        std::cerr << "Database migration failed: " << e.what() << std::endl;
        return 1;
    }

    std::vector<std::string> tsvPaths;
    for (const char* f : {"a.tsv", "b.tsv", "c.tsv", "d.tsv", "e.tsv"})
        tsvPaths.push_back((std::filesystem::path(config.openingsDir) / f).string());
    static OpeningBook book = OpeningBook::loadTsvFiles(tsvPaths);
    if (book.size() < kMinBookPositions) {
        std::cerr << "Opening book in " << config.openingsDir << " has only " << book.size() << " positions (need "
                  << kMinBookPositions << "); are the opening TSV files present?" << std::endl;
        return 1;
    }
    std::cout << "Opening book: " << book.size() << " positions" << std::endl;
    auto workers = std::make_shared<AnalysisWorker>(
        db,
        [config] {
            return std::unique_ptr<Engine>(
                std::make_unique<UciEngine>(config.stockfishPath, config.engineThreads, kEngineHashMb));
        },
        config.engineDepth, config.analysisWorkers);
    auto repertoireRepo = std::make_shared<RepertoireRepo>(db);
    workers->onAnalyzed = [repertoireRepo](int64_t gameId) {
        try {
            repertoireRepo->assignGame(gameId);
        } catch (const std::exception& e) {
            std::cerr << "repertoire: assigning game " << gameId << " failed: " << e.what() << std::endl;
        }
    };
    auto importService = std::make_shared<ImportService>(
        db, std::make_shared<DrogonHttpFetcher>(), book, [workers] { workers->wake(); },
        [](std::chrono::seconds s) { std::this_thread::sleep_for(s); });

    // Drogon runs the term/int handlers directly in signal context (plain signal()), so callbacks
    // must not lock or allocate.
    // Background components register a non-blocking "request stop" callback here; it runs on
    // SIGINT/SIGTERM before the loops quit, so joins after run() cannot hang on in-flight work.
    static std::vector<std::function<void()>> stopCallbacks;
    stopCallbacks.push_back([importService] { importService->requestStop(); });
    stopCallbacks.push_back([workers] { workers->requestStop(); });
    auto onSignal = [] {
        for (auto& cb : stopCallbacks) cb();
        drogon::app().quit();
    };
    drogon::app().setTermSignalHandler(onSignal);
    drogon::app().setIntSignalHandler(onSignal);

    using namespace std::chrono_literals;
    drogon::app().enableSession(30 * 24h, drogon::Cookie::SameSite::kLax, kSessionCookie, 30 * 24 * 3600);
    registerAuthFilter();
    installApiAuthGate();
    registerAuthRoutes(config.appPassword);
    registerSettingsRoutes(db);
    registerImportRoutes(db, importService);
    scheduleAutoSync(db, importService);
    registerGamesRoutes(db);
    registerInsightsRoutes(db);
    registerStatsRoutes(db);
    registerPuzzlesRoutes(db);
    registerRepertoireRoutes(repertoireRepo);
    registerStaticFiles(config.publicDir);

    drogon::app().registerHandler(
        "/api/health",
        [](const drogon::HttpRequestPtr&, std::function<void(const drogon::HttpResponsePtr&)>&& cb) {
            Json::Value body;
            body["ok"] = true;
            cb(drogon::HttpResponse::newHttpJsonResponse(body));
        },
        {drogon::Get});

    workers->start();
    drogon::app().setThreadNum(kIoThreads).setUploadPath(kUploadPath);
    drogon::app().addListener("0.0.0.0", static_cast<uint16_t>(config.port)).run();
    importService->stop();  // join the import thread after the event loops exit
    workers->stop();        // a game mid-analysis is abandoned at its next engine call and stays pending
    return 0;
}
