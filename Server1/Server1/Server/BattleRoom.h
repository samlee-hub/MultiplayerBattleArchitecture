#pragma once
#include <string>
#include <vector>
#include <mutex>
#include <thread>
#include <atomic>
#include <memory>
#include <winsock2.h>
#include "Message.h"
#include "Logger.h"
#include "UserManager.h"
#include "IGameMode.h"

using namespace std;

class BattleRoom
{
public:
    struct SessionPlayer
    {
        string name;
        SOCKET socket;
        bool connected;
    };

public:
    BattleRoom(const string& roomId,
        const vector<SessionPlayer>& players,
        UserManager* userManager,
        const string& modeName = "STRATEGY_BATTLE_SAMPLE");

    ~BattleRoom();

    void StartBattle();
    void StopBattle();

    bool HasPlayer(SOCKET socket) const;
    void HandleDisconnect(SOCKET socket);

    Message Summon(SOCKET socket, const string& typeName);
    Message GetState(SOCKET socket);
    Message GetUEState(SOCKET socket);

    Message HandleGameCommand(SOCKET socket, const string& commandType, const vector<string>& params);
    Message GetSessionInfo(SOCKET socket);
    Message GetBroadcastState(SOCKET socket);
    Message GetBroadcastStateForPlayerIndex(int playerIndex);

    string GetRoomId() const;
    string GetModeName() const;
    string GetSessionType() const;

    bool IsGameOver() const;
    bool IsRunning() const;
    int GetPlayerCount() const;
    int GetMaxPlayers() const;
    vector<string> GetSupportedActions() const;

private:
    void InitializeSessionPlayers(const vector<SessionPlayer>& players);
    void InitializeGameMode();

    void UpdateLoop();
    void Tick(double dt);

    int GetPlayerSlotBySocket(SOCKET socket) const;
    vector<SessionPlayerSnapshot> BuildPlayerSnapshotsUnlocked() const;

    bool HasAnyConnectedPlayerUnlocked() const;
    bool CanPersistResultUnlocked() const;

    void WriteBattleRecordIfNeeded();
    void UpdateUserResultIfNeeded();

private:
    string m_roomId;
    string m_modeName;
    string m_sessionType;
    int m_maxPlayers;
    bool m_recordWritten;
    bool m_resultUpdated;

    vector<SessionPlayer> m_players;
    unique_ptr<IGameMode> m_gameMode;

    atomic<bool> m_running;
    thread m_updateThread;
    mutable mutex m_mutex;

    Logger m_logger;
    UserManager* m_userManager;
};
