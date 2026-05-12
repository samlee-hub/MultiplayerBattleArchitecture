#include "BattleRoom.h"
#include "GameModeFactory.h"
#include <chrono>

using namespace std;

BattleRoom::BattleRoom(const string& roomId,
    const vector<SessionPlayer>& players,
    UserManager* userManager,
    const string& modeName)
{
    m_roomId = roomId;
    m_modeName = modeName.empty() ? "STRATEGY_BATTLE_SAMPLE" : modeName;
    m_sessionType = "GAME_SESSION";
    m_maxPlayers = 2;
    m_recordWritten = false;
    m_resultUpdated = false;
    m_running = false;
    m_userManager = userManager;

    InitializeSessionPlayers(players);
    InitializeGameMode();
}

BattleRoom::~BattleRoom()
{
    StopBattle();
}

void BattleRoom::InitializeSessionPlayers(const vector<SessionPlayer>& players)
{
    m_players = players;
}

vector<SessionPlayerSnapshot> BattleRoom::BuildPlayerSnapshotsUnlocked() const
{
    vector<SessionPlayerSnapshot> snapshots;
    snapshots.reserve(m_players.size());

    for (size_t i = 0; i < m_players.size(); ++i)
    {
        SessionPlayerSnapshot snapshot;
        snapshot.name = m_players[i].name;
        snapshot.playerIndex = static_cast<int>(i) + 1;
        snapshot.connected = m_players[i].connected;
        snapshots.push_back(snapshot);
    }

    return snapshots;
}

void BattleRoom::InitializeGameMode()
{
    const GameModeDescriptor* descriptor = GameModeFactory::FindDescriptor(m_modeName);
    if (descriptor == nullptr)
    {
        m_gameMode.reset();
        return;
    }

    m_modeName = descriptor->modeName;
    m_sessionType = descriptor->sessionType;
    m_maxPlayers = descriptor->maxPlayers;

    m_gameMode = GameModeFactory::CreateMode(m_modeName);
    if (m_gameMode == nullptr)
    {
        return;
    }

    m_gameMode->Initialize(m_roomId, BuildPlayerSnapshotsUnlocked());

    if (m_maxPlayers <= 0)
    {
        m_maxPlayers = m_gameMode->GetMaxSupportedPlayers();
    }
}

void BattleRoom::StartBattle()
{
    if (m_running)
    {
        return;
    }

    if (m_gameMode == nullptr)
    {
        return;
    }

    m_running = true;
    m_updateThread = thread(&BattleRoom::UpdateLoop, this);
}

void BattleRoom::StopBattle()
{
    m_running = false;

    if (m_updateThread.joinable())
    {
        m_updateThread.join();
    }
}

bool BattleRoom::HasPlayer(SOCKET socket) const
{
    for (size_t i = 0; i < m_players.size(); ++i)
    {
        if (m_players[i].socket == socket)
        {
            return true;
        }
    }

    return false;
}

int BattleRoom::GetPlayerSlotBySocket(SOCKET socket) const
{
    for (size_t i = 0; i < m_players.size(); ++i)
    {
        if (m_players[i].socket == socket)
        {
            return static_cast<int>(i);
        }
    }

    return -1;
}

bool BattleRoom::HasAnyConnectedPlayerUnlocked() const
{
    for (size_t i = 0; i < m_players.size(); ++i)
    {
        if (m_players[i].connected)
        {
            return true;
        }
    }

    return false;
}

bool BattleRoom::CanPersistResultUnlocked() const
{
    return m_players.size() == 2;
}

void BattleRoom::HandleDisconnect(SOCKET socket)
{
    lock_guard<mutex> lock(m_mutex);

    int playerSlot = GetPlayerSlotBySocket(socket);
    if (playerSlot < 0)
    {
        return;
    }

    m_players[playerSlot].connected = false;

    if (!HasAnyConnectedPlayerUnlocked())
    {
        m_running = false;
    }
}

Message BattleRoom::Summon(SOCKET socket, const string& typeName)
{
    lock_guard<mutex> lock(m_mutex);

    int playerSlot = GetPlayerSlotBySocket(socket);
    if (playerSlot < 0 || m_gameMode == nullptr)
    {
        return MessageUtil::Create(MessageTypes::Error, { "NOT_IN_ROOM" });
    }

    return m_gameMode->HandleCommand(playerSlot, MessageTypes::Summon, { typeName });
}

Message BattleRoom::GetState(SOCKET socket)
{
    lock_guard<mutex> lock(m_mutex);

    int playerSlot = GetPlayerSlotBySocket(socket);
    if (playerSlot < 0 || m_gameMode == nullptr)
    {
        return MessageUtil::Create(MessageTypes::Error, { "NOT_IN_ROOM" });
    }

    return m_gameMode->GetState(playerSlot);
}

Message BattleRoom::GetUEState(SOCKET socket)
{
    lock_guard<mutex> lock(m_mutex);

    int playerSlot = GetPlayerSlotBySocket(socket);
    if (playerSlot < 0 || m_gameMode == nullptr)
    {
        return MessageUtil::Create(MessageTypes::Error, { "NOT_IN_ROOM" });
    }

    return m_gameMode->GetUEState(playerSlot);
}

Message BattleRoom::HandleGameCommand(SOCKET socket, const string& commandType, const vector<string>& params)
{
    lock_guard<mutex> lock(m_mutex);

    int playerSlot = GetPlayerSlotBySocket(socket);
    if (playerSlot < 0 || m_gameMode == nullptr)
    {
        return MessageUtil::Create(MessageTypes::Error, { "NOT_IN_ROOM" });
    }

    return m_gameMode->HandleCommand(playerSlot, commandType, params);
}

Message BattleRoom::GetSessionInfo(SOCKET socket)
{
    lock_guard<mutex> lock(m_mutex);

    int playerSlot = GetPlayerSlotBySocket(socket);
    if (playerSlot < 0 || m_gameMode == nullptr)
    {
        return MessageUtil::Create(MessageTypes::Error, { "NOT_IN_ROOM" });
    }

    return m_gameMode->GetSessionInfo(m_roomId, BuildPlayerSnapshotsUnlocked());
}

Message BattleRoom::GetBroadcastState(SOCKET socket)
{
    lock_guard<mutex> lock(m_mutex);

    int playerSlot = GetPlayerSlotBySocket(socket);
    if (playerSlot < 0 || m_gameMode == nullptr)
    {
        return MessageUtil::Create(MessageTypes::Error, { "NOT_IN_ROOM" });
    }

    return m_gameMode->GetUEState(playerSlot);
}

Message BattleRoom::GetBroadcastStateForPlayerIndex(int playerIndex)
{
    lock_guard<mutex> lock(m_mutex);

    if (playerIndex < 0 || m_gameMode == nullptr)
    {
        return MessageUtil::Create(MessageTypes::Error, { "NOT_IN_ROOM" });
    }

    return m_gameMode->GetUEState(playerIndex);
}

string BattleRoom::GetRoomId() const
{
    return m_roomId;
}

string BattleRoom::GetModeName() const
{
    if (m_gameMode != nullptr)
    {
        return m_gameMode->GetModeName();
    }

    return m_modeName;
}

string BattleRoom::GetSessionType() const
{
    if (m_gameMode != nullptr)
    {
        return m_gameMode->GetSessionType();
    }

    return m_sessionType;
}

bool BattleRoom::IsGameOver() const
{
    lock_guard<mutex> lock(m_mutex);

    if (m_gameMode == nullptr)
    {
        return true;
    }

    return m_gameMode->IsGameOver();
}

bool BattleRoom::IsRunning() const
{
    return m_running;
}

int BattleRoom::GetPlayerCount() const
{
    return static_cast<int>(m_players.size());
}

int BattleRoom::GetMaxPlayers() const
{
    if (m_gameMode != nullptr)
    {
        return m_gameMode->GetMaxSupportedPlayers();
    }

    return m_maxPlayers;
}

vector<string> BattleRoom::GetSupportedActions() const
{
    lock_guard<mutex> lock(m_mutex);

    if (m_gameMode == nullptr)
    {
        return {};
    }

    return m_gameMode->GetSupportedActions();
}

void BattleRoom::UpdateLoop()
{
    constexpr double dt = 1.0 / 60.0;
    const auto tickInterval = chrono::duration<double>(dt);
    auto nextTickTime = chrono::steady_clock::now();

    while (m_running)
    {
        {
            lock_guard<mutex> lock(m_mutex);

            if (!HasAnyConnectedPlayerUnlocked())
            {
                m_running = false;
            }
            else if (m_gameMode != nullptr && !m_gameMode->IsGameOver())
            {
                Tick(dt);
            }
            else
            {
                m_running = false;
            }
        }

        nextTickTime += chrono::duration_cast<chrono::steady_clock::duration>(tickInterval);
        this_thread::sleep_until(nextTickTime);
    }
}

void BattleRoom::Tick(double dt)
{
    if (m_gameMode == nullptr)
    {
        return;
    }

    m_gameMode->Tick(dt);

    if (m_gameMode->IsGameOver())
    {
        WriteBattleRecordIfNeeded();
        UpdateUserResultIfNeeded();
    }
}

void BattleRoom::WriteBattleRecordIfNeeded()
{
    if (m_recordWritten)
    {
        return;
    }

    if (m_gameMode == nullptr)
    {
        return;
    }

    if (!CanPersistResultUnlocked())
    {
        m_recordWritten = true;
        return;
    }

    string winnerName = m_gameMode->GetWinnerName();
    string resultText;

    if (winnerName.empty())
    {
        resultText = "DRAW";
    }
    else
    {
        resultText = m_players[0].name + " VS " + m_players[1].name + " WINNER: " + winnerName;
    }

    m_logger.WriteBattleRecord(
        m_roomId,
        m_players[0].name,
        m_players[1].name,
        winnerName,
        resultText
    );

    m_recordWritten = true;
}

void BattleRoom::UpdateUserResultIfNeeded()
{
    if (m_resultUpdated)
    {
        return;
    }

    if (m_userManager == nullptr || m_gameMode == nullptr)
    {
        return;
    }

    if (!CanPersistResultUnlocked())
    {
        m_resultUpdated = true;
        return;
    }

    string winnerName = m_gameMode->GetWinnerName();

    m_userManager->UpdateBattleResult(
        m_players[0].name,
        m_players[1].name,
        winnerName
    );

    m_resultUpdated = true;
}
