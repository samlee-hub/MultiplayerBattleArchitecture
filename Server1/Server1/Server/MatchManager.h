#pragma once
#include <string>
#include <vector>
#include <map>
#include <memory>
#include <mutex>
#include <thread>
#include <atomic>
#include <chrono>
#include <winsock2.h>
#include "BattleRoom.h"

using namespace std;

struct MatchResult
{
    bool success;
    bool waiting;
    bool matched;
    string roomId;
    int playerIndex;
    string opponentName;
    string errorText;
    string modeName;
    int teamSize;
};

struct WaitingPlayer
{
    string username;
    SOCKET socket;
    string requestedModeName;
    string canonicalModeName;
    int score;
    chrono::steady_clock::time_point enqueueTime;
};

class MatchManager
{
public:
    MatchManager(UserManager* userManager);
    ~MatchManager();

    MatchResult MatchPlayer(const string& username, SOCKET socket);
    MatchResult MatchPlayer(const string& username, SOCKET socket, const string& modeName);

    bool CancelMatch(SOCKET socket);
    void RemovePlayer(SOCKET socket);

    shared_ptr<BattleRoom> GetBattleRoomByPlayer(SOCKET socket);
    vector<shared_ptr<BattleRoom>> GetActiveRooms();

    vector<string> GetSupportedModes() const;
    bool HasMode(const string& modeName) const;

private:
    void MatchLoop();
    void ProcessMatchQueue();

    int FindWaitingPlayerIndex(SOCKET socket) const;
    int GetWaitSeconds(const WaitingPlayer& player, chrono::steady_clock::time_point now) const;
    vector<int> SelectBestMatchIndexes(
        const vector<int>& candidateIndexes,
        int requiredPlayers,
        chrono::steady_clock::time_point now) const;

    shared_ptr<BattleRoom> CreateRoom(
        const string& roomId,
        const string& canonicalModeName,
        const vector<WaitingPlayer>& players);

    string GenerateRoomId();
    string BuildOtherParticipantsText(const vector<WaitingPlayer>& players, int selfIndex) const;

private:
    mutex m_mutex;
    vector<WaitingPlayer> m_waitingPlayers;
    map<SOCKET, MatchResult> m_pendingResults;
    vector<shared_ptr<BattleRoom>> m_rooms;

    int m_nextRoomId;
    UserManager* m_userManager;

    atomic<bool> m_running;
    thread m_thread;
};
