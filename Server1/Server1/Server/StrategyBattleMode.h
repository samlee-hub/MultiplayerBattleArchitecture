#pragma once
#include <string>
#include <vector>
#include "IGameMode.h"
#include "Unit.h"

using namespace std;

class StrategyBattleMode : public IGameMode
{
public:
    StrategyBattleMode();
    ~StrategyBattleMode() override;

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
        int baseHp;
        int maxBaseHp;
        int resource;
        int maxResource;
        double actionCooldown;
        bool connected;
    };

    void InitializePlayers(const vector<SessionPlayerSnapshot>& players);

    int GetEnemyIndex(int playerIndex) const;
    int GetOwnerIndex(int playerIndex) const;
    int GetPlayerIndexFromOwnerIndex(int ownerIndex) const;

    void UpdateResources(double dt);
    void UpdateCooldowns(double dt);
    void UpdateUnits(double dt);
    void RemoveDeadUnits();
    void CheckGameOver();

    Unit* FindEnemyInRange(Unit& unit);
    Unit* FindAllyToHeal(Unit& unit);

    void MoveUnit(Unit& unit, double dt);
    void AttackEnemy(Unit& unit, Unit& enemy);
    void AttackBase(Unit& unit);
    void HealAlly(Unit& unit, Unit& ally);

    string BuildUnitsText(int ownerIndex) const;
    string BuildUEUnitsText() const;

private:
    string m_roomId;
    vector<RuntimePlayer> m_players;
    vector<Unit> m_units;
    int m_nextUnitId;
    double m_resourceTimer;
    double m_battlefieldMin;
    double m_battlefieldMax;
    double m_leftSpawnPos;
    double m_rightSpawnPos;
    double m_leftBasePos;
    double m_rightBasePos;
    bool m_gameOver;
    int m_winnerIndex;
};