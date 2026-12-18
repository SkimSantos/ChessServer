#pragma once
#include <drogon/orm/DbClient.h>

// Registers GET /api/games and GET /api/games/{id}.
void registerGamesRoutes(const drogon::orm::DbClientPtr& db);
