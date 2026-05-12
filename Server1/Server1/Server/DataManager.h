#pragma once
#include <string>
#include <vector>
#include <mysql.h>

#pragma comment(lib, "libmysql.lib")

using namespace std;

struct UserData
{
    string username;
    string password;
    int winCount;
    int loseCount;
    int score;
};

struct SessionRecordData
{
    string sessionId;
    string modeName;
    string playersText;
    string winnerName;
    string resultText;
    string sessionType;
};

class DataManager
{
public:
    DataManager();

    bool InitDatabase();

    bool UserExists(const string& username);

    bool RegisterUser(const string& username, const string& password);

    bool VerifyUserLogin(const string& username, const string& password, string& errorText);

    bool GetUserProfile(const string& username, UserData& outUser);

    bool GetUserScore(const string& username, int& outScore);

    bool UpdateBattleResult(const string& player1Name,
        const string& player2Name,
        const string& winnerName);

    bool InsertBattleRecord(const string& roomId,
        const string& player1Name,
        const string& player2Name,
        const string& winnerName,
        const string& resultText);

    bool InsertSessionRecord(const SessionRecordData& record);

private:
    MYSQL* CreateServerConnection();
    MYSQL* CreateDatabaseConnection();
    bool ExecuteSQL(MYSQL* conn, const string& sql);
    string EscapeString(MYSQL* conn, const string& text);

private:
    string m_host;
    string m_user;
    string m_password;
    string m_database;
    unsigned int m_port;
};