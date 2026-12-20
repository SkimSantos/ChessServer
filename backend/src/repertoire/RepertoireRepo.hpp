#pragma once

#include <drogon/orm/DbClient.h>

#include <chrono>
#include <cstdint>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

#include "repertoire/Mistakes.hpp"
#include "repertoire/Repertoire.hpp"
#include "repertoire/RepertoireGenerator.hpp"

struct RepertoireInfo {
    int id;
    std::string name;
    char color;
    bool generated = false;  // made by generate(); regeneration may replace it
};

struct CheckGame {
    int64_t gameId;
    std::string url, endTime;  // endTime ISO-8601 UTC
    Deviation deviation;
};

struct CheckSummary {
    int userDeviations = 0, opponentNew = 0;
    struct Common {
        int ply;
        std::string family;
        int count;
    };
    std::optional<Common> mostCommon;
};

// Thrown when a repertoire or node id does not exist.
struct NotFound : std::runtime_error {
    using std::runtime_error::runtime_error;
};

// Holds a mutex serialising repertoire mutations and a bounded cache of replayed game openings;
// safe to call from several threads (analysis workers call assignGame concurrently).
class RepertoireRepo {
   public:
    explicit RepertoireRepo(drogon::orm::DbClientPtr);

    // Held by controllers across a mutation and its following reassignAll(): without it, a
    // concurrent mutation could compute assignments from a stale tree and commit them last.
    [[nodiscard]] std::unique_lock<std::recursive_mutex> lockMutations() {
        return std::unique_lock<std::recursive_mutex>(writeMu_);
    }

    std::vector<Repertoire> all(std::optional<char> color = std::nullopt);
    Repertoire load(int repertoireId);  // one repertoire with its nodes; throws NotFound
    std::vector<RepertoireInfo> list();
    RepertoireInfo create(const std::string& name, char color);
    std::optional<RepertoireInfo> info(int repertoireId);
    void deleteRepertoire(int repertoireId);  // throws NotFound

    struct AddResult {
        RepNode node;
        std::optional<std::string> warning;
    };
    // Throws std::invalid_argument if illegal, NotFound for an unknown repertoire or parent.
    AddResult addMove(int repertoireId, std::optional<int64_t> parentId, const std::string& uci);
    void deleteNode(int repertoireId, int64_t nodeId);  // cascades subtree, promotes a sibling if main; throws NotFound
    void setMain(int repertoireId, int64_t nodeId);     // unsets siblings; throws NotFound, invalid_argument

    // Drill state per node id (only nodes that have one).
    std::map<int64_t, DrillState> drillStates(int repertoireId);
    std::vector<RepNode> nextLine(int repertoireId);
    // Throws NotFound for an unknown node, std::invalid_argument for a non-user move.
    void answer(int repertoireId, int64_t nodeId, bool correct);

    // Pending mistakes-drill items of the repertoire (see Mistakes.hpp); throws NotFound.
    std::vector<MistakeItem> mistakes(int repertoireId);
    // Updates the streak of (epd, answerUci); an unknown item counts as 0 errors. Throws NotFound.
    void answerMistake(int repertoireId, const std::string& epd, const std::string& answerUci, bool correct);

    struct GenerateResult {
        std::vector<std::pair<RepertoireInfo, int>> created;  // repertoire, node count
        int pendingGames = 0;  // games of the username not yet analysed
    };
    // Builds repertoires from the username's analysed games (see generateTree): one per colour, or
    // one per (opening family, colour) when byFamily. Each replaces the generated repertoire of the
    // same name; hand-made ones are never touched. One transaction, then reassignAll().
    // Throws std::invalid_argument when no username is set.
    GenerateResult generate(bool byFamily, Threshold threshold);

    void assignGame(int64_t gameId);  // sets games.repertoire_id, rep_exit_ply
    void reassignAll();               // all analysed games of the current username, one transaction

    // Games assigned to the repertoire that left it, newest first, plus the summary.
    std::pair<std::vector<CheckGame>, CheckSummary> check(int repertoireId);

   private:
    // Opening plies of a game, replayed from its PGN. Games never change once imported, so the
    // first plies are cached per game id; callers replay the whole game only when a repertoire
    // still matches at the end of a truncated prefix. Throws on an unreadable PGN.
    struct Opening {
        std::vector<Ply> plies;
        bool truncated;
    };
    std::shared_ptr<const Opening> openingOf(int64_t gameId, const std::string& pgn);
    void forgetGamesUnlessFor(const std::string& username);  // drops the cache when the username changes

    drogon::orm::DbClientPtr db_;
    std::mutex cacheMu_;
    std::unordered_map<int64_t, std::shared_ptr<const Opening>> openings_;
    std::string cachedFor_;  // username the cache was filled for
    // Serialises every repertoire mutation, game assignment and drill answer. Recursive so a
    // caller can hold it across "mutate, then reassignAll()" (see lockMutations).
    std::recursive_mutex writeMu_;
};
