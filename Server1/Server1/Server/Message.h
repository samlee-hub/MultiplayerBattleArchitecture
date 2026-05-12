#pragma once
#include <string>
#include <vector>

using namespace std;

struct Message
{
    string type;
    vector<string> params;
};

class MessageTypes
{
public:
    // 通用结果类
    static const string Ok;
    static const string Error;
    static const string End;

    // 系统类
    static const string Ping;
    static const string Pong;
    static const string Quit;
    static const string SyncBind;

    // 账户类
    static const string Register;
    static const string Login;
    static const string Logout;
    static const string Profile;

    // 匹配 / 会话类
    static const string Match;
    static const string CancelMatch;
    static const string SessionCreate;
    static const string SessionJoin;
    static const string SessionLeave;
    static const string SessionReady;
    static const string SessionInfo;

    // 通用游戏类
    static const string GameAction;
    static const string GameState;
    static const string GameSnapshot;
    static const string GameEvent;
    static const string GameConfig;
    static const string GameMode;
    static const string GameCommand;

    // 兼容旧样例指令
    static const string Summon;
    static const string State;
    static const string UEState;
};

class MessageUtil
{
public:
    static Message Parse(const string& text);
    static string Build(const Message& msg);
    static Message Create(const string& type, const vector<string>& params = {});

    static bool IsSystemMessage(const string& type);
    static bool IsAccountMessage(const string& type);
    static bool IsSessionMessage(const string& type);
    static bool IsGameMessage(const string& type);
    static bool IsLegacyGameMessage(const string& type);

private:
    static vector<string> Split(const string& text, char delim);
};
