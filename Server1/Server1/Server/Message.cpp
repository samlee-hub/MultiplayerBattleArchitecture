#include "Message.h"
#include <sstream>

using namespace std;

// 通用结果类
const string MessageTypes::Ok = "OK";
const string MessageTypes::Error = "ERROR";
const string MessageTypes::End = "END";

// 系统类
const string MessageTypes::Ping = "PING";
const string MessageTypes::Pong = "PONG";
const string MessageTypes::Quit = "QUIT";
const string MessageTypes::SyncBind = "SYNC_BIND";

// 账户类
const string MessageTypes::Register = "REGISTER";
const string MessageTypes::Login = "LOGIN";
const string MessageTypes::Logout = "LOGOUT";
const string MessageTypes::Profile = "PROFILE";

// 匹配 / 会话类
const string MessageTypes::Match = "MATCH";
const string MessageTypes::CancelMatch = "CANCEL_MATCH";
const string MessageTypes::SessionCreate = "SESSION_CREATE";
const string MessageTypes::SessionJoin = "SESSION_JOIN";
const string MessageTypes::SessionLeave = "SESSION_LEAVE";
const string MessageTypes::SessionReady = "SESSION_READY";
const string MessageTypes::SessionInfo = "SESSION_INFO";

// 通用游戏类
const string MessageTypes::GameAction = "GAME_ACTION";
const string MessageTypes::GameState = "GAME_STATE";
const string MessageTypes::GameSnapshot = "GAME_SNAPSHOT";
const string MessageTypes::GameEvent = "GAME_EVENT";
const string MessageTypes::GameConfig = "GAME_CONFIG";
const string MessageTypes::GameMode = "GAME_MODE";
const string MessageTypes::GameCommand = "GAME_COMMAND";

// 兼容旧样例指令
const string MessageTypes::Summon = "SUMMON";
const string MessageTypes::State = "STATE";
const string MessageTypes::UEState = "UESTATE";

vector<string> MessageUtil::Split(const string& text, char delim)
{
    vector<string> result;
    string item;
    stringstream ss(text);

    while (getline(ss, item, delim))
    {
        result.push_back(item);
    }

    return result;
}

Message MessageUtil::Parse(const string& text)
{
    Message msg;
    vector<string> parts = Split(text, '|');

    if (parts.empty())
    {
        return msg;
    }

    msg.type = parts[0];

    for (size_t i = 1; i < parts.size(); ++i)
    {
        msg.params.push_back(parts[i]);
    }

    return msg;
}

string MessageUtil::Build(const Message& msg)
{
    string result = msg.type;

    for (size_t i = 0; i < msg.params.size(); ++i)
    {
        result += "|";
        result += msg.params[i];
    }

    return result;
}

Message MessageUtil::Create(const string& type, const vector<string>& params)
{
    Message msg;
    msg.type = type;
    msg.params = params;
    return msg;
}

bool MessageUtil::IsSystemMessage(const string& type)
{
    return type == MessageTypes::Ping ||
        type == MessageTypes::Pong ||
        type == MessageTypes::Quit ||
        type == MessageTypes::SyncBind;
}

bool MessageUtil::IsAccountMessage(const string& type)
{
    return type == MessageTypes::Register ||
        type == MessageTypes::Login ||
        type == MessageTypes::Logout ||
        type == MessageTypes::Profile;
}

bool MessageUtil::IsSessionMessage(const string& type)
{
    return type == MessageTypes::Match ||
        type == MessageTypes::CancelMatch ||
        type == MessageTypes::SessionCreate ||
        type == MessageTypes::SessionJoin ||
        type == MessageTypes::SessionLeave ||
        type == MessageTypes::SessionReady ||
        type == MessageTypes::SessionInfo;
}

bool MessageUtil::IsGameMessage(const string& type)
{
    return type == MessageTypes::GameAction ||
        type == MessageTypes::GameState ||
        type == MessageTypes::GameSnapshot ||
        type == MessageTypes::GameEvent ||
        type == MessageTypes::GameConfig ||
        type == MessageTypes::GameMode ||
        type == MessageTypes::GameCommand;
}

bool MessageUtil::IsLegacyGameMessage(const string& type)
{
    return type == MessageTypes::Summon ||
        type == MessageTypes::State ||
        type == MessageTypes::UEState;
}
