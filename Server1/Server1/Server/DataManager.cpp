#include "DataManager.h"
#include <cstdlib>

using namespace std;

DataManager::DataManager()
{
    const char* host = getenv("GAME_DB_HOST");
    const char* user = getenv("GAME_DB_USER");
    const char* password = getenv("GAME_DB_PASSWORD");
    const char* database = getenv("GAME_DB_NAME");
    const char* port = getenv("GAME_DB_PORT");

    m_host = host == nullptr ? "127.0.0.1" : host;
    m_user = user == nullptr ? "root" : user;
    m_password = password == nullptr ? "" : password;
    m_database = database == nullptr ? "game_db" : database;
    m_port = port == nullptr ? 3306 : atoi(port);

    if (m_port <= 0)
    {
        m_port = 3306;
    }
}

MYSQL* DataManager::CreateServerConnection()
{
    MYSQL* conn = mysql_init(NULL);
    if (conn == NULL)
    {
        return NULL;
    }

    mysql_set_character_set(conn, "utf8mb4");

    if (mysql_real_connect(
        conn,
        m_host.c_str(),
        m_user.c_str(),
        m_password.c_str(),
        NULL,
        m_port,
        NULL,
        0) == NULL)
    {
        mysql_close(conn);
        return NULL;
    }

    return conn;
}

MYSQL* DataManager::CreateDatabaseConnection()
{
    MYSQL* conn = mysql_init(NULL);
    if (conn == NULL)
    {
        return NULL;
    }

    mysql_set_character_set(conn, "utf8mb4");

    if (mysql_real_connect(
        conn,
        m_host.c_str(),
        m_user.c_str(),
        m_password.c_str(),
        m_database.c_str(),
        m_port,
        NULL,
        0) == NULL)
    {
        mysql_close(conn);
        return NULL;
    }

    return conn;
}

bool DataManager::ExecuteSQL(MYSQL* conn, const string& sql)
{
    if (conn == NULL)
    {
        return false;
    }

    return mysql_query(conn, sql.c_str()) == 0;
}

string DataManager::EscapeString(MYSQL* conn, const string& text)
{
    if (conn == NULL)
    {
        return text;
    }

    char* buffer = new char[text.size() * 2 + 1];
    mysql_real_escape_string(conn, buffer, text.c_str(), (unsigned long)text.size());
    string result = buffer;
    delete[] buffer;
    return result;
}

bool DataManager::InitDatabase()
{
    MYSQL* conn = CreateServerConnection();
    if (conn == NULL)
    {
        return false;
    }

    string createDbSql = "CREATE DATABASE IF NOT EXISTS " + m_database + " DEFAULT CHARACTER SET utf8mb4";
    if (!ExecuteSQL(conn, createDbSql))
    {
        mysql_close(conn);
        return false;
    }

    mysql_close(conn);

    conn = CreateDatabaseConnection();
    if (conn == NULL)
    {
        return false;
    }

    string createUsersSql =
        "CREATE TABLE IF NOT EXISTS users ("
        "id INT PRIMARY KEY AUTO_INCREMENT,"
        "username VARCHAR(50) NOT NULL UNIQUE,"
        "password VARCHAR(100) NOT NULL,"
        "win_count INT NOT NULL DEFAULT 0,"
        "lose_count INT NOT NULL DEFAULT 0,"
        "score INT NOT NULL DEFAULT 1000"
        ") ENGINE=InnoDB DEFAULT CHARSET=utf8mb4";

    string createBattleRecordsSql =
        "CREATE TABLE IF NOT EXISTS battle_records ("
        "id INT PRIMARY KEY AUTO_INCREMENT,"
        "room_id VARCHAR(50) NOT NULL,"
        "player1_name VARCHAR(50) NOT NULL,"
        "player2_name VARCHAR(50) NOT NULL,"
        "winner_name VARCHAR(50) NOT NULL,"
        "result_text VARCHAR(255) NOT NULL,"
        "battle_time DATETIME NOT NULL DEFAULT CURRENT_TIMESTAMP"
        ") ENGINE=InnoDB DEFAULT CHARSET=utf8mb4";

    string createSessionRecordsSql =
        "CREATE TABLE IF NOT EXISTS session_records ("
        "id INT PRIMARY KEY AUTO_INCREMENT,"
        "session_id VARCHAR(50) NOT NULL,"
        "mode_name VARCHAR(100) NOT NULL,"
        "players_text TEXT NOT NULL,"
        "winner_name VARCHAR(100) NOT NULL,"
        "result_text TEXT NOT NULL,"
        "session_type VARCHAR(50) NOT NULL DEFAULT 'GAME_SESSION',"
        "created_at DATETIME NOT NULL DEFAULT CURRENT_TIMESTAMP"
        ") ENGINE=InnoDB DEFAULT CHARSET=utf8mb4";

    bool ok1 = ExecuteSQL(conn, createUsersSql);
    bool ok2 = ExecuteSQL(conn, createBattleRecordsSql);
    bool ok3 = ExecuteSQL(conn, createSessionRecordsSql);

    mysql_close(conn);
    return ok1 && ok2 && ok3;
}

bool DataManager::UserExists(const string& username)
{
    MYSQL* conn = CreateDatabaseConnection();
    if (conn == NULL)
    {
        return false;
    }

    string safeUsername = EscapeString(conn, username);
    string sql = "SELECT id FROM users WHERE username='" + safeUsername + "' LIMIT 1";

    if (mysql_query(conn, sql.c_str()) != 0)
    {
        mysql_close(conn);
        return false;
    }

    MYSQL_RES* res = mysql_store_result(conn);
    bool exists = false;

    if (res != NULL)
    {
        exists = mysql_num_rows(res) > 0;
        mysql_free_result(res);
    }

    mysql_close(conn);
    return exists;
}

bool DataManager::RegisterUser(const string& username, const string& password)
{
    MYSQL* conn = CreateDatabaseConnection();
    if (conn == NULL)
    {
        return false;
    }

    string safeUsername = EscapeString(conn, username);
    string safePassword = EscapeString(conn, password);

    string sql =
        "INSERT INTO users(username, password, win_count, lose_count, score) VALUES("
        "'" + safeUsername + "',"
        "'" + safePassword + "',"
        "0,0,1000)";

    bool ok = ExecuteSQL(conn, sql);
    mysql_close(conn);
    return ok;
}

bool DataManager::VerifyUserLogin(const string& username, const string& password, string& errorText)
{
    MYSQL* conn = CreateDatabaseConnection();
    if (conn == NULL)
    {
        errorText = "DB_CONNECT_FAILED";
        return false;
    }

    string safeUsername = EscapeString(conn, username);
    string sql =
        "SELECT password FROM users WHERE username='" + safeUsername + "' LIMIT 1";

    if (mysql_query(conn, sql.c_str()) != 0)
    {
        mysql_close(conn);
        errorText = "DB_QUERY_FAILED";
        return false;
    }

    MYSQL_RES* res = mysql_store_result(conn);
    if (res == NULL)
    {
        mysql_close(conn);
        errorText = "DB_QUERY_FAILED";
        return false;
    }

    MYSQL_ROW row = mysql_fetch_row(res);
    if (row == NULL)
    {
        mysql_free_result(res);
        mysql_close(conn);
        errorText = "USER_NOT_FOUND";
        return false;
    }

    string dbPassword = row[0] == NULL ? "" : row[0];

    mysql_free_result(res);
    mysql_close(conn);

    if (dbPassword != password)
    {
        errorText = "PASSWORD_ERROR";
        return false;
    }

    return true;
}

bool DataManager::GetUserProfile(const string& username, UserData& outUser)
{
    MYSQL* conn = CreateDatabaseConnection();
    if (conn == NULL)
    {
        return false;
    }

    string safeUsername = EscapeString(conn, username);
    string sql =
        "SELECT username, password, win_count, lose_count, score "
        "FROM users WHERE username='" + safeUsername + "' LIMIT 1";

    if (mysql_query(conn, sql.c_str()) != 0)
    {
        mysql_close(conn);
        return false;
    }

    MYSQL_RES* res = mysql_store_result(conn);
    if (res == NULL)
    {
        mysql_close(conn);
        return false;
    }

    MYSQL_ROW row = mysql_fetch_row(res);
    if (row == NULL)
    {
        mysql_free_result(res);
        mysql_close(conn);
        return false;
    }

    outUser.username = row[0] == NULL ? "" : row[0];
    outUser.password = row[1] == NULL ? "" : row[1];
    outUser.winCount = row[2] == NULL ? 0 : atoi(row[2]);
    outUser.loseCount = row[3] == NULL ? 0 : atoi(row[3]);
    outUser.score = row[4] == NULL ? 0 : atoi(row[4]);

    mysql_free_result(res);
    mysql_close(conn);
    return true;
}

bool DataManager::GetUserScore(const string& username, int& outScore)
{
    MYSQL* conn = CreateDatabaseConnection();
    if (conn == NULL)
    {
        return false;
    }

    string safeUsername = EscapeString(conn, username);
    string sql =
        "SELECT score FROM users WHERE username='" + safeUsername + "' LIMIT 1";

    if (mysql_query(conn, sql.c_str()) != 0)
    {
        mysql_close(conn);
        return false;
    }

    MYSQL_RES* res = mysql_store_result(conn);
    if (res == NULL)
    {
        mysql_close(conn);
        return false;
    }

    MYSQL_ROW row = mysql_fetch_row(res);
    if (row == NULL)
    {
        mysql_free_result(res);
        mysql_close(conn);
        return false;
    }

    outScore = row[0] == NULL ? 0 : atoi(row[0]);

    mysql_free_result(res);
    mysql_close(conn);
    return true;
}

bool DataManager::UpdateBattleResult(const string& player1Name,
    const string& player2Name,
    const string& winnerName)
{
    MYSQL* conn = CreateDatabaseConnection();
    if (conn == NULL)
    {
        return false;
    }

    string p1 = EscapeString(conn, player1Name);
    string p2 = EscapeString(conn, player2Name);
    string winner = EscapeString(conn, winnerName);

    if (winnerName.empty() || winnerName == "DRAW")
    {
        mysql_close(conn);
        return true;
    }

    string loser;
    if (winnerName == player1Name)
    {
        loser = p2;
    }
    else if (winnerName == player2Name)
    {
        loser = p1;
    }
    else
    {
        mysql_close(conn);
        return false;
    }

    if (!ExecuteSQL(conn, "START TRANSACTION"))
    {
        mysql_close(conn);
        return false;
    }

    string winSql =
        "UPDATE users SET "
        "win_count = win_count + 1, "
        "score = score + 30 "
        "WHERE username='" + winner + "'";

    string loseSql =
        "UPDATE users SET "
        "lose_count = lose_count + 1, "
        "score = GREATEST(score - 10, 0) "
        "WHERE username='" + loser + "'";

    bool ok1 = ExecuteSQL(conn, winSql);
    bool ok2 = ExecuteSQL(conn, loseSql);

    if (ok1 && ok2)
    {
        ExecuteSQL(conn, "COMMIT");
        mysql_close(conn);
        return true;
    }

    ExecuteSQL(conn, "ROLLBACK");
    mysql_close(conn);
    return false;
}

bool DataManager::InsertBattleRecord(const string& roomId,
    const string& player1Name,
    const string& player2Name,
    const string& winnerName,
    const string& resultText)
{
    MYSQL* conn = CreateDatabaseConnection();
    if (conn == NULL)
    {
        return false;
    }

    string room = EscapeString(conn, roomId);
    string p1 = EscapeString(conn, player1Name);
    string p2 = EscapeString(conn, player2Name);
    string winner = EscapeString(conn, winnerName);
    string result = EscapeString(conn, resultText);

    string sql =
        "INSERT INTO battle_records("
        "room_id, player1_name, player2_name, winner_name, result_text, battle_time"
        ") VALUES("
        "'" + room + "',"
        "'" + p1 + "',"
        "'" + p2 + "',"
        "'" + winner + "',"
        "'" + result + "',"
        "NOW()"
        ")";

    bool ok = ExecuteSQL(conn, sql);
    mysql_close(conn);

    if (!ok)
    {
        return false;
    }

    SessionRecordData record;
    record.sessionId = roomId;
    record.modeName = "STRATEGY_BATTLE_SAMPLE";
    record.playersText = player1Name + "," + player2Name;
    record.winnerName = winnerName;
    record.resultText = resultText;
    record.sessionType = "BATTLE_ROOM";

    return InsertSessionRecord(record);
}

bool DataManager::InsertSessionRecord(const SessionRecordData& record)
{
    MYSQL* conn = CreateDatabaseConnection();
    if (conn == NULL)
    {
        return false;
    }

    string sessionId = EscapeString(conn, record.sessionId);
    string modeName = EscapeString(conn, record.modeName);
    string playersText = EscapeString(conn, record.playersText);
    string winnerName = EscapeString(conn, record.winnerName);
    string resultText = EscapeString(conn, record.resultText);
    string sessionType = EscapeString(conn, record.sessionType.empty() ? "GAME_SESSION" : record.sessionType);

    string sql =
        "INSERT INTO session_records("
        "session_id, mode_name, players_text, winner_name, result_text, session_type, created_at"
        ") VALUES("
        "'" + sessionId + "',"
        "'" + modeName + "',"
        "'" + playersText + "',"
        "'" + winnerName + "',"
        "'" + resultText + "',"
        "'" + sessionType + "',"
        "NOW()"
        ")";

    bool ok = ExecuteSQL(conn, sql);
    mysql_close(conn);
    return ok;
}
