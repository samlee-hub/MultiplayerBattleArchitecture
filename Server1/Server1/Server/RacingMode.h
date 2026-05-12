#pragma once
#include <string>
#include <vector>
#include "IGameMode.h"

using namespace std;

class RacingMode : public IGameMode
{
public:
    RacingMode();
    ~RacingMode() override;

    string GetModeName() const override;
    vector<string> GetSupportedActions() const override;

    void Initialize(const string& roomId, const vector<SessionPlayerSnapshot>& players) override;
    void Tick(double dt) override;

    Message HandleCommand(int playerIndex, const string& commandType, const vector<string>& params) override;
    Message GetState(int playerIndex) const override;
    Message GetUEState(int playerIndex) const override;
    Message GetSessionInfo(const string& roomId, const vector<SessionPlayerSnapshot>& players) const override;

    bool IsGameOver() const override;
    string GetWinnerName() const override;
    string GetResultText(int playerIndex) const override;

    // 通用会话能力声明
    int GetMinSupportedPlayers() const override;
    int GetMaxSupportedPlayers() const override;
    int GetDefaultMatchPlayers() const override;
    string GetSessionType() const override;
    bool SupportsMidSessionJoin() const override;
    bool SupportsSpectator() const override;

private:
    struct RuntimePlayer
    {
        string name;
        double progress;
        double boostCooldown;
        bool connected;
    };

    void InitializePlayers(const vector<SessionPlayerSnapshot>& players);
    void UpdateCooldowns(double dt);
    void UpdateMovement(double dt);
    void CheckGameOver();

    string BuildOtherParticipantsText(int selfIndex) const;
    string BuildOtherCooldownsText(int selfIndex) const;
    int FindLeadingPlayerIndex() const;

private:
    string m_roomId;
    vector<RuntimePlayer> m_players;
    bool m_gameOver;
    int m_winnerIndex;
    double m_finishDistance;
    double m_passiveSpeed;
    double m_boostDistance;
    double m_boostCooldownSeconds;
};