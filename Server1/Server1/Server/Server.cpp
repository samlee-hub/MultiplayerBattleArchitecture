#include "Server.h"
#include <iostream>
#include <thread>
#include <chrono>
#include <cstdlib>

using namespace std;

Server::Server()
    : m_matchManager(&m_userManager)
{
    m_listenSocket = INVALID_SOCKET;
    m_udpSocket = INVALID_SOCKET;
    m_running = false;
    m_broadcastRunning = false;
}

Server::~Server()
{
    m_broadcastRunning = false;

    if (m_broadcastThread.joinable())
    {
        m_broadcastThread.join();
    }

    if (m_listenSocket != INVALID_SOCKET)
    {
        closesocket(m_listenSocket);
        m_listenSocket = INVALID_SOCKET;
    }

    if (m_udpSocket != INVALID_SOCKET)
    {
        closesocket(m_udpSocket);
        m_udpSocket = INVALID_SOCKET;
    }

    WSACleanup();
}

bool Server::InitWinSock()
{
    WSADATA wsaData;
    int result = WSAStartup(MAKEWORD(2, 2), &wsaData);

    if (result != 0)
    {
        cout << "WSAStartup failed, error: " << result << endl;
        return false;
    }

    return true;
}

bool Server::CreateListenSocket(unsigned short port)
{
    m_listenSocket = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (m_listenSocket == INVALID_SOCKET)
    {
        cout << "Failed to create listen socket" << endl;
        return false;
    }

    sockaddr_in serverAddr;
    serverAddr.sin_family = AF_INET;
    serverAddr.sin_addr.s_addr = INADDR_ANY;
    serverAddr.sin_port = htons(port);

    if (bind(m_listenSocket, (sockaddr*)&serverAddr, sizeof(serverAddr)) == SOCKET_ERROR)
    {
        cout << "bind failed, error: " << WSAGetLastError() << endl;
        return false;
    }

    if (listen(m_listenSocket, SOMAXCONN) == SOCKET_ERROR)
    {
        cout << "listen failed, error: " << WSAGetLastError() << endl;
        return false;
    }

    return true;
}

bool Server::InitBroadcastSocket()
{
    m_udpSocket = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (m_udpSocket == INVALID_SOCKET)
    {
        cout << "Failed to create UDP broadcast socket" << endl;
        return false;
    }

    return true;
}

bool Server::Start(unsigned short port)
{
    if (!InitWinSock())
    {
        return false;
    }

    if (!CreateListenSocket(port))
    {
        return false;
    }

    if (!InitBroadcastSocket())
    {
        return false;
    }

    m_running = true;
    m_broadcastRunning = true;
    m_broadcastThread = thread(&Server::BroadcastLoop, this);
    cout << "Server started on port: " << port << endl;
    return true;
}

void Server::Run()
{
    while (m_running)
    {
        cout << "Waiting for client connection..." << endl;

        sockaddr_in clientAddr;
        int clientAddrLen = sizeof(clientAddr);

        SOCKET clientSocket = accept(m_listenSocket, (sockaddr*)&clientAddr, &clientAddrLen);
        if (clientSocket == INVALID_SOCKET)
        {
            cout << "accept failed, error: " << WSAGetLastError() << endl;
            continue;
        }

        cout << "Client connected" << endl;

        thread clientThread(&Server::HandleClient, this, clientSocket);
        clientThread.detach();
    }
}

bool Server::RequireLogin(const string& currentUser, Message& outReply) const
{
    if (currentUser.empty())
    {
        outReply = MessageUtil::Create(MessageTypes::Error, { "NOT_LOGIN" });
        return false;
    }

    return true;
}

shared_ptr<BattleRoom> Server::RequireRoom(SOCKET clientSocket)
{
    return m_matchManager.GetBattleRoomByPlayer(clientSocket);
}

string Server::JoinWithComma(const vector<string>& values) const
{
    string result;

    for (size_t i = 0; i < values.size(); ++i)
    {
        if (i > 0)
        {
            result += ",";
        }
        result += values[i];
    }

    return result;
}

Message Server::BuildSupportedModesMessage() const
{
    vector<string> modes = m_matchManager.GetSupportedModes();

    return MessageUtil::Create(
        MessageTypes::GameMode,
        {
            "SERVER_SUPPORTED_MODES",
            JoinWithComma(modes)
        }
    );
}

