#include "RacingMode.h"
#include <sstream>
#include <iomanip>

using namespace std;

RacingMode::RacingMode()
{
    m_roomId = "";
    m_gameOver = false;
    m_winnerIndex = -1;
    m_finishDistance = 100.0;
    m_passiveSpeed = 5.0;
    m_boostDistance = 12.0;
    m_boostCooldownSeconds = 3.0;
}

RacingMode::~RacingMode()
{
}

string RacingMode::GetModeName() const
{
    return "RACING_DUEL_SAMPLE";
}

vector<string> RacingMode::GetSupportedActions() const
{
    vector<string> actions;
    actions.push_back("GAME_ACTION");
    actions.push_back("GAME_STATE");
    actions.push_back("GAME_SNAPSHOT");
    actions.push_back("SESSION_INFO");
    actions.push_back("BOOST");
    actions.push_back("STATE");
    actions.push_back("UESTATE");
    return actions;
}

int RacingMode::GetMinSupportedPlayers() const
{
    return 2;
}

int RacingMode::GetMaxSupportedPlayers() const
{
    return 16;
}

int RacingMode::GetDefaultMatchPlayers() const
{
    return 2;
}

string RacingMode::GetSessionType() const
{
    return "GAME_SESSION";
}

bool RacingMode::SupportsMidSessionJoin() const
{
    return false;
}

bool RacingMode::SupportsSpectator() const
{
    return false;
}

void RacingMode::Initialize(const string& roomId, const vector<SessionPlayerSnapshot>& players)
{
    m_roomId = roomId;
    m_gameOver = false;
    m_winnerIndex = -1;
    InitializePlayers(players);
}

void RacingMode::InitializePlayers(const vector<SessionPlayerSnapshot>& players)
{
    m_players.clear();

    for (size_t i = 0; i < players.size(); ++i)
    {
        RuntimePlayer player;
        player.name = players[i].name;
        player.progress = 0.0;
        player.boostCooldown = 0.0;
        player.connected = players[i].connected;
        m_players.push_back(player);
    }
}

void RacingMode::Tick(double dt)
{
    if (m_gameOver)
    {
        return;
    }

    UpdateCooldowns(dt);
    UpdateMovement(dt);
    CheckGameOver();
}

void RacingMode::UpdateCooldowns(double dt)
{
    for (size_t i = 0; i < m_players.size(); ++i)
    {
        if (m_players[i].boostCooldown > 0.0)
        {
            m_players[i].boostCooldown -= dt;
            if (m_players[i].boostCooldown < 0.0)
            {
                m_players[i].boostCooldown = 0.0;
            }
        }
    }
}

void RacingMode::UpdateMovement(double dt)
{
    for (size_t i = 0; i < m_players.size(); ++i)
    {
        if (!m_players[i].connected)
        {
            continue;
        }

        m_players[i].progress += m_passiveSpeed * dt;

        if (m_players[i].progress > m_finishDistance)
        {
            m_players[i].progress = m_finishDistance;
        }
    }
}

void RacingMode::CheckGameOver()
{
    if (m_gameOver)
    {
        return;
    }

    for (size_t i = 0; i < m_players.size(); ++i)
    {
        if (m_players[i].progress >= m_finishDistance)
        {
            m_gameOver = true;
            m_winnerIndex = static_cast<int>(i);
            return;
        }
    }
}

