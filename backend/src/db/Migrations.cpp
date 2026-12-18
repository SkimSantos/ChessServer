#include "db/Migrations.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <vector>

namespace {
std::string stripComments(const std::string& sql) {
    std::istringstream in(sql);
    std::string line, out;
    while (std::getline(in, line)) {
        auto pos = line.find("--");
        if (pos != std::string::npos) line.erase(pos);
        out += line + "\n";
    }
    return out;
}

std::vector<std::string> splitStatements(const std::string& sql) {
    std::vector<std::string> out;
    std::istringstream in(stripComments(sql));
    std::string stmt;
    while (std::getline(in, stmt, ';')) {
        auto b = stmt.find_first_not_of(" \t\r\n");
        if (b == std::string::npos) continue;
        out.push_back(stmt.substr(b));
    }
    return out;
}
}  // namespace

void runMigrations(const drogon::orm::DbClientPtr& db, const std::string& sqlDir) {
    db->execSqlSync(
        "create table if not exists schema_migrations("
        "name text primary key, applied_at timestamptz not null default now())");

    std::vector<std::filesystem::path> files;
    for (const auto& e : std::filesystem::directory_iterator(sqlDir)) {
        if (e.is_regular_file() && e.path().extension() == ".sql") files.push_back(e.path());
    }
    std::sort(files.begin(), files.end());

    for (const auto& path : files) {
        const std::string name = path.filename().string();
        if (!db->execSqlSync("select 1 from schema_migrations where name=$1", name).empty()) continue;

        std::ifstream f(path);
        if (!f) throw std::runtime_error("cannot read migration " + name);
        std::stringstream buf;
        buf << f.rdbuf();

        auto tx = db->newTransaction();
        try {
            for (const auto& stmt : splitStatements(buf.str())) tx->execSqlSync(stmt);
            tx->execSqlSync("insert into schema_migrations(name) values ($1)", name);
        } catch (const std::exception& e) {
            tx->rollback();
            throw std::runtime_error("migration " + name + " failed: " + e.what());
        }
    }
}
