#include "StrategyBattleMode.h"
#include <sstream>
#include <cmath>
#include <iomanip>

using namespace std;

StrategyBattleMode::StrategyBattleMode()
{
    m_roomId = "";
    m_nextUnitId = 1;
    m_resourceTimer = 0.0;
    m_battlefieldMin = 0.0;
    m_battlefieldMax = 100.0;
    m_leftSpawnPos = 5.0;
    m_rightSpawnPos = 95.0;
    m_leftBasePos = 0.0;
    m_rightBasePos = 100.0;
    m_gameOver = false;
    m_winnerIndex = -1;
}

StrategyBattleMode::~StrategyBattleMode()
{
}

string StrategyBattleMode::GetModeName() const
{
    return "STRATEGY_BATTLE_SAMPLE";
}

vector<string> StrategyBattleMode::GetSupportedActions() const
{
    vector<string> actions;
    actions.push_back("GAME_ACTION");
    actions.push_back("GAME_STATE");
    actions.push_back("GAME_SNAPSHOT");
    actions.push_back("SESSION_INFO");
    actions.push_back("SUMMON");
    actions.push_back("STATE");
    actions.push_back("UESTATE");
    return actions;
}

int StrategyBattleMode::GetMinSupportedPlayers() const
{
    return 2;
}

int StrategyBattleMode::GetMaxSupportedPlayers() const
{
    return 2;
}

int StrategyBattleMode::GetDefaultMatchPlayers() const
{
    return 2;
}

string StrategyBattleMode::GetSessionType() const
{
    return "GAME_SESSION";
}

bool StrategyBattleMode::SupportsMidSessionJoin() const
{
    return false;
}

bool StrategyBattleMode::SupportsSpectator() const
{
    return false;
}

void StrategyBattleMode::Initialize(const string& roomId, const vector<SessionPlayerSnapshot>& players)
{
    m_roomId = roomId;
    m_units.clear();
    m_nextUnitId = 1;
    m_resourceTimer = 0.0;
    m_gameOver = false;
    m_winnerIndex = -1;
    InitializePlayers(players);
}

void StrategyBattleMode::InitializePlayers(const vector<SessionPlayerSnapshot>& players)
{
    m_players.clear();

    for (size_t i = 0; i < players.size(); ++i)
    {
        RuntimePlayer player;
        player.name = players[i].name;
        player.baseHp = 200;
        player.maxBaseHp = 200;
        player.resource = 5;
        player.maxResource = 10;
        player.actionCooldown = 0.0;
        player.connected = players[i].connected;
        m_players.push_back(player);
    }
}

void StrategyBattleMode::Tick(double dt)
{
    if (m_gameOver)
    {
        return;
    }

    UpdateResources(dt);
    UpdateCooldowns(dt);
    UpdateUnits(dt);
    RemoveDeadUnits();
    CheckGameOver();
}

int StrategyBattleMode::GetEnemyIndex(int playerIndex) const
{
    if (m_players.size() != 2)
    {
        return -1;
    }

    if (playerIndex == 0)
    {
        return 1;
    }

    if (playerIndex == 1)
    {
        return 0;
    }

    return -1;
}

int StrategyBattleMode::GetOwnerIndex(int playerIndex) const
{
    return playerIndex + 1;
}

int StrategyBattleMode::GetPlayerIndexFromOwnerIndex(int ownerIndex) const
{
    return ownerIndex - 1;
}

