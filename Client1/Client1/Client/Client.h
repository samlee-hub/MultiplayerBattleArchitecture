#pragma once
#include <winsock2.h>
#include <ws2tcpip.h>
#include <string>
#include <vector>
#include <thread>
#include <atomic>
#include <mutex>

#pragma comment(lib, "ws2_32.lib")

using namespace std;

class Client
{
public:
    Client();
    ~Client();

    bool Connect(const string& ip, unsigned short port);
    void Run();

private:
    bool InitWinSock();
    bool InitBroadcastSocket();
    bool RegisterBroadcastEndpoint();

    bool SendText(const string& text);
    string RecvText();
    string Request(const string& text);

    void StartUEPolling();
    void StopUEPolling();
    void UEPollingLoop();
    void StartBroadcastReceiver();
    void StopBroadcastReceiver();
    void BroadcastReceiverLoop();

    void ShowWelcomeMenu();
    void ShowLobbyMenu();
    void ShowBattleMenu();

    void HandleWelcomeMenu();
    void HandleLobbyMenu();
    void HandleBattleMenu();

    void DoRegister();
    void DoLogin();
    void DoProfile();
    void DoShowSupportedModes();
    void DoMatch();
    void DoSessionInfo();
    void DoCurrentMode();
    void DoGameConfig();
    void DoGameState();
    void DoUEState();
    void DoLegacySummon(const string& typeName);
    void DoRacingBoost();
    void DoGenericGameAction();
    void DoQuit();

    bool SaveBattleStateToFile(const string& ueReply);
    void ClearBattleStateFile();

    void PrintReply(const string& reply);

    vector<string> Split(const string& text, char delim);
    string GetUnitDisplayName(const string& typeName);
    string GetFriendlyModeName(const string& modeName);
    string GetFriendlyActionName(const string& actionName);
    string GetBattleStateFilePath() const;
    bool IsStrategyMode() const;
    bool IsRacingMode() const;
    void PrintUnitsBlock(const string& title, const string& unitsText);
    void PrintModeList(const string& modesText);
    void PrintActionsList(const string& actionsText);
    void PrintParticipants(const string& participantsText);

private:
    SOCKET m_socket;
    SOCKET m_udpSocket;
    bool m_connected;
    bool m_running;
    bool m_loggedIn;
    bool m_matched;
    string m_username;
    string m_currentModeName;
    string m_currentRoomId;
    int m_playerIndex;

    atomic<bool> m_pollingUE;
    atomic<bool> m_receivingBroadcast;
    thread m_uePollingThread;
    thread m_broadcastThread;
    mutex m_socketMutex;
    unsigned short m_udpPort;
};
