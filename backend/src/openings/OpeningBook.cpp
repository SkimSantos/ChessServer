#include "openings/OpeningBook.hpp"

#include <fstream>
#include <iostream>
#include <stdexcept>

OpeningBook OpeningBook::loadTsvFiles(const std::vector<std::string>& paths) {
    OpeningBook book;
    for (const auto& path : paths) {
        std::ifstream in(path);
        if (!in) {
            std::cerr << "OpeningBook: cannot open " << path << "\n";
            continue;
        }
        std::string line;
        int lineNo = 0;
        while (std::getline(in, line)) {
            ++lineNo;
            if (lineNo == 1 || line.empty()) continue;  // header / blank
            if (line.back() == '\r') line.pop_back();
            auto t1 = line.find('\t');
            auto t2 = t1 == std::string::npos ? t1 : line.find('\t', t1 + 1);
            if (t2 == std::string::npos) {
                std::cerr << "OpeningBook: " << path << ":" << lineNo << " malformed line, skipped\n";
                continue;
            }
            std::string name = line.substr(t1 + 1, t2 - t1 - 1);
            std::string pgn = line.substr(t2 + 1);
            try {
                auto game = parseAndReplay("[Event \"book\"]\n\n" + pgn + "\n");  // parser needs a header block
                if (game.plies.empty()) throw std::invalid_argument("no moves");
                for (const auto& ply : game.plies) book.positions_.insert(ply.epdAfter);
                book.names_.emplace(game.plies.back().epdAfter, name);  // first name wins on transposition
            } catch (const std::exception& e) {
                std::cerr << "OpeningBook: " << path << ":" << lineNo << " skipped (" << e.what() << ")\n";
            }
        }
    }
    return book;
}

bool OpeningBook::contains(const std::string& epd) const { return positions_.count(epd) > 0; }

OpeningInfo OpeningBook::identify(const std::vector<Ply>& plies) const {
    const std::string* best = nullptr;
    int exit = static_cast<int>(plies.size()) + 1;
    for (size_t i = 0; i < plies.size(); ++i) {
        if (!contains(plies[i].epdAfter)) {
            exit = static_cast<int>(i) + 1;
            break;
        }
        auto it = names_.find(plies[i].epdAfter);
        if (it != names_.end()) best = &it->second;
    }
    OpeningInfo info{"Unknown", "", exit};
    if (best) {
        auto sep = best->find(": ");
        if (sep == std::string::npos) {
            info.family = *best;
        } else {
            info.family = best->substr(0, sep);
            info.variation = best->substr(sep + 2);
        }
    }
    return info;
}
