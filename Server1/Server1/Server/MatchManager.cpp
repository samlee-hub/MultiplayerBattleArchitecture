#include "MatchManager.h"
#include "GameModeFactory.h"
#include <algorithm>
#include <thread>
#include <cstdlib>

using namespace std;

MatchManager::MatchManager(UserManager* userManager)
{
    m_userManager = userManager;
    m_nextRoomId = 1;
    m_running = true;

    m_thread = thread(&MatchManager::MatchLoop, this);
}

MatchManager::~MatchManager()
{
    m_running = false;

    if (m_thread.joinable())
    {
        m_thread.join();
    }
}

vector<string> MatchManager::GetSupportedModes() const
{
    return GameModeFactory::GetSupportedModeNames();
}

bool MatchManager::HasMode(const string& modeName) const
{
    return GameModeFactory::FindDescriptor(modeName) != nullptr;
}

string MatchManager::GenerateRoomId()
{
    return "room_" + to_string(m_nextRoomId++);
}

int MatchManager::FindWaitingPlayerIndex(SOCKET socket) const
{
    for (size_t i = 0; i < m_waitingPlayers.size(); ++i)
    {
        if (m_waitingPlayers[i].socket == socket)
        {
            return static_cast<int>(i);
        }
    }

    return -1;
}

string MatchManager::BuildOtherParticipantsText(const vector<WaitingPlayer>& players, int selfIndex) const
{
    string result;

    for (size_t i = 0; i < players.size(); ++i)
    {
        if (static_cast<int>(i) == selfIndex)
        {
            continue;
        }

        if (!result.empty())
        {
            result += ",";
        }

        result += players[i].username;
    }

    return result;
}

int MatchManager::GetWaitSeconds(const WaitingPlayer& player, chrono::steady_clock::time_point now) const
{
    return static_cast<int>(chrono::duration_cast<chrono::seconds>(now - player.enqueueTime).count());
}

MatchResult MatchManager::MatchPlayer(const string& username, SOCKET socket)
{
    return MatchPlayer(username, socket, "STRATEGY_BATTLE_SAMPLE");
}

MatchResult MatchManager::MatchPlayer(const string& username, SOCKET socket, const string& modeName)
{
    lock_guard<mutex> lock(m_mutex);

    const GameModeDescriptor* descriptor = GameModeFactory::FindDescriptor(modeName);
    if (descriptor == nullptr || !descriptor->enabled)
    {
        MatchResult errorResult{};
        errorResult.success = false;
        errorResult.waiting = false;
        errorResult.matched = false;
        errorResult.roomId = "";
        errorResult.playerIndex = 0;
        errorResult.opponentName = "";
        errorResult.errorText = "UNSUPPORTED_MODE";
        errorResult.modeName = "";
        errorResult.teamSize = 0;
        return errorResult;
    }

    auto pendingIt = m_pendingResults.find(socket);
    if (pendingIt != m_pendingResults.end())
    {
        MatchResult result = pendingIt->second;
        m_pendingResults.erase(pendingIt);
        return result;
    }

    for (auto& room : m_rooms)
    {
        if (room != nullptr && room->HasPlayer(socket))
        {
            MatchResult errorResult{};
            errorResult.success = false;
            errorResult.waiting = false;
            errorResult.matched = false;
            errorResult.roomId = "";
            errorResult.playerIndex = 0;
            errorResult.opponentName = "";
            errorResult.errorText = "ALREADY_IN_ROOM";
            errorResult.modeName = "";
            errorResult.teamSize = 0;
            return errorResult;
        }
    }

    int waitingIndex = FindWaitingPlayerIndex(socket);
    if (waitingIndex != -1)
    {
        MatchResult waitingResult{};
        waitingResult.success = true;
        waitingResult.waiting = true;
        waitingResult.matched = false;
        waitingResult.roomId = "";
        waitingResult.playerIndex = 0;
        waitingResult.opponentName = "";
        waitingResult.errorText = "";
        waitingResult.modeName = descriptor->modeName;
        waitingResult.teamSize = descriptor->defaultMatchPlayers;
        return waitingResult;
    }

    int score = 0;
    if (descriptor->useScore && (m_userManager == nullptr || !m_userManager->GetUserScore(username, score)))
    {
        MatchResult errorResult{};
        errorResult.success = false;
        errorResult.waiting = false;
        errorResult.matched = false;
        errorResult.roomId = "";
        errorResult.playerIndex = 0;
        errorResult.opponentName = "";
        errorResult.errorText = "SCORE_QUERY_FAILED";
        errorResult.modeName = descriptor->modeName;
        errorResult.teamSize = descriptor->defaultMatchPlayers;
        return errorResult;
    }

    WaitingPlayer player;
    player.username = username;
    player.socket = socket;
    player.requestedModeName = modeName;
    player.canonicalModeName = descriptor->modeName;
    player.score = score;
    player.enqueueTime = chrono::steady_clock::now();

    m_waitingPlayers.push_back(player);

    MatchResult waitingResult{};
    waitingResult.success = true;
    waitingResult.waiting = true;
    waitingResult.matched = false;
    waitingResult.roomId = "";
    waitingResult.playerIndex = 0;
    waitingResult.opponentName = "";
    waitingResult.errorText = "";
    waitingResult.modeName = descriptor->modeName;
    waitingResult.teamSize = descriptor->defaultMatchPlayers;
    return waitingResult;
}

bool MatchManager::CancelMatch(SOCKET socket)
{
    lock_guard<mutex> lock(m_mutex);

    auto it = remove_if(
        m_waitingPlayers.begin(),
        m_waitingPlayers.end(),
        [socket](const WaitingPlayer& p)
        {
            return p.socket == socket;
        });

    if (it == m_waitingPlayers.end())
    {
        return false;
    }

    m_waitingPlayers.erase(it, m_waitingPlayers.end());
    return true;
}

void MatchManager::RemovePlayer(SOCKET socket)
{
    CancelMatch(socket);

    lock_guard<mutex> lock(m_mutex);

    auto pendingIt = m_pendingResults.find(socket);
    if (pendingIt != m_pendingResults.end())
    {
        m_pendingResults.erase(pendingIt);
    }

    for (auto& room : m_rooms)
    {
        if (room != nullptr && room->HasPlayer(socket))
        {
            room->HandleDisconnect(socket);
        }
    }
}

shared_ptr<BattleRoom> MatchManager::GetBattleRoomByPlayer(SOCKET socket)
{
    lock_guard<mutex> lock(m_mutex);

    for (auto& room : m_rooms)
    {
        if (room != nullptr && room->HasPlayer(socket))
        {
            return room;
        }
    }

    return nullptr;
}

vector<shared_ptr<BattleRoom>> MatchManager::GetActiveRooms()
{
    lock_guard<mutex> lock(m_mutex);
    return m_rooms;
}

void MatchManager::MatchLoop()
{
    while (m_running)
    {
        {
            lock_guard<mutex> lock(m_mutex);
            ProcessMatchQueue();
        }

        this_thread::sleep_for(chrono::milliseconds(100));
    }
}