Message StrategyBattleMode::HandleCommand(int playerIndex, const string& commandType, const vector<string>& params)
{
    if (playerIndex < 0 || playerIndex >= static_cast<int>(m_players.size()))
    {
        return MessageUtil::Create(MessageTypes::Error, { "NOT_IN_ROOM" });
    }

    RuntimePlayer& player = m_players[playerIndex];

    if (commandType == MessageTypes::Summon || commandType == "SPAWN")
    {
        if (params.empty())
        {
            return MessageUtil::Create(MessageTypes::Error, { "PARAM_ERROR" });
        }

        if (m_gameOver)
        {
            int enemyIndex = GetEnemyIndex(playerIndex);
            return MessageUtil::Create(
                MessageTypes::End,
                {
                    GetResultText(playerIndex),
                    GetWinnerName(),
                    to_string(player.baseHp),
                    enemyIndex >= 0 ? to_string(m_players[enemyIndex].baseHp) : "0"
                }
            );
        }

        if (player.actionCooldown > 0.0)
        {
            ostringstream oss;
            oss << fixed << setprecision(1) << player.actionCooldown;
            return MessageUtil::Create(MessageTypes::Error, { "SUMMON_COOLDOWN", oss.str() });
        }

        double spawnPos = playerIndex == 0 ? m_leftSpawnPos : m_rightSpawnPos;
        Unit unit(m_nextUnitId, GetOwnerIndex(playerIndex), params[0], spawnPos);

        if (!unit.IsValid())
        {
            return MessageUtil::Create(MessageTypes::Error, { "INVALID_UNIT" });
        }

        if (player.resource < unit.GetCost())
        {
            return MessageUtil::Create(MessageTypes::Error, { "NOT_ENOUGH_MANA" });
        }

        player.resource -= unit.GetCost();
        player.actionCooldown = 3.0;
        m_units.push_back(unit);
        m_nextUnitId++;

        return MessageUtil::Create(MessageTypes::Ok, { "SUMMON", params[0] });
    }

    if (commandType == MessageTypes::State || commandType == MessageTypes::GameState || commandType == MessageTypes::GameSnapshot)
    {
        return GetState(playerIndex);
    }

    if (commandType == MessageTypes::UEState)
    {
        return GetUEState(playerIndex);
    }

    if (commandType == MessageTypes::SessionInfo)
    {
        vector<SessionPlayerSnapshot> players;
        for (size_t i = 0; i < m_players.size(); ++i)
        {
            SessionPlayerSnapshot snapshot;
            snapshot.name = m_players[i].name;
            snapshot.playerIndex = static_cast<int>(i) + 1;
            snapshot.connected = m_players[i].connected;
            players.push_back(snapshot);
        }

        return GetSessionInfo(m_roomId, players);
    }

    return MessageUtil::Create(MessageTypes::Error, { "UNKNOWN_GAME_COMMAND" });
}

Message StrategyBattleMode::GetState(int playerIndex) const
{
    if (playerIndex < 0 || playerIndex >= static_cast<int>(m_players.size()))
    {
        return MessageUtil::Create(MessageTypes::Error, { "NOT_IN_ROOM" });
    }

    int enemyIndex = GetEnemyIndex(playerIndex);
    if (enemyIndex < 0 || enemyIndex >= static_cast<int>(m_players.size()))
    {
        return MessageUtil::Create(MessageTypes::Error, { "NOT_IN_ROOM" });
    }

    const RuntimePlayer& self = m_players[playerIndex];
    const RuntimePlayer& enemy = m_players[enemyIndex];

    if (m_gameOver)
    {
        return MessageUtil::Create(
            MessageTypes::End,
            {
                GetResultText(playerIndex),
                GetWinnerName(),
                to_string(self.baseHp),
                to_string(enemy.baseHp)
            }
        );
    }

    return MessageUtil::Create(
        MessageTypes::State,
        {
            m_roomId,
            to_string(self.baseHp),
            to_string(enemy.baseHp),
            to_string(self.resource),
            to_string(enemy.resource),
            BuildUnitsText(GetOwnerIndex(playerIndex)),
            BuildUnitsText(GetOwnerIndex(enemyIndex))
        }
    );
}

Message StrategyBattleMode::GetUEState(int playerIndex) const
{
    if (playerIndex < 0 || playerIndex >= static_cast<int>(m_players.size()))
    {
        return MessageUtil::Create(MessageTypes::Error, { "NOT_IN_ROOM" });
    }

    int enemyIndex = GetEnemyIndex(playerIndex);
    if (enemyIndex < 0 || enemyIndex >= static_cast<int>(m_players.size()))
    {
        return MessageUtil::Create(MessageTypes::Error, { "NOT_IN_ROOM" });
    }

    const RuntimePlayer& self = m_players[playerIndex];
    const RuntimePlayer& enemy = m_players[enemyIndex];
    const RuntimePlayer& left = m_players[0];
    const RuntimePlayer& right = m_players[1];

    if (m_gameOver)
    {
        return MessageUtil::Create(
            MessageTypes::End,
            {
                GetResultText(playerIndex),
                GetWinnerName(),
                to_string(self.baseHp),
                to_string(enemy.baseHp)
            }
        );
    }

    return MessageUtil::Create(
        MessageTypes::UEState,
        {
            m_roomId,
            to_string(self.baseHp),
            to_string(enemy.baseHp),
            to_string(left.baseHp),
            to_string(right.baseHp),
            to_string(left.maxBaseHp),
            to_string(right.maxBaseHp),
            to_string(self.resource),
            to_string(enemy.resource),
            m_gameOver ? "1" : "0",
            GetResultText(playerIndex),
            GetWinnerName(),
            BuildUEUnitsText()
        }
    );
}

Message StrategyBattleMode::GetSessionInfo(const string& roomId, const vector<SessionPlayerSnapshot>& players) const
{
    ostringstream playersText;
    for (size_t i = 0; i < players.size(); ++i)
    {
        if (i > 0)
        {
            playersText << ";";
        }

        playersText
            << players[i].playerIndex << ","
            << players[i].name << ","
            << (players[i].connected ? "1" : "0");
    }

    vector<string> actions = GetSupportedActions();
    ostringstream actionsText;
    for (size_t i = 0; i < actions.size(); ++i)
    {
        if (i > 0)
        {
            actionsText << ",";
        }

        actionsText << actions[i];
    }

    return MessageUtil::Create(
        MessageTypes::SessionInfo,
        {
            roomId,
            GetModeName(),
            to_string(static_cast<int>(players.size())),
            to_string(GetMaxSupportedPlayers()),
            m_gameOver ? "1" : "0",
            playersText.str(),
            actionsText.str()
        }
    );
}

bool StrategyBattleMode::IsGameOver() const
{
    return m_gameOver;
}

string StrategyBattleMode::GetWinnerName() const
{
    if (m_winnerIndex < 0 || m_winnerIndex >= static_cast<int>(m_players.size()))
    {
        return "";
    }

    return m_players[m_winnerIndex].name;
}

string StrategyBattleMode::GetResultText(int playerIndex) const
{
    if (!m_gameOver)
    {
        return "PLAYING";
    }

    if (m_winnerIndex == -1)
    {
        return "DRAW";
    }

    if (m_winnerIndex == playerIndex)
    {
        return "WIN";
    }

    return "LOSE";
}

void StrategyBattleMode::UpdateResources(double dt)
{
    m_resourceTimer += dt;

    while (m_resourceTimer >= 1.0)
    {
        for (size_t i = 0; i < m_players.size(); ++i)
        {
            if (m_players[i].resource < m_players[i].maxResource)
            {
                m_players[i].resource++;
            }
        }

        m_resourceTimer -= 1.0;
    }
}

void StrategyBattleMode::UpdateCooldowns(double dt)
{
    for (size_t i = 0; i < m_players.size(); ++i)
    {
        if (m_players[i].actionCooldown > 0.0)
        {
            m_players[i].actionCooldown -= dt;
            if (m_players[i].actionCooldown < 0.0)
            {
                m_players[i].actionCooldown = 0.0;
            }
        }
    }

    for (size_t i = 0; i < m_units.size(); ++i)
    {
        if (!m_units[i].IsAlive())
        {
            continue;
        }

        if (m_units[i].GetCooldown() > 0.0)
        {
            double cooldown = m_units[i].GetCooldown() - dt;
            if (cooldown < 0.0)
            {
                cooldown = 0.0;
            }
            m_units[i].SetCooldown(cooldown);
        }
    }
}

void StrategyBattleMode::UpdateUnits(double dt)
{
    for (size_t i = 0; i < m_units.size(); ++i)
    {
        Unit& unit = m_units[i];

        if (!unit.IsAlive())
        {
            continue;
        }

        if (unit.IsHealer())
        {
            Unit* ally = FindAllyToHeal(unit);
            if (ally != nullptr)
            {
                double distance = fabs(unit.GetPosition() - ally->GetPosition());
                if (distance <= unit.GetHealRange())
                {
                    if (unit.GetCooldown() <= 0.0)
                    {
                        HealAlly(unit, *ally);
                    }
                }
                else
                {
                    MoveUnit(unit, dt);
                }
            }
            else
            {
                MoveUnit(unit, dt);
            }

            continue;
        }

        Unit* enemy = FindEnemyInRange(unit);
        if (enemy != nullptr)
        {
            if (unit.GetCooldown() <= 0.0)
            {
                AttackEnemy(unit, *enemy);
            }
        }
        else
        {
            int enemyIndex = GetEnemyIndex(GetPlayerIndexFromOwnerIndex(unit.GetOwnerIndex()));
            if (enemyIndex >= 0 && enemyIndex < static_cast<int>(m_players.size()))
            {
                double enemyBasePos = enemyIndex == 0 ? m_leftBasePos : m_rightBasePos;
                double distanceToBase = fabs(unit.GetPosition() - enemyBasePos);

                if (distanceToBase <= unit.GetRange())
                {
                    if (unit.GetCooldown() <= 0.0)
                    {
                        AttackBase(unit);
                    }
                }
                else
                {
                    MoveUnit(unit, dt);
                }
            }
        }
    }
}

Unit* StrategyBattleMode::FindEnemyInRange(Unit& unit)
{
    Unit* nearestEnemy = nullptr;
    double bestDistance = 1e18;

    for (size_t i = 0; i < m_units.size(); ++i)
    {
        Unit& other = m_units[i];

        if (!other.IsAlive())
        {
            continue;
        }

        if (other.GetOwnerIndex() == unit.GetOwnerIndex())
        {
            continue;
        }

        double distance = fabs(unit.GetPosition() - other.GetPosition());
        if (distance <= unit.GetRange() && distance < bestDistance)
        {
            bestDistance = distance;
            nearestEnemy = &other;
        }
    }

    return nearestEnemy;
}

Unit* StrategyBattleMode::FindAllyToHeal(Unit& unit)
{
    Unit* bestAlly = nullptr;
    double bestDistance = 1e18;

    for (size_t i = 0; i < m_units.size(); ++i)
    {
        Unit& other = m_units[i];

        if (!other.IsAlive())
        {
            continue;
        }

        if (other.GetOwnerIndex() != unit.GetOwnerIndex())
        {
            continue;
        }

        if (other.GetId() == unit.GetId())
        {
            continue;
        }

        if (other.GetHp() >= other.GetMaxHp())
        {
            continue;
        }

        double distance = fabs(unit.GetPosition() - other.GetPosition());
        if (distance < bestDistance)
        {
            bestDistance = distance;
            bestAlly = &other;
        }
    }

    return bestAlly;
}

void StrategyBattleMode::MoveUnit(Unit& unit, double dt)
{
    double direction = unit.GetOwnerIndex() == 1 ? 1.0 : -1.0;
    double newPos = unit.GetPosition() + direction * unit.GetSpeed() * dt;

    if (newPos < m_battlefieldMin)
    {
        newPos = m_battlefieldMin;
    }

    if (newPos > m_battlefieldMax)
    {
        newPos = m_battlefieldMax;
    }

    unit.SetPosition(newPos);
}

void StrategyBattleMode::AttackEnemy(Unit& unit, Unit& enemy)
{
    enemy.TakeDamage(unit.GetAttack());
    unit.SetCooldown(unit.GetAttackInterval());
}

void StrategyBattleMode::AttackBase(Unit& unit)
{
    int ownerPlayerIndex = GetPlayerIndexFromOwnerIndex(unit.GetOwnerIndex());
    int enemyIndex = GetEnemyIndex(ownerPlayerIndex);
    if (enemyIndex < 0 || enemyIndex >= static_cast<int>(m_players.size()))
    {
        return;
    }

    m_players[enemyIndex].baseHp -= unit.GetAttack();
    if (m_players[enemyIndex].baseHp < 0)
    {
        m_players[enemyIndex].baseHp = 0;
    }

    unit.SetCooldown(unit.GetAttackInterval());
}

void StrategyBattleMode::HealAlly(Unit& unit, Unit& ally)
{
    ally.Heal(unit.GetHealAmount());
    unit.SetCooldown(unit.GetAttackInterval());
}

void StrategyBattleMode::RemoveDeadUnits()
{
    vector<Unit> aliveUnits;
    aliveUnits.reserve(m_units.size());

    for (size_t i = 0; i < m_units.size(); ++i)
    {
        if (m_units[i].IsAlive())
        {
            aliveUnits.push_back(m_units[i]);
        }
    }

    m_units.swap(aliveUnits);
}

void StrategyBattleMode::CheckGameOver()
{
    if (m_gameOver)
    {
        return;
    }

    if (m_players.size() < 2)
    {
        return;
    }

    if (m_players[0].baseHp <= 0 && m_players[1].baseHp <= 0)
    {
        m_gameOver = true;
        m_winnerIndex = -1;
        return;
    }

    if (m_players[0].baseHp <= 0)
    {
        m_gameOver = true;
        m_winnerIndex = 1;
        return;
    }

    if (m_players[1].baseHp <= 0)
    {
        m_gameOver = true;
        m_winnerIndex = 0;
        return;
    }
}

string StrategyBattleMode::BuildUnitsText(int ownerIndex) const
{
    ostringstream oss;
    bool first = true;

    for (size_t i = 0; i < m_units.size(); ++i)
    {
        const Unit& unit = m_units[i];

        if (!unit.IsAlive())
        {
            continue;
        }

        if (unit.GetOwnerIndex() != ownerIndex)
        {
            continue;
        }

        if (!first)
        {
            oss << ";";
        }

        first = false;
        oss << unit.GetId()
            << ":" << unit.GetTypeName()
            << ":" << unit.GetHp()
            << ":" << fixed << setprecision(1) << unit.GetPosition();
    }

    if (first)
    {
        return "NONE";
    }

    return oss.str();
}

string StrategyBattleMode::BuildUEUnitsText() const
{
    ostringstream oss;
    bool first = true;

    for (size_t i = 0; i < m_units.size(); ++i)
    {
        const Unit& unit = m_units[i];

        if (!unit.IsAlive())
        {
            continue;
        }

        if (!first)
        {
            oss << ";";
        }

        first = false;
        oss << unit.GetId()
            << "," << unit.GetTypeName()
            << "," << unit.GetOwnerIndex()
            << "," << fixed << setprecision(2) << unit.GetPosition()
            << "," << unit.GetHp()
            << "," << unit.GetMaxHp();
    }

    if (first)
    {
        return "NONE";
    }

    return oss.str();
}