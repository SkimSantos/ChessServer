#include "chess/Pgn.hpp"

#include <chess.hpp>
#include <regex>
#include <sstream>
#include <stdexcept>

std::string epdOf(const std::string& fen) {
    std::istringstream in(fen);
    std::string field, out;
    for (int i = 0; i < 4 && (in >> field); ++i) {
        if (i) out += ' ';
        out += field;
    }
    return out;
}

namespace {

std::optional<int> parseClock(std::string_view comment) {
    static const std::regex re(R"(\[%clk\s+(\d+):(\d+):(\d+)(?:\.(\d+))?\])");
    std::string s(comment);
    std::smatch m;
    if (!std::regex_search(s, m, re)) return std::nullopt;
    long ms = (std::stol(m[1]) * 3600 + std::stol(m[2]) * 60 + std::stol(m[3])) * 1000;
    if (m[4].matched) {
        std::string frac = m[4].str().substr(0, 3);
        while (frac.size() < 3) frac += '0';
        ms += std::stol(frac);
    }
    return static_cast<int>(ms);
}

class Collector : public chess::pgn::Visitor {
   public:
    ParsedGame game;
    chess::Board board;

    void startPgn() override { board = chess::Board(); }
    void header(std::string_view key, std::string_view value) override {
        game.headers[std::string(key)] = std::string(value);
    }
    void startMoves() override {}
    void move(std::string_view san, std::string_view comment) override {
        if (depth_ > 0) return;
        Ply ply;
        ply.san = std::string(san);
        ply.fenBefore = board.getFen();
        ply.epdBefore = epdOf(ply.fenBefore);
        chess::Move m = chess::Move::NO_MOVE;
        try {
            m = chess::uci::parseSan(board, san);
        } catch (const std::exception&) {
            m = chess::Move::NO_MOVE;
        }
        if (m == chess::Move::NO_MOVE) throw std::invalid_argument("illegal move: " + ply.san);
        ply.uci = chess::uci::moveToUci(m, false);
        board.makeMove(m);
        ply.epdAfter = epdOf(board.getFen());
        ply.clockMs = parseClock(comment);
        game.plies.push_back(std::move(ply));
    }
    void startVariation() override { ++depth_; }
    void endVariation() override { --depth_; }
    void endPgn() override { game.finalFen = board.getFen(); }

   private:
    int depth_ = 0;
};

class OpeningCollector : public chess::pgn::Visitor {
   public:
    explicit OpeningCollector(size_t maxPlies) : maxPlies_(maxPlies) {}
    OpeningReplay out;

    void startPgn() override {}
    void header(std::string_view, std::string_view) override {}
    void startMoves() override {}
    void move(std::string_view san, std::string_view) override {
        if (depth_ > 0) return;
        if (out.plies.size() >= maxPlies_) {
            out.truncated = true;
            skipPgn(true);  // the parser stops calling us for the rest of the game
            return;
        }
        Ply ply;
        ply.san = std::string(san);
        ply.epdBefore = epdOf(board_.getFen());
        chess::Move m = chess::Move::NO_MOVE;
        try {
            m = chess::uci::parseSan(board_, san);
        } catch (const std::exception&) {
            m = chess::Move::NO_MOVE;
        }
        if (m == chess::Move::NO_MOVE) throw std::invalid_argument("illegal move: " + ply.san);
        ply.uci = chess::uci::moveToUci(m, false);
        board_.makeMove(m);
        out.plies.push_back(std::move(ply));
    }
    void startVariation() override { ++depth_; }
    void endVariation() override { --depth_; }
    void endPgn() override {}

   private:
    size_t maxPlies_;
    chess::Board board_;
    int depth_ = 0;
};

}  // namespace

OpeningReplay replayOpening(const std::string& pgn, size_t maxPlies) {
    std::istringstream in(pgn);
    chess::pgn::StreamParser parser(in);
    OpeningCollector c(maxPlies);
    parser.readNextGame(c);
    return std::move(c.out);
}

ParsedGame parseAndReplay(const std::string& pgn) {
    std::istringstream in(pgn);
    chess::pgn::StreamParser parser(in);
    Collector c;
    parser.readNextGame(c);
    if (c.game.finalFen.empty()) c.game.finalFen = c.board.getFen();
    return std::move(c.game);
}