void MatchManager::ProcessMatchQueue()
{
    vector<string> canonicalModes = GameModeFactory::GetCanonicalModeNames();
    auto now = chrono::steady_clock::now();

    for (const auto& canonicalModeName : canonicalModes)
    {
        const GameModeDescriptor* descriptor = GameModeFactory::FindDescriptor(canonicalModeName);
        if (descriptor == nullptr || !descriptor->enabled)
        {
            continue;
        }

        vector<int> candidateIndexes;
        for (int i = 0; i < static_cast<int>(m_waitingPlayers.size()); ++i)
        {
            if (m_waitingPlayers[i].canonicalModeName == canonicalModeName)
            {
                candidateIndexes.push_back(i);
            }
        }

        const int requiredPlayers = descriptor->defaultMatchPlayers;
        if (static_cast<int>(candidateIndexes.size()) < requiredPlayers)
        {
            continue;
        }

        vector<int> selectedIndexes = SelectBestMatchIndexes(candidateIndexes, requiredPlayers, now);
        if (static_cast<int>(selectedIndexes.size()) < requiredPlayers)
        {
            continue;
        }

        vector<WaitingPlayer> selectedPlayers;
        selectedPlayers.reserve(requiredPlayers);

        for (int i = 0; i < requiredPlayers; ++i)
        {
            selectedPlayers.push_back(m_waitingPlayers[selectedIndexes[i]]);
        }

        string roomId = GenerateRoomId();
        auto room = CreateRoom(roomId, canonicalModeName, selectedPlayers);
        if (room == nullptr)
        {
            continue;
        }

        room->StartBattle();
        m_rooms.push_back(room);

        for (int i = 0; i < static_cast<int>(selectedPlayers.size()); ++i)
        {
            MatchResult result{};
            result.success = true;
            result.waiting = false;
            result.matched = true;
            result.roomId = roomId;
            result.playerIndex = i + 1;
            result.opponentName = BuildOtherParticipantsText(selectedPlayers, i);
            result.errorText = "";
            result.modeName = canonicalModeName;
            result.teamSize = static_cast<int>(selectedPlayers.size());

            m_pendingResults[selectedPlayers[i].socket] = result;
        }

        sort(selectedIndexes.begin(), selectedIndexes.end(), greater<int>());
        for (int i = 0; i < requiredPlayers; ++i)
        {
            m_waitingPlayers.erase(m_waitingPlayers.begin() + selectedIndexes[i]);
        }

        return;
    }
}

vector<int> MatchManager::SelectBestMatchIndexes(
    const vector<int>& candidateIndexes,
    int requiredPlayers,
    chrono::steady_clock::time_point now) const
{
    vector<int> maturedIndexes;

    for (int index : candidateIndexes)
    {
        if (index >= 0 &&
            index < static_cast<int>(m_waitingPlayers.size()) &&
            GetWaitSeconds(m_waitingPlayers[index], now) >= 5)
        {
            maturedIndexes.push_back(index);
        }
    }

    if (maturedIndexes.empty() || static_cast<int>(candidateIndexes.size()) < requiredPlayers)
    {
        return {};
    }

    int anchorIndex = maturedIndexes[0];
    for (int index : maturedIndexes)
    {
        if (m_waitingPlayers[index].enqueueTime < m_waitingPlayers[anchorIndex].enqueueTime)
        {
            anchorIndex = index;
        }
    }

    vector<int> selectedIndexes;
    selectedIndexes.push_back(anchorIndex);

    vector<int> otherIndexes;
    for (int index : candidateIndexes)
    {
        if (index != anchorIndex)
        {
            otherIndexes.push_back(index);
        }
    }

    const int anchorScore = m_waitingPlayers[anchorIndex].score;
    sort(
        otherIndexes.begin(),
        otherIndexes.end(),
        [this, anchorScore](int left, int right)
        {
            int leftDiff = abs(m_waitingPlayers[left].score - anchorScore);
            int rightDiff = abs(m_waitingPlayers[right].score - anchorScore);
            if (leftDiff != rightDiff)
            {
                return leftDiff < rightDiff;
            }

            return m_waitingPlayers[left].enqueueTime < m_waitingPlayers[right].enqueueTime;
        });

    for (int index : otherIndexes)
    {
        selectedIndexes.push_back(index);
        if (static_cast<int>(selectedIndexes.size()) >= requiredPlayers)
        {
            break;
        }
    }

    return selectedIndexes;
}

shared_ptr<BattleRoom> MatchManager::CreateRoom(
    const string& roomId,
    const string& canonicalModeName,
    const vector<WaitingPlayer>& players)
{
    vector<BattleRoom::SessionPlayer> sessionPlayers;
    sessionPlayers.reserve(players.size());

    for (const auto& p : players)
    {
        BattleRoom::SessionPlayer sp;
        sp.name = p.username;
        sp.socket = p.socket;
        sp.connected = true;
        sessionPlayers.push_back(sp);
    }

    return make_shared<BattleRoom>(roomId, sessionPlayers, m_userManager, canonicalModeName);
}