Message RacingMode::HandleCommand(int playerIndex, const string& commandType, const vector<string>& params)
{
    if (playerIndex < 0 || playerIndex >= static_cast<int>(m_players.size()))
    {
        return MessageUtil::Create(MessageTypes::Error, { "NOT_IN_ROOM" });
    }

    RuntimePlayer& player = m_players[playerIndex];

    if (commandType == "BOOST")
    {
        if (m_gameOver)
        {
            return MessageUtil::Create(
                MessageTypes::End,
                {
                    GetResultText(playerIndex),
                    GetWinnerName(),
                    to_string(static_cast<int>(player.progress)),
                    BuildOtherParticipantsText(playerIndex)
                }
            );
        }

        if (player.boostCooldown > 0.0)
        {
            ostringstream oss;
            oss << fixed << setprecision(1) << player.boostCooldown;
            return MessageUtil::Create(MessageTypes::Error, { "BOOST_COOLDOWN", oss.str() });
        }

        player.progress += m_boostDistance;
        if (player.progress > m_finishDistance)
        {
            player.progress = m_finishDistance;
        }

        player.boostCooldown = m_boostCooldownSeconds;
        CheckGameOver();

        return MessageUtil::Create(
            MessageTypes::Ok,
            {
                "BOOST",
                to_string(static_cast<int>(player.progress))
            }
        );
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

Message RacingMode::GetState(int playerIndex) const
{
    if (playerIndex < 0 || playerIndex >= static_cast<int>(m_players.size()))
    {
        return MessageUtil::Create(MessageTypes::Error, { "NOT_IN_ROOM" });
    }

    const RuntimePlayer& self = m_players[playerIndex];

    if (m_gameOver)
    {
        return MessageUtil::Create(
            MessageTypes::End,
            {
                GetResultText(playerIndex),
                GetWinnerName(),
                to_string(static_cast<int>(self.progress)),
                BuildOtherParticipantsText(playerIndex)
            }
        );
    }

    ostringstream selfProgress;
    selfProgress << fixed << setprecision(1) << self.progress;

    ostringstream selfCooldown;
    selfCooldown << fixed << setprecision(1) << self.boostCooldown;

    ostringstream finishDistance;
    finishDistance << fixed << setprecision(1) << m_finishDistance;

    return MessageUtil::Create(
        MessageTypes::State,
        {
            m_roomId,
            selfProgress.str(),
            BuildOtherParticipantsText(playerIndex),
            selfCooldown.str(),
            BuildOtherCooldownsText(playerIndex),
            finishDistance.str()
        }
    );
}

Message RacingMode::GetUEState(int playerIndex) const
{
    if (playerIndex < 0 || playerIndex >= static_cast<int>(m_players.size()))
    {
        return MessageUtil::Create(MessageTypes::Error, { "NOT_IN_ROOM" });
    }

    // 为了兼容你当前 UE 同步文件格式，这里仍然给足 13 个参数
    const RuntimePlayer& self = m_players[playerIndex];
    int leadingIndex = FindLeadingPlayerIndex();

    string enemyLikeValue = "0";
    if (leadingIndex >= 0 && leadingIndex < static_cast<int>(m_players.size()) && leadingIndex != playerIndex)
    {
        enemyLikeValue = to_string(static_cast<int>(m_players[leadingIndex].progress));
    }
    else
    {
        enemyLikeValue = BuildOtherParticipantsText(playerIndex);
    }

    return MessageUtil::Create(
        MessageTypes::UEState,
        {
            m_roomId,
            to_string(static_cast<int>(self.progress)),
            enemyLikeValue,
            to_string(static_cast<int>(self.progress)),
            leadingIndex >= 0 ? to_string(static_cast<int>(m_players[leadingIndex].progress)) : "0",
            to_string(static_cast<int>(m_finishDistance)),
            to_string(static_cast<int>(m_finishDistance)),
            "0",
            "0",
            m_gameOver ? "1" : "0",
            GetResultText(playerIndex),
            GetWinnerName(),
            "NONE"
        }
    );
}

Message RacingMode::GetSessionInfo(const string& roomId, const vector<SessionPlayerSnapshot>& players) const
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

bool RacingMode::IsGameOver() const
{
    return m_gameOver;
}

string RacingMode::GetWinnerName() const
{
    if (m_winnerIndex < 0 || m_winnerIndex >= static_cast<int>(m_players.size()))
    {
        return "";
    }

    return m_players[m_winnerIndex].name;
}

string RacingMode::GetResultText(int playerIndex) const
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

string RacingMode::BuildOtherParticipantsText(int selfIndex) const
{
    ostringstream oss;
    bool first = true;

    for (size_t i = 0; i < m_players.size(); ++i)
    {
        if (static_cast<int>(i) == selfIndex)
        {
            continue;
        }

        if (!first)
        {
            oss << ";";
        }

        first = false;
        oss << m_players[i].name << ":" << fixed << setprecision(1) << m_players[i].progress;
    }

    if (first)
    {
        return "NONE";
    }

    return oss.str();
}

string RacingMode::BuildOtherCooldownsText(int selfIndex) const
{
    ostringstream oss;
    bool first = true;

    for (size_t i = 0; i < m_players.size(); ++i)
    {
        if (static_cast<int>(i) == selfIndex)
        {
            continue;
        }

        if (!first)
        {
            oss << ";";
        }

        first = false;
        oss << m_players[i].name << ":" << fixed << setprecision(1) << m_players[i].boostCooldown;
    }

    if (first)
    {
        return "NONE";
    }

    return oss.str();
}

int RacingMode::FindLeadingPlayerIndex() const
{
    if (m_players.empty())
    {
        return -1;
    }

    int bestIndex = 0;
    double bestProgress = m_players[0].progress;

    for (size_t i = 1; i < m_players.size(); ++i)
    {
        if (m_players[i].progress > bestProgress)
        {
            bestProgress = m_players[i].progress;
            bestIndex = static_cast<int>(i);
        }
    }

    return bestIndex;
}