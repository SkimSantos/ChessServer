#pragma once

#include <drogon/orm/DbClient.h>

#include <string>

// Applies `NNN_*.sql` files from `sqlDir` in name order, each inside its own
// transaction, recording applied names in schema_migrations. Idempotent.
// Statements are split on ';' (migration files must not contain ';' inside literals).
void runMigrations(const drogon::orm::DbClientPtr& db, const std::string& sqlDir);
