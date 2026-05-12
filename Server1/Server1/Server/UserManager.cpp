#include "UserManager.h"

using namespace std;

UserManager::UserManager()
{
}

UserManager::~UserManager()
{
}

Message UserManager::RegisterUser(const string& username, const string& password)
{
    lock_guard<mutex> lock(m_mutex);

    if (username.empty() || password.empty())
    {
        return MessageUtil::Create(MessageTypes::Error, { "PARAM_ERROR" });
    }

    if (m_dataManager.UserExists(username))
    {
        return MessageUtil::Create(MessageTypes::Error, { "USER_EXISTS" });
    }

    if (!m_dataManager.RegisterUser(username, password))
    {
        return MessageUtil::Create(MessageTypes::Error, { "REGISTER_FAILED" });
    }

    return MessageUtil::Create(MessageTypes::Ok, { "REGISTER" });
}

Message UserManager::LoginUser(const string& username, const string& password)
{
    lock_guard<mutex> lock(m_mutex);

    if (username.empty() || password.empty())
    {
        return MessageUtil::Create(MessageTypes::Error, { "PARAM_ERROR" });
    }

    if (m_onlineUsers.find(username) != m_onlineUsers.end())
    {
        return MessageUtil::Create(MessageTypes::Error, { "USER_ONLINE" });
    }

    string errorText;
    if (!m_dataManager.VerifyUserLogin(username, password, errorText))
    {
        if (errorText.empty())
        {
            errorText = "LOGIN_FAILED";
        }

        return MessageUtil::Create(MessageTypes::Error, { errorText });
    }

    m_onlineUsers.insert(username);
    return MessageUtil::Create(MessageTypes::Ok, { "LOGIN" });
}

void UserManager::LogoutUser(const string& username)
{
    lock_guard<mutex> lock(m_mutex);

    auto it = m_onlineUsers.find(username);
    if (it != m_onlineUsers.end())
    {
        m_onlineUsers.erase(it);
    }
}

Message UserManager::GetUserProfile(const string& username)
{
    lock_guard<mutex> lock(m_mutex);

    UserData userData;
    if (!m_dataManager.GetUserProfile(username, userData))
    {
        return MessageUtil::Create(MessageTypes::Error, { "USER_NOT_FOUND" });
    }

    return MessageUtil::Create(
        MessageTypes::Profile,
        {
            userData.username,
            to_string(userData.score),
            to_string(userData.winCount),
            to_string(userData.loseCount)
        }
    );
}

bool UserManager::IsOnline(const string& username) const
{
    lock_guard<mutex> lock(m_mutex);
    return m_onlineUsers.find(username) != m_onlineUsers.end();
}

bool UserManager::GetUserScore(const string& username, int& outScore)
{
    lock_guard<mutex> lock(m_mutex);

    UserData userData;
    if (!m_dataManager.GetUserProfile(username, userData))
    {
        return false;
    }

    outScore = userData.score;
    return true;
}

bool UserManager::UpdateBattleResult(const string& player1Name, const string& player2Name, const string& winnerName)
{
    lock_guard<mutex> lock(m_mutex);

    if (player1Name.empty() || player2Name.empty())
    {
        return false;
    }

    return m_dataManager.UpdateBattleResult(player1Name, player2Name, winnerName);
}

bool UserManager::UpdateSessionResult(const vector<string>& participants, const string& winnerName)
{
    lock_guard<mutex> lock(m_mutex);

    if (participants.size() == 2)
    {
        return m_dataManager.UpdateBattleResult(participants[0], participants[1], winnerName);
    }

    return true;
}