#pragma once
#include <winsock2.h>
#include <ws2tcpip.h>
#include <string>
#include <mutex>
#include <memory>
#include <map>
#include <thread>
#include <atomic>
#include "UserManager.h"
#include "MatchManager.h"
#include "Message.h"

#pragma comment(lib, "ws2_32.lib")

using namespace std;

class Server
{
public:
    Server();
    ~Server();

    bool Start(unsigned short port);
    void Run();

private:
    bool InitWinSock();
    bool CreateListenSocket(unsigned short port);
    bool InitBroadcastSocket();

    void HandleClient(SOCKET clientSocket);

    bool SendText(SOCKET clientSocket, const string& text);
    string RecvText(SOCKET clientSocket);
    bool SendUdpText(const sockaddr_in& targetAddr, const string& text);

    Message ProcessMessage(SOCKET clientSocket, string& currentUser, const Message& msg);

    Message HandleSystemMessage(SOCKET clientSocket, string& currentUser, const Message& msg);
    Message HandleAccountMessage(SOCKET clientSocket, string& currentUser, const Message& msg);
    Message HandleMatchMessage(SOCKET clientSocket, const string& currentUser, const Message& msg);
    Message HandleSessionMessage(SOCKET clientSocket, const string& currentUser, const Message& msg);
    Message HandleGameMessage(SOCKET clientSocket, const string& currentUser, const Message& msg);
    Message HandleLegacyGameMessage(SOCKET clientSocket, const string& currentUser, const Message& msg);

    shared_ptr<BattleRoom> RequireRoom(SOCKET clientSocket);
    bool RequireLogin(const string& currentUser, Message& outReply) const;

    Message BuildSupportedModesMessage() const;
    Message BuildCurrentModeMessage(shared_ptr<BattleRoom> room) const;
    Message BuildCurrentGameConfigMessage(shared_ptr<BattleRoom> room) const;
    string JoinWithComma(const vector<string>& values) const;
    Message HandleSyncBind(SOCKET clientSocket, const Message& msg);
    void RemoveBroadcastSubscription(SOCKET clientSocket);
    void BroadcastLoop();
    void BroadcastRoomState(shared_ptr<BattleRoom> room);
    sockaddr_in BuildLocalUEEndpoint() const;

private:
    SOCKET m_listenSocket;
    SOCKET m_udpSocket;
    bool m_running;
    atomic<bool> m_broadcastRunning;
    UserManager m_userManager;
    MatchManager m_matchManager;
    mutex m_sendMutex;
    mutex m_broadcastMutex;
    map<SOCKET, sockaddr_in> m_broadcastTargets;
    thread m_broadcastThread;
};
