#include <gtest/gtest.h>

#include "TestDb.hpp"
#include "db/Migrations.hpp"

#ifndef MIGRATIONS_DIR
#define MIGRATIONS_DIR "sql"
#endif

TEST(Migrations, CreatesTables) {
    auto db = testDb();
    if (!db) GTEST_SKIP() << "TEST_DATABASE_URL not set";
    runMigrations(db, MIGRATIONS_DIR);
    auto r = db->execSqlSync(
        "select count(*) from information_schema.tables where table_schema='public' and table_name in "
        "('games','moves','repertoires','rep_nodes','drill_state','puzzle_attempts','settings','import_months')");
    EXPECT_EQ(r[0][0].as<int>(), 8);
}

TEST(Migrations, Idempotent) {
    auto db = testDb();
    if (!db) GTEST_SKIP() << "TEST_DATABASE_URL not set";
    runMigrations(db, MIGRATIONS_DIR);
    EXPECT_NO_THROW(runMigrations(db, MIGRATIONS_DIR));
    auto r = db->execSqlSync("select count(*) from schema_migrations");
    EXPECT_EQ(r[0][0].as<int>(), 3);  // one row per sql/NNN_*.sql file
}

TEST(Migrations, CascadesOnRepertoireDelete) {
    auto db = testDb();
    if (!db) GTEST_SKIP() << "TEST_DATABASE_URL not set";
    runMigrations(db, MIGRATIONS_DIR);
    db->execSqlSync("insert into repertoires(id,name,color) values (1,'r','w')");
    db->execSqlSync(
        "insert into rep_nodes(id,repertoire_id,parent_id,epd_before,san,uci,is_user_move,is_main,fen_after) "
        "values (1,1,null,'e','e4','e2e4',true,true,'f'),(2,1,1,'e','e5','e7e5',false,true,'f')");
    db->execSqlSync("insert into drill_state(node_id,box,due_at,attempts,failures) values (1,0,now(),0,0)");
    db->execSqlSync("delete from repertoires where id=1");
    EXPECT_EQ(db->execSqlSync("select count(*) from rep_nodes")[0][0].as<int>(), 0);
    EXPECT_EQ(db->execSqlSync("select count(*) from drill_state")[0][0].as<int>(), 0);
}
