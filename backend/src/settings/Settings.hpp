#pragma once

#include <drogon/orm/DbClient.h>

#include <optional>
#include <string>

// Trims and lower-cases; returns nullopt unless the result matches ^[a-z0-9_-]{3,25}$.
std::optional<std::string> normaliseUsername(const std::string& raw);

// The chess.com username stored in settings (already normalised), if any.
std::optional<std::string> currentUsername(const drogon::orm::DbClientPtr& db);

// Stores the normalised username; returns false (nothing stored) when invalid.
bool setUsername(const drogon::orm::DbClientPtr& db, const std::string& raw);
