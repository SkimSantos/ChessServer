#include "analysis/Grading.hpp"

#include <cmath>

namespace {
constexpr double kWinPercentScale = 0.00368208;
constexpr int kMateCp = 10000;
constexpr double kInaccuracyThreshold = 10.0;
constexpr double kMistakeThreshold = 20.0;
constexpr double kBlunderThreshold = 30.0;
}  // namespace

std::string toString(Grade grade) {
    switch (grade) {
        case Grade::Ok:
            return "ok";
        case Grade::Inaccuracy:
            return "inaccuracy";
        case Grade::Mistake:
            return "mistake";
        case Grade::Blunder:
            return "blunder";
    }
    return "ok";
}

int scoreToCp(std::optional<int> cp, std::optional<int> mate) {
    if (mate) return *mate > 0 ? kMateCp : -kMateCp;
    if (cp) return *cp;
    return 0;
}

double winPercent(int cp) {
    return 50.0 + 50.0 * (2.0 / (1.0 + std::exp(-kWinPercentScale * cp)) - 1.0);
}

Grade gradeDrop(double winDrop) {
    if (winDrop >= kBlunderThreshold) return Grade::Blunder;
    if (winDrop >= kMistakeThreshold) return Grade::Mistake;
    if (winDrop >= kInaccuracyThreshold) return Grade::Inaccuracy;
    return Grade::Ok;
}
