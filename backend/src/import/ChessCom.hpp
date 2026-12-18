#pragma once
#include <json/json.h>

#include <chrono>
#include <string>
#include <vector>

// Keeps archive URLs (".../games/YYYY/MM") within the current month and the 11 before it.
std::vector<std::string> archivesInWindow(const std::vector<std::string>& archiveUrls,
                                          std::chrono::sys_days today);

struct ChessComGame {
    std::string url, pgn, timeClass;
    char userColor;  // 'w' | 'b'
    char result;     // 'W' | 'D' | 'L'
    std::string white, black;
    int whiteElo, blackElo;
    std::chrono::sys_seconds endTime;
};

// Standard-chess games of `username` (case-insensitive) ended within 365 days before `now`.
std::vector<ChessComGame> parseMonth(const Json::Value& month, const std::string& username,
                                     std::chrono::sys_seconds now);

// "win" -> 'W'; agreed, repetition, stalemate, insufficient, 50move, timevsinsufficient -> 'D'; else 'L'.
char resultFor(const std::string& chessComResultCode);