Message Server::BuildCurrentModeMessage(shared_ptr<BattleRoom> room) const
{
    if (room == nullptr)
    {
        return MessageUtil::Create(MessageTypes::Error, { "NOT_IN_ROOM" });
    }

    return MessageUtil::Create(
        MessageTypes::GameMode,
        {
            "CURRENT_ROOM_MODE",
            room->GetModeName()
        }
    );
}

Message Server::BuildCurrentGameConfigMessage(shared_ptr<BattleRoom> room) const
{
    if (room == nullptr)
    {
        return MessageUtil::Create(MessageTypes::Error, { "NOT_IN_ROOM" });
    }

    vector<string> actions = room->GetSupportedActions();

    return MessageUtil::Create(
        MessageTypes::GameConfig,
        {
            room->GetModeName(),
            room->GetSessionType(),
            to_string(room->GetPlayerCount()),
            to_string(room->GetMaxPlayers()),
            JoinWithComma(actions)
        }
    );
}

Message Server::HandleSystemMessage(SOCKET clientSocket, string& currentUser, const Message& msg)
{
    if (msg.type == MessageTypes::Ping)
    {
        return MessageUtil::Create(MessageTypes::Pong, { "server_ok" });
    }

    if (msg.type == MessageTypes::SyncBind)
    {
        return HandleSyncBind(clientSocket, msg);
    }

    if (msg.type == MessageTypes::Quit)
    {
        if (!currentUser.empty())
        {
            m_userManager.LogoutUser(currentUser);
            currentUser.clear();
        }

        return MessageUtil::Create(MessageTypes::Ok, { "QUIT" });
    }

    return MessageUtil::Create(MessageTypes::Error, { "UNKNOWN_SYSTEM_COMMAND" });
}

Message Server::HandleAccountMessage(SOCKET clientSocket, string& currentUser, const Message& msg)
{
    (void)clientSocket;

    if (msg.type == MessageTypes::Register)
    {
        if (msg.params.size() < 2)
        {
            return MessageUtil::Create(MessageTypes::Error, { "PARAM_ERROR" });
        }

        return m_userManager.RegisterUser(msg.params[0], msg.params[1]);
    }

    if (msg.type == MessageTypes::Login)
    {
        if (msg.params.size() < 2)
        {
            return MessageUtil::Create(MessageTypes::Error, { "PARAM_ERROR" });
        }

        Message reply = m_userManager.LoginUser(msg.params[0], msg.params[1]);
        if (reply.type == MessageTypes::Ok)
        {
            currentUser = msg.params[0];
        }

        return reply;
    }

    if (msg.type == MessageTypes::Logout)
    {
        Message reply;
        if (!RequireLogin(currentUser, reply))
        {
            return reply;
        }

        m_userManager.LogoutUser(currentUser);
        currentUser.clear();
        return MessageUtil::Create(MessageTypes::Ok, { "LOGOUT" });
    }

    if (msg.type == MessageTypes::Profile)
    {
        Message reply;
        if (!RequireLogin(currentUser, reply))
        {
            return reply;
        }

        return m_userManager.GetUserProfile(currentUser);
    }

    return MessageUtil::Create(MessageTypes::Error, { "UNKNOWN_ACCOUNT_COMMAND" });
}

Message Server::HandleMatchMessage(SOCKET clientSocket, const string& currentUser, const Message& msg)
{
    Message reply;
    if (!RequireLogin(currentUser, reply))
    {
        return reply;
    }

    if (msg.type == MessageTypes::Match)
    {
        string modeName = "STRATEGY_BATTLE_SAMPLE";

        if (!msg.params.empty() && !msg.params[0].empty())
        {
            modeName = msg.params[0];
        }

        MatchResult matchResult = m_matchManager.MatchPlayer(currentUser, clientSocket, modeName);

        if (matchResult.waiting)
        {
            return MessageUtil::Create(
                MessageTypes::Ok,
                {
                    "WAITING",
                    matchResult.modeName,
                    to_string(matchResult.teamSize)
                }
            );
        }

        if (matchResult.matched)
        {
            return MessageUtil::Create(
                MessageTypes::Ok,
                {
                    "MATCHED",
                    matchResult.roomId,
                    to_string(matchResult.playerIndex),
                    matchResult.opponentName,
                    matchResult.modeName,
                    to_string(matchResult.teamSize)
                }
            );
        }

        if (!matchResult.errorText.empty())
        {
            return MessageUtil::Create(MessageTypes::Error, { matchResult.errorText });
        }

        return MessageUtil::Create(MessageTypes::Error, { "MATCH_FAILED" });
    }

    if (msg.type == MessageTypes::CancelMatch || msg.type == "CANCELMATCH")
    {
        if (m_matchManager.CancelMatch(clientSocket))
        {
            return MessageUtil::Create(MessageTypes::Ok, { "MATCH_CANCELLED" });
        }

        return MessageUtil::Create(MessageTypes::Error, { "NOT_MATCHING" });
    }

    return MessageUtil::Create(MessageTypes::Error, { "UNKNOWN_MATCH_COMMAND" });
}

Message Server::HandleSessionMessage(SOCKET clientSocket, const string& currentUser, const Message& msg)
{
    Message reply;
    if (!RequireLogin(currentUser, reply))
    {
        return reply;
    }

    shared_ptr<BattleRoom> room = RequireRoom(clientSocket);

    if (msg.type == MessageTypes::SessionInfo)
    {
        if (room == nullptr)
        {
            return MessageUtil::Create(MessageTypes::Error, { "NOT_IN_ROOM" });
        }

        return room->GetSessionInfo(clientSocket);
    }

    if (msg.type == MessageTypes::SessionLeave)
    {
        if (room == nullptr)
        {
            return MessageUtil::Create(MessageTypes::Error, { "NOT_IN_ROOM" });
        }

        m_matchManager.RemovePlayer(clientSocket);
        return MessageUtil::Create(MessageTypes::Ok, { "SESSION_LEFT" });
    }

    if (msg.type == MessageTypes::SessionReady)
    {
        if (room == nullptr)
        {
            return MessageUtil::Create(MessageTypes::Error, { "NOT_IN_ROOM" });
        }

        return MessageUtil::Create(MessageTypes::Ok, { "READY_ACCEPTED" });
    }

    if (msg.type == MessageTypes::SessionJoin)
    {
        return MessageUtil::Create(MessageTypes::Error, { "DIRECT_JOIN_UNSUPPORTED" });
    }

    if (msg.type == MessageTypes::SessionCreate)
    {
        return MessageUtil::Create(MessageTypes::Error, { "DIRECT_CREATE_UNSUPPORTED" });
    }

    return MessageUtil::Create(MessageTypes::Error, { "UNKNOWN_SESSION_COMMAND" });
}

Message Server::HandleGameMessage(SOCKET clientSocket, const string& currentUser, const Message& msg)
{
    Message reply;
    if (!RequireLogin(currentUser, reply))
    {
        return reply;
    }

    shared_ptr<BattleRoom> room = RequireRoom(clientSocket);

    if (msg.type == MessageTypes::GameMode)
    {
        if (!msg.params.empty() && msg.params[0] == "LIST")
        {
            return BuildSupportedModesMessage();
        }

        if (room == nullptr)
        {
            return MessageUtil::Create(MessageTypes::Error, { "NOT_IN_ROOM" });
        }

        return BuildCurrentModeMessage(room);
    }

    if (msg.type == MessageTypes::GameConfig)
    {
        if (room == nullptr)
        {
            return MessageUtil::Create(MessageTypes::Error, { "NOT_IN_ROOM" });
        }

        return BuildCurrentGameConfigMessage(room);
    }

    if (room == nullptr)
    {
        return MessageUtil::Create(MessageTypes::Error, { "NOT_IN_ROOM" });
    }

    if (msg.type == MessageTypes::GameAction)
    {
        if (msg.params.empty())
        {
            return MessageUtil::Create(MessageTypes::Error, { "PARAM_ERROR" });
        }

        string actionType = msg.params[0];
        vector<string> actionParams(msg.params.begin() + 1, msg.params.end());
        return room->HandleGameCommand(clientSocket, actionType, actionParams);
    }

    if (msg.type == MessageTypes::GameState || msg.type == MessageTypes::GameSnapshot)
    {
        return room->HandleGameCommand(clientSocket, msg.type, msg.params);
    }

    if (msg.type == MessageTypes::GameCommand)
    {
        if (msg.params.empty())
        {
            return MessageUtil::Create(MessageTypes::Error, { "PARAM_ERROR" });
        }

        string commandType = msg.params[0];
        vector<string> commandParams(msg.params.begin() + 1, msg.params.end());
        return room->HandleGameCommand(clientSocket, commandType, commandParams);
    }

    if (msg.type == MessageTypes::GameEvent)
    {
        return MessageUtil::Create(MessageTypes::Error, { "PUSH_EVENT_UNSUPPORTED" });
    }

    return MessageUtil::Create(MessageTypes::Error, { "UNKNOWN_GAME_COMMAND" });
}

Message Server::HandleLegacyGameMessage(SOCKET clientSocket, const string& currentUser, const Message& msg)
{
    Message reply;
    if (!RequireLogin(currentUser, reply))
    {
        return reply;
    }

    shared_ptr<BattleRoom> room = RequireRoom(clientSocket);
    if (room == nullptr)
    {
        return MessageUtil::Create(MessageTypes::Error, { "NOT_IN_ROOM" });
    }

    if (msg.type == MessageTypes::Summon)
    {
        if (msg.params.empty())
        {
            return MessageUtil::Create(MessageTypes::Error, { "PARAM_ERROR" });
        }

        return room->Summon(clientSocket, msg.params[0]);
    }

    if (msg.type == MessageTypes::State)
    {
        return room->GetState(clientSocket);
    }

    if (msg.type == MessageTypes::UEState)
    {
        return room->GetUEState(clientSocket);
    }

    return MessageUtil::Create(MessageTypes::Error, { "UNKNOWN_LEGACY_GAME_COMMAND" });
}

Message Server::ProcessMessage(SOCKET clientSocket, string& currentUser, const Message& msg)
{
    if (msg.type.empty())
    {
        return MessageUtil::Create(MessageTypes::Error, { "EMPTY_COMMAND" });
    }

    if (MessageUtil::IsSystemMessage(msg.type))
    {
        return HandleSystemMessage(clientSocket, currentUser, msg);
    }

    if (MessageUtil::IsAccountMessage(msg.type))
    {
        return HandleAccountMessage(clientSocket, currentUser, msg);
    }

    if (MessageUtil::IsSessionMessage(msg.type))
    {
        // MATCH / CANCEL_MATCH 在语义上属于会话入口，这里统一从会话层分流
        if (msg.type == MessageTypes::Match || msg.type == MessageTypes::CancelMatch || msg.type == "CANCELMATCH")
        {
            return HandleMatchMessage(clientSocket, currentUser, msg);
        }

        return HandleSessionMessage(clientSocket, currentUser, msg);
    }

    if (MessageUtil::IsGameMessage(msg.type))
    {
        return HandleGameMessage(clientSocket, currentUser, msg);
    }

    if (MessageUtil::IsLegacyGameMessage(msg.type))
    {
        return HandleLegacyGameMessage(clientSocket, currentUser, msg);
    }

    return MessageUtil::Create(MessageTypes::Error, { "UNKNOWN_COMMAND" });
}

Message Server::HandleSyncBind(SOCKET clientSocket, const Message& msg)
{
    if (msg.params.empty())
    {
        return MessageUtil::Create(MessageTypes::Error, { "PARAM_ERROR" });
    }

    int port = atoi(msg.params[0].c_str());
    if (port <= 0 || port > 65535)
    {
        return MessageUtil::Create(MessageTypes::Error, { "PARAM_ERROR" });
    }

    sockaddr_in peerAddr{};
    int peerAddrLen = sizeof(peerAddr);
    if (getpeername(clientSocket, reinterpret_cast<sockaddr*>(&peerAddr), &peerAddrLen) == SOCKET_ERROR)
    {
        return MessageUtil::Create(MessageTypes::Error, { "SYNC_BIND_FAILED" });
    }

    peerAddr.sin_port = htons(static_cast<unsigned short>(port));

    {
        lock_guard<mutex> lock(m_broadcastMutex);
        m_broadcastTargets[clientSocket] = peerAddr;
    }

    return MessageUtil::Create(MessageTypes::Ok, { "SYNC_BOUND", to_string(port) });
}

void Server::RemoveBroadcastSubscription(SOCKET clientSocket)
{
    lock_guard<mutex> lock(m_broadcastMutex);
    m_broadcastTargets.erase(clientSocket);
}

sockaddr_in Server::BuildLocalUEEndpoint() const
{
    sockaddr_in ueAddr{};
    ueAddr.sin_family = AF_INET;
    ueAddr.sin_port = htons(40002);
    inet_pton(AF_INET, "127.0.0.1", &ueAddr.sin_addr);
    return ueAddr;
}

void Server::BroadcastLoop()
{
    constexpr auto BroadcastInterval = chrono::milliseconds(50);

    while (m_broadcastRunning)
    {
        vector<shared_ptr<BattleRoom>> rooms = m_matchManager.GetActiveRooms();

        for (auto& room : rooms)
        {
            if (room != nullptr)
            {
                BroadcastRoomState(room);
            }
        }

        this_thread::sleep_for(BroadcastInterval);
    }
}

void Server::BroadcastRoomState(shared_ptr<BattleRoom> room)
{
    vector<pair<SOCKET, sockaddr_in>> targets;

    {
        lock_guard<mutex> lock(m_broadcastMutex);
        for (const auto& pair : m_broadcastTargets)
        {
            targets.push_back(pair);
        }
    }

    for (const auto& target : targets)
    {
        if (!room->HasPlayer(target.first))
        {
            continue;
        }

        Message stateMsg = room->GetBroadcastState(target.first);
        if (stateMsg.type == MessageTypes::UEState || stateMsg.type == MessageTypes::End)
        {
            SendUdpText(target.second, MessageUtil::Build(stateMsg));
        }
    }

    Message ueMsg = room->GetBroadcastStateForPlayerIndex(0);
    if (ueMsg.type == MessageTypes::UEState || ueMsg.type == MessageTypes::End)
    {
        SendUdpText(BuildLocalUEEndpoint(), MessageUtil::Build(ueMsg));
    }
}

void Server::HandleClient(SOCKET clientSocket)
{
    string currentUser;

    while (true)
    {
        string text = RecvText(clientSocket);
        if (text.empty())
        {
            if (!currentUser.empty())
            {
                m_userManager.LogoutUser(currentUser);
            }

            m_matchManager.RemovePlayer(clientSocket);
            RemoveBroadcastSubscription(clientSocket);
            break;
        }

        cout << "Received: " << text << endl;

        Message msg = MessageUtil::Parse(text);
        Message reply = ProcessMessage(clientSocket, currentUser, msg);

        if (msg.type == MessageTypes::Quit && reply.type == MessageTypes::Ok)
        {
            SendText(clientSocket, MessageUtil::Build(reply));
            m_matchManager.RemovePlayer(clientSocket);
            RemoveBroadcastSubscription(clientSocket);
            break;
        }

        SendText(clientSocket, MessageUtil::Build(reply));
    }

    closesocket(clientSocket);
    cout << "Client disconnected" << endl;
}

bool Server::SendText(SOCKET clientSocket, const string& text)
{
    lock_guard<mutex> lock(m_sendMutex);

    string data = text + "\n";
    int result = send(clientSocket, data.c_str(), (int)data.size(), 0);

    if (result == SOCKET_ERROR)
    {
        return false;
    }

    return true;
}

bool Server::SendUdpText(const sockaddr_in& targetAddr, const string& text)
{
    if (m_udpSocket == INVALID_SOCKET)
    {
        return false;
    }

    string data = text + "\n";
    int result = sendto(
        m_udpSocket,
        data.c_str(),
        static_cast<int>(data.size()),
        0,
        reinterpret_cast<const sockaddr*>(&targetAddr),
        sizeof(targetAddr));

    return result != SOCKET_ERROR;
}

string Server::RecvText(SOCKET clientSocket)
{
    string result;
    char ch = '\0';

    while (true)
    {
        int recvLen = recv(clientSocket, &ch, 1, 0);

        if (recvLen <= 0)
        {
            return "";
        }

        if (ch == '\n')
        {
            break;
        }

        result += ch;
    }

    return result;
}
