#pragma once
#include <string>
#include <vector>
#include "Message.h"

using namespace std;

struct SessionPlayerSnapshot
{
    string name;
    int playerIndex;
    bool connected;
};

class IGameMode
{
public:
    virtual ~IGameMode();

    // 模式标识
    virtual string GetModeName() const = 0;

    // 当前模式支持的动作集合
    virtual vector<string> GetSupportedActions() const = 0;

    // 会话初始化
    virtual void Initialize(const string& roomId, const vector<SessionPlayerSnapshot>& players) = 0;

    // 逻辑推进
    virtual void Tick(double dt) = 0;

    // 模式命令处理
    virtual Message HandleCommand(int playerIndex, const string& commandType, const vector<string>& params) = 0;

    // 面向客户端的一般状态
    virtual Message GetState(int playerIndex) const = 0;

    // 面向 UE / 表现层的状态
    virtual Message GetUEState(int playerIndex) const = 0;

    // 面向会话层的模式信息
    virtual Message GetSessionInfo(const string& roomId, const vector<SessionPlayerSnapshot>& players) const = 0;

    // 生命周期状态
    virtual bool IsGameOver() const = 0;
    virtual string GetWinnerName() const = 0;
    virtual string GetResultText(int playerIndex) const = 0;

    // -------- 以下是通用会话架构增强接口 --------
    // 这些接口给承载层与后续扩展使用，默认实现尽量不破坏现有模式类

    // 模式最少玩家数，默认 2
    virtual int GetMinSupportedPlayers() const
    {
        return 2;
    }

    // 模式最多玩家数，默认 2
    virtual int GetMaxSupportedPlayers() const
    {
        return 2;
    }

    // 模式默认匹配人数，默认 2
    virtual int GetDefaultMatchPlayers() const
    {
        return 2;
    }

    // 会话类型，默认 GAME_SESSION
    virtual string GetSessionType() const
    {
        return "GAME_SESSION";
    }

    // 是否允许中途加入，默认不允许
    virtual bool SupportsMidSessionJoin() const
    {
        return false;
    }

    // 是否允许旁观，默认不允许
    virtual bool SupportsSpectator() const
    {
        return false;
    }
};