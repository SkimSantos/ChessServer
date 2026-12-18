#pragma once

#include <string>

// Registers POST /api/login, POST /api/logout, GET /api/session.
void registerAuthRoutes(const std::string& appPassword);
