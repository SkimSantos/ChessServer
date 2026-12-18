#pragma once
#include <drogon/drogon.h>

#include <memory>

class RepertoireRepo;

// Registers the /api/repertoires routes. Every mutating route calls repo->reassignAll().
void registerRepertoireRoutes(std::shared_ptr<RepertoireRepo> repo);
