# Auto-generated Repertoires Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task.

**Goal:** Generate repertoires from analysed games (most-played moves, best move at first misplay).
**Architecture:** Pure `generateTree()` in `repertoire/RepertoireGenerator.*`; `RepertoireRepo::generate()` loads moves, builds trees, saves them in one transaction and reassigns; one POST route; a panel on the Repertoires page.
**Tech Stack:** C++20, Drogon, chess.hpp, GTest; React + vitest.
**Spec:** `.claude/helm/superpowers/specs/2026-12-19-auto-repertoire-design.md`

## Global Constraints
- minGames = 2, maxPlies = 20; thresholds: mistake = {mistake, blunder}, inaccuracy = {inaccuracy, mistake, blunder}.
- Names: `Auto: White`, `Auto: Black`, `Auto: <family> (White|Black)`.
- Only rows with `generated = true` are ever deleted by generation.

## Review Focus
- Two games that diverge at the user's move: the most-played move is kept even with 1 game, and the line ends after it.
- `best_uci` null or illegal: the line ends before that ply, with no crash.
- Games shorter than the cap (they end early): they drop out without crashing.
- A hand-made repertoire named `Auto: White` survives regeneration.
- No username configured: 400 and nothing written.

---

### Task 1: Pure generator
**Files:** Create `backend/src/repertoire/RepertoireGenerator.{hpp,cpp}`, `backend/tests/RepertoireGeneratorTest.cpp`
**Produces:**
```cpp
enum class Threshold { Mistake, Inaccuracy };
struct GenPly { std::string uci; std::string grade; std::string bestUci; };  // grade "" if null
struct GenGame { int64_t endTime; std::vector<GenPly> plies; };            // plies from ply 1
struct GenNode { int parent; std::string uci, san, epdBefore, fenAfter; bool isUserMove, isMain; }; // parent -1 = root; parents precede children
std::vector<GenNode> generateTree(const std::vector<GenGame>&, char color, Threshold);
```
Tests: most-frequent user move; tie → most recent game, then lowest uci; misplay → best move inserted, line ends; inaccuracy threshold respected for both settings; opponent reply seen once is cut; stops at ply 20; null/illegal best_uci ends the line before that ply.

### Task 2: Migration, repo, route
**Files:** Create `backend/sql/002_generated.sql`; modify `RepertoireRepo.{hpp,cpp}`, `RepertoireController.cpp`, `backend/tests/RepertoireRepoTest.cpp`
**Produces:** `RepertoireInfo::generated` (bool, default false); `struct GenerateResult { std::vector<std::pair<RepertoireInfo,int>> created; int pendingGames; }; GenerateResult RepertoireRepo::generate(bool byFamily, Threshold);` (throws `std::invalid_argument` with no username). Route `POST /api/repertoires/generate`.
Tests: generate by colour creates `Auto: White` with the expected main line; regenerating replaces it (same name, one row); a hand-made `Auto: White` stays; family mode names; pendingGames count.

### Task 3: UI panel
**Files:** modify `frontend/src/pages/Repertoires.jsx`, `frontend/src/styles/repertoire.css`
A Generate card (mode select, misplay select, button) and an "auto" tag in the list. Verify with `npm test` and `npm run build`.
