#pragma once

#include <optional>
#include <string>

enum class Grade { Ok, Inaccuracy, Mistake, Blunder };

std::string toString(Grade grade);

// Converts an engine score to centipawns. A mate score maps to +/-10000 (mate > 0 wins for
// the side to move; mate <= 0 counts as lost). Without any score the result is 0.
int scoreToCp(std::optional<int> cp, std::optional<int> mate);

// Winning chance in percent (0..100) for a side-to-move centipawn score.
double winPercent(int cp);

// Grades a drop in win percentage points.
Grade gradeDrop(double winDrop);
