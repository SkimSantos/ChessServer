#pragma once

#include <string>

#include "Config.hpp"

// libpq key=value connection string; values are single-quoted with \' and \\ escaped.
std::string pgConnString(const Config& config);
