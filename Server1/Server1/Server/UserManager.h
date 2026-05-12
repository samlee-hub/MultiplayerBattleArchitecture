#pragma once
#include <string>
#include <set>
#include <mutex>
#include <vector>
#include "Message.h"
#include "DataManager.h"

using namespace std;

class UserManager
{
public:
    UserManager();
    ~UserManager();

    Message RegisterUser(const string& username, const string& password);
    Message LoginUser(const string& username, const string& password);
    void LogoutUser(const string& username);

    Message GetUserProfile(const string& username);
    bool IsOnline(const string& username) const;
    bool GetUserScore(const string& username, int& outScore);

    // 兼容当前双人对局结果更新接口
    bool UpdateBattleResult(const string& player1Name, const string& player2Name, const string& winnerName);

    // 为后续更通用结果管理预留的统一入口
    bool UpdateSessionResult(const vector<string>& participants, const string& winnerName);

private:
    mutable mutex m_mutex;
    set<string> m_onlineUsers;
    DataManager m_dataManager;
};