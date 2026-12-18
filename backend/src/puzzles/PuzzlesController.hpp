#pragma once
#include <drogon/drogon.h>

// Registers GET /api/puzzles and POST /api/puzzles/{gameId}/{ply}/attempt.
void registerPuzzlesRoutes(const drogon::orm::DbClientPtr& db);
