#include "Client.h"
#include "Message.h"
#include <iostream>
#include <sstream>
#include <fstream>
#include <chrono>
#include <cstdio>
#include <conio.h>
#include <cctype>

using namespace std;

namespace
{
    string ReadPasswordMasked()
    {
        string password;

        while (true)
        {
            int ch = _getch();

            if (ch == '\r')
            {
                cout << endl;
                break;
            }

            if (ch == '\b')
            {
                if (!password.empty())
                {
                    password.pop_back();
                    cout << "\b \b";
                }
                continue;
            }

            if (ch == 0 || ch == 224)
            {
                _getch();
                continue;
            }

            if (isprint(static_cast<unsigned char>(ch)))
            {
                password += static_cast<char>(ch);
                cout << '*';
            }
        }

        return password;
    }
}

Client::Client()
{
    m_socket = INVALID_SOCKET;
    m_udpSocket = INVALID_SOCKET;
    m_connected = false;
    m_running = false;
    m_loggedIn = false;
    m_matched = false;
    m_username = "";
    m_currentModeName = "STRATEGY_BATTLE_SAMPLE";
    m_currentRoomId = "";
    m_playerIndex = 0;
    m_pollingUE = false;
    m_receivingBroadcast = false;
    m_udpPort = 0;
}

Client::~Client()
{
    StopUEPolling();
    StopBroadcastReceiver();

    if (m_socket != INVALID_SOCKET)
    {
        closesocket(m_socket);
        m_socket = INVALID_SOCKET;
    }

    if (m_udpSocket != INVALID_SOCKET)
    {
        closesocket(m_udpSocket);
        m_udpSocket = INVALID_SOCKET;
    }

    WSACleanup();
}

bool Client::InitWinSock()
{
    WSADATA wsaData;
    int result = WSAStartup(MAKEWORD(2, 2), &wsaData);

    if (result != 0)
    {
        cout << "WSAStartup 失败，错误码: " << result << endl;
        return false;
    }

    return true;
}

bool Client::InitBroadcastSocket()
{
    m_udpSocket = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (m_udpSocket == INVALID_SOCKET)
    {
        cout << "创建UDP同步套接字失败" << endl;
        return false;
    }

    DWORD timeoutMs = 200;
    setsockopt(m_udpSocket, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&timeoutMs), sizeof(timeoutMs));

    sockaddr_in localAddr{};
    localAddr.sin_family = AF_INET;
    localAddr.sin_addr.s_addr = htonl(INADDR_ANY);
    localAddr.sin_port = 0;

    if (bind(m_udpSocket, reinterpret_cast<sockaddr*>(&localAddr), sizeof(localAddr)) == SOCKET_ERROR)
    {
        cout << "绑定UDP同步端口失败，错误码: " << WSAGetLastError() << endl;
        return false;
    }

    sockaddr_in boundAddr{};
    int boundLen = sizeof(boundAddr);
    if (getsockname(m_udpSocket, reinterpret_cast<sockaddr*>(&boundAddr), &boundLen) == SOCKET_ERROR)
    {
        cout << "读取UDP同步端口失败" << endl;
        return false;
    }

    m_udpPort = ntohs(boundAddr.sin_port);
    return true;
}

bool Client::RegisterBroadcastEndpoint()
{
    if (m_udpPort == 0)
    {
        return false;
    }

    Message msg = MessageUtil::Create(MessageTypes::SyncBind, { to_string(m_udpPort) });
    string reply = Request(MessageUtil::Build(msg));
    Message replyMsg = MessageUtil::Parse(reply);

    return replyMsg.type == MessageTypes::Ok &&
        !replyMsg.params.empty() &&
        replyMsg.params[0] == "SYNC_BOUND";
}

bool Client::Connect(const string& ip, unsigned short port)
{
    if (!InitWinSock())
    {
        return false;
    }

    m_socket = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (m_socket == INVALID_SOCKET)
    {
        cout << "创建套接字失败" << endl;
        return false;
    }

    sockaddr_in serverAddr;
    serverAddr.sin_family = AF_INET;
    serverAddr.sin_port = htons(port);
    inet_pton(AF_INET, ip.c_str(), &serverAddr.sin_addr);

    if (connect(m_socket, (sockaddr*)&serverAddr, sizeof(serverAddr)) == SOCKET_ERROR)
    {
        cout << "连接服务器失败，错误码: " << WSAGetLastError() << endl;
        return false;
    }

    m_connected = true;
    m_running = true;

    if (!InitBroadcastSocket())
    {
        return false;
    }

    if (RegisterBroadcastEndpoint())
    {
        StartBroadcastReceiver();
        cout << "服务器主动同步通道已建立，客户端UDP端口: " << m_udpPort << endl;
    }
    else
    {
        cout << "服务器主动同步通道建立失败，仍可使用手动命令" << endl;
    }

    cout << "连接服务器成功" << endl;
    return true;
}

bool Client::SendText(const string& text)
{
    string data = text + "\n";
    int result = send(m_socket, data.c_str(), (int)data.size(), 0);

    if (result == SOCKET_ERROR)
    {
        return false;
    }

    return true;
}

string Client::RecvText()
{
    string result;
    char ch = '\0';

    while (true)
    {
        int recvLen = recv(m_socket, &ch, 1, 0);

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

string Client::Request(const string& text)
{
    lock_guard<mutex> lock(m_socketMutex);

    if (!SendText(text))
    {
        return "";
    }

    return RecvText();
}

void Client::StartUEPolling()
{
    // UE 同步已迁移到服务端主动 UDP 广播；保留函数避免影响旧菜单流程。
    m_pollingUE = false;
}

void Client::StopUEPolling()
{
    m_pollingUE = false;

    if (m_uePollingThread.joinable())
    {
        m_uePollingThread.join();
    }
}

void Client::UEPollingLoop()
{
    constexpr auto PollInterval = chrono::milliseconds(16);
    auto nextPollTime = chrono::steady_clock::now();

    while (m_pollingUE && m_connected && m_loggedIn && m_matched)
    {
        Message msg = MessageUtil::Create(MessageTypes::UEState, {});
        string reply = Request(MessageUtil::Build(msg));

        if (reply.empty())
        {
            cout << endl << "UE轮询检测到服务器断开连接" << endl;
            m_connected = false;
            m_running = false;
            m_loggedIn = false;
            m_matched = false;
            m_pollingUE = false;
            break;
        }

        Message replyMsg = MessageUtil::Parse(reply);
        if (replyMsg.type == MessageTypes::UEState)
        {
            SaveBattleStateToFile(reply);
        }
        else if (replyMsg.type == MessageTypes::End)
        {
            m_matched = false;
            m_pollingUE = false;
            ClearBattleStateFile();
            m_currentRoomId = "";
            m_playerIndex = 0;
            break;
        }

        nextPollTime += PollInterval;
        this_thread::sleep_until(nextPollTime);
    }
}

void Client::StartBroadcastReceiver()
{
    if (m_receivingBroadcast)
    {
        return;
    }

    if (m_broadcastThread.joinable())
    {
        m_broadcastThread.join();
    }

    m_receivingBroadcast = true;
    m_broadcastThread = thread(&Client::BroadcastReceiverLoop, this);
}

void Client::StopBroadcastReceiver()
{
    m_receivingBroadcast = false;

    if (m_broadcastThread.joinable())
    {
        m_broadcastThread.join();
    }
}

void Client::BroadcastReceiverLoop()
{
    char buffer[4096];

    while (m_receivingBroadcast && m_connected)
    {
        sockaddr_in fromAddr{};
        int fromLen = sizeof(fromAddr);
        int recvLen = recvfrom(
            m_udpSocket,
            buffer,
            sizeof(buffer) - 1,
            0,
            reinterpret_cast<sockaddr*>(&fromAddr),
            &fromLen);

        if (recvLen <= 0)
        {
            continue;
        }

        buffer[recvLen] = '\0';
        string text(buffer);
        while (!text.empty() && (text.back() == '\n' || text.back() == '\r'))
        {
            text.pop_back();
        }

        Message msg = MessageUtil::Parse(text);
        if (msg.type == MessageTypes::UEState)
        {
            continue;
        }

        if (msg.type == MessageTypes::End)
        {
            if (!m_matched)
            {
                continue;
            }

            m_matched = false;
            m_currentRoomId = "";
            m_playerIndex = 0;
            cout << endl << "服务器广播: 当前会话已结束" << endl;
        }
    }
}

vector<string> Client::Split(const string& text, char delim)
{
    vector<string> result;
    stringstream ss(text);
    string item;

    while (getline(ss, item, delim))
    {
        result.push_back(item);
    }

    return result;
}

string Client::GetUnitDisplayName(const string& typeName)
{
    if (typeName == "TANK") return "坦克";
    if (typeName == "WARRIOR") return "战士";
    if (typeName == "ARCHER") return "弓箭手";
    if (typeName == "KNIGHT") return "骑士";
    if (typeName == "HEALER") return "治疗者";
    return typeName;
}

string Client::GetFriendlyModeName(const string& modeName)
{
    if (modeName == "STRATEGY_BATTLE_SAMPLE" || modeName == "DEFAULT" || modeName == "STRATEGY")
    {
        return "策略对战示例模式";
    }
    if (modeName == "RACING_DUEL_SAMPLE" || modeName == "RACING")
    {
        return "竞速对决示例模式";
    }
    if (modeName == "SERVER_SUPPORTED_MODES")
    {
        return "服务器支持模式列表";
    }
    if (modeName == "CURRENT_ROOM_MODE")
    {
        return "当前房间模式";
    }

    return modeName;
}

string Client::GetFriendlyActionName(const string& actionName)
{
    if (actionName == MessageTypes::Summon || actionName == "SPAWN") return "召唤";
    if (actionName == "BOOST") return "冲刺";
    if (actionName == MessageTypes::State || actionName == MessageTypes::GameState || actionName == "STATUS") return "获取当前状态";
    if (actionName == MessageTypes::UEState) return "获取UE状态";
    if (actionName == MessageTypes::SessionInfo) return "获取会话信息";
    if (actionName == MessageTypes::GameConfig) return "获取游戏配置";
    if (actionName == MessageTypes::GameMode) return "获取模式信息";
    return actionName;
}

string Client::GetBattleStateFilePath() const
{
    return "BattleState.txt";
}

bool Client::IsStrategyMode() const
{
    return m_currentModeName == "STRATEGY_BATTLE_SAMPLE" ||
        m_currentModeName == "DEFAULT" ||
        m_currentModeName == "STRATEGY";
}

bool Client::IsRacingMode() const
{
    return m_currentModeName == "RACING_DUEL_SAMPLE" ||
        m_currentModeName == "RACING";
}

void Client::PrintUnitsBlock(const string& title, const string& unitsText)
{
    cout << title << endl;

    if (unitsText == "NONE" || unitsText.empty())
    {
        cout << "  无单位" << endl;
        return;
    }

    vector<string> unitList = Split(unitsText, ';');
    cout << "  单位数量: " << unitList.size() << endl;

    for (auto& unitText : unitList)
    {
        vector<string> fields = Split(unitText, ':');

        if (fields.size() < 4)
        {
            cout << "  " << unitText << endl;
            continue;
        }

        cout << "  [ID " << fields[0] << "] "
            << GetUnitDisplayName(fields[1])
            << "  血量:" << fields[2]
            << "  位置:" << fields[3]
            << endl;
    }
}

void Client::PrintModeList(const string& modesText)
{
    vector<string> modes = Split(modesText, ',');
    if (modes.empty())
    {
        cout << "  无可用模式" << endl;
        return;
    }

    for (size_t i = 0; i < modes.size(); ++i)
    {
        cout << "  " << (i + 1) << ". " << GetFriendlyModeName(modes[i]) << " (" << modes[i] << ")" << endl;
    }
}

void Client::PrintActionsList(const string& actionsText)
{
    vector<string> actions = Split(actionsText, ',');
    if (actions.empty())
    {
        cout << "  无动作" << endl;
        return;
    }

    for (size_t i = 0; i < actions.size(); ++i)
    {
        cout << "  " << (i + 1) << ". " << GetFriendlyActionName(actions[i]) << " (" << actions[i] << ")" << endl;
    }
}

void Client::PrintParticipants(const string& participantsText)
{
    if (participantsText.empty())
    {
        cout << "其他参与者: 无" << endl;
        return;
    }

    vector<string> names = Split(participantsText, ',');
    cout << "其他参与者:" << endl;

    for (size_t i = 0; i < names.size(); ++i)
    {
        if (!names[i].empty())
        {
            cout << "  - " << names[i] << endl;
        }
    }
}

void Client::ShowWelcomeMenu()
{
    cout << endl;
    cout << "========== 欢迎界面 ==========" << endl;
    cout << "1. 注册" << endl;
    cout << "2. 登录" << endl;
    cout << "0. 退出" << endl;
    cout << "请输入选项: ";
}

void Client::ShowLobbyMenu()
{
    cout << endl;
    cout << "========== 游戏大厅 ==========" << endl;
    cout << "当前用户: " << m_username << endl;
    cout << "当前默认模式: " << GetFriendlyModeName(m_currentModeName) << " (" << m_currentModeName << ")" << endl;
    cout << "1. 查看个人信息" << endl;
    cout << "2. 查看服务器支持的模式" << endl;
    cout << "3. 开始匹配" << endl;
    cout << "0. 退出" << endl;
    cout << "请输入选项: ";
}

void Client::ShowBattleMenu()
{
    cout << endl;
    cout << "========== 会话进行中 ==========" << endl;
    cout << "当前用户: " << m_username << endl;
    cout << "当前模式: " << GetFriendlyModeName(m_currentModeName) << " (" << m_currentModeName << ")" << endl;
    cout << "当前房间: " << m_currentRoomId << endl;
    cout << "我的席位编号: " << m_playerIndex << endl;
    cout << "1. 查看当前状态" << endl;

    if (IsStrategyMode())
    {
        cout << "2. 召唤坦克(TANK)" << endl;
        cout << "3. 召唤战士(WARRIOR)" << endl;
        cout << "4. 召唤弓箭手(ARCHER)" << endl;
        cout << "5. 召唤骑士(KNIGHT)" << endl;
        cout << "6. 召唤治疗者(HEALER)" << endl;
        cout << "7. 手动获取UE状态" << endl;
        cout << "8. 查看会话信息" << endl;
        cout << "9. 查看当前房间模式" << endl;
        cout << "10. 查看当前游戏配置" << endl;
        cout << "11. 发送通用游戏动作" << endl;
        cout << "0. 退出" << endl;
        cout << "请输入选项: ";
        return;
    }

    if (IsRacingMode())
    {
        cout << "2. 执行冲刺(BOOST)" << endl;
        cout << "3. 手动获取UE状态" << endl;
        cout << "4. 查看会话信息" << endl;
        cout << "5. 查看当前房间模式" << endl;
        cout << "6. 查看当前游戏配置" << endl;
        cout << "7. 发送通用游戏动作" << endl;
        cout << "0. 退出" << endl;
        cout << "请输入选项: ";
        return;
    }

    cout << "2. 查看会话信息" << endl;
    cout << "3. 查看当前房间模式" << endl;
    cout << "4. 查看当前游戏配置" << endl;
    cout << "5. 发送通用游戏动作" << endl;
    cout << "0. 退出" << endl;
    cout << "请输入选项: ";
}

void Client::HandleWelcomeMenu()
{
    ShowWelcomeMenu();

    string choice;
    getline(cin, choice);

    if (choice == "1")
    {
        DoRegister();
    }
    else if (choice == "2")
    {
        DoLogin();
    }
    else if (choice == "0")
    {
        DoQuit();
    }
    else
    {
        cout << "无效选项，请重新输入" << endl;
    }
}

void Client::HandleLobbyMenu()
{
    ShowLobbyMenu();

    string choice;
    getline(cin, choice);

    if (choice == "1")
    {
        DoProfile();
    }
    else if (choice == "2")
    {
        DoShowSupportedModes();
    }
    else if (choice == "3")
    {
        DoMatch();
    }
    else if (choice == "0")
    {
        DoQuit();
    }
    else
    {
        cout << "无效选项，请重新输入" << endl;
    }
}

void Client::HandleBattleMenu()
{
    ShowBattleMenu();

    string choice;
    getline(cin, choice);

    if (IsStrategyMode())
    {
        if (choice == "1") DoGameState();
        else if (choice == "2") DoLegacySummon("TANK");
        else if (choice == "3") DoLegacySummon("WARRIOR");
        else if (choice == "4") DoLegacySummon("ARCHER");
        else if (choice == "5") DoLegacySummon("KNIGHT");
        else if (choice == "6") DoLegacySummon("HEALER");
        else if (choice == "7") DoUEState();
        else if (choice == "8") DoSessionInfo();
        else if (choice == "9") DoCurrentMode();
        else if (choice == "10") DoGameConfig();
        else if (choice == "11") DoGenericGameAction();
        else if (choice == "0") DoQuit();
        else cout << "无效选项，请重新输入" << endl;
        return;
    }

    if (IsRacingMode())
    {
        if (choice == "1") DoGameState();
        else if (choice == "2") DoRacingBoost();
        else if (choice == "3") DoUEState();
        else if (choice == "4") DoSessionInfo();
        else if (choice == "5") DoCurrentMode();
        else if (choice == "6") DoGameConfig();
        else if (choice == "7") DoGenericGameAction();
        else if (choice == "0") DoQuit();
        else cout << "无效选项，请重新输入" << endl;
        return;
    }

    if (choice == "1") DoGameState();
    else if (choice == "2") DoSessionInfo();
    else if (choice == "3") DoCurrentMode();
    else if (choice == "4") DoGameConfig();
    else if (choice == "5") DoGenericGameAction();
    else if (choice == "0") DoQuit();
    else cout << "无效选项，请重新输入" << endl;
}

void Client::DoRegister()
{
    string username;
    string password;

    cout << "请输入注册用户名: ";
    getline(cin, username);

    cout << "请输入注册密码: ";
    getline(cin, password);

    Message msg = MessageUtil::Create(MessageTypes::Register, { username, password });
    string reply = Request(MessageUtil::Build(msg));

    if (reply.empty())
    {
        cout << "服务器已断开连接" << endl;
        m_connected = false;
        m_running = false;
        return;
    }

    PrintReply(reply);
}

void Client::DoLogin()
{
    string username;
    string password;

    cout << "请输入登录用户名: ";
    getline(cin, username);

    cout << "请输入登录密码: ";
    password = ReadPasswordMasked();

    Message msg = MessageUtil::Create(MessageTypes::Login, { username, password });
    string reply = Request(MessageUtil::Build(msg));

    if (reply.empty())
    {
        cout << "服务器已断开连接" << endl;
        m_connected = false;
        m_running = false;
        return;
    }

    PrintReply(reply);

    Message replyMsg = MessageUtil::Parse(reply);
    if (replyMsg.type == MessageTypes::Ok && !replyMsg.params.empty() && replyMsg.params[0] == "LOGIN")
    {
        m_loggedIn = true;
        m_username = username;
        cout << "已进入游戏大厅" << endl;
    }
}

void Client::DoProfile()
{
    if (!m_loggedIn)
    {
        cout << "请先登录" << endl;
        return;
    }

    Message msg = MessageUtil::Create(MessageTypes::Profile, {});
    string reply = Request(MessageUtil::Build(msg));

    if (reply.empty())
    {
        cout << "服务器已断开连接" << endl;
        m_connected = false;
        m_running = false;
        return;
    }

    PrintReply(reply);
}

void Client::DoShowSupportedModes()
{
    if (!m_loggedIn)
    {
        cout << "请先登录" << endl;
        return;
    }

    Message msg = MessageUtil::Create(MessageTypes::GameMode, { "LIST" });
    string reply = Request(MessageUtil::Build(msg));

    if (reply.empty())
    {
        cout << "服务器已断开连接" << endl;
        m_connected = false;
        m_running = false;
        return;
    }

    PrintReply(reply);
}

void Client::DoMatch()
{
    if (!m_loggedIn)
    {
        cout << "请先登录" << endl;
        return;
    }

    cout << "请输入模式名，直接回车使用默认模式(" << m_currentModeName << "): ";
    string modeName;
    getline(cin, modeName);

    if (modeName.empty())
    {
        modeName = m_currentModeName;
    }

    Message msg = MessageUtil::Create(MessageTypes::Match, { modeName });
    string reply = Request(MessageUtil::Build(msg));

    if (reply.empty())
    {
        cout << "服务器已断开连接" << endl;
        m_connected = false;
        m_running = false;
        return;
    }

    PrintReply(reply);

    Message replyMsg = MessageUtil::Parse(reply);
    const auto matchStartTime = chrono::steady_clock::now();
    auto nextPollTime = matchStartTime + chrono::milliseconds(500);
    int lastShownSeconds = -1;

    while (replyMsg.type == MessageTypes::Ok && !replyMsg.params.empty() && replyMsg.params[0] == "WAITING")
    {
        const auto now = chrono::steady_clock::now();
        const int elapsedSeconds = static_cast<int>(chrono::duration_cast<chrono::seconds>(now - matchStartTime).count()) + 1;

        if (elapsedSeconds != lastShownSeconds)
        {
            cout << "\r匹配中: " << elapsedSeconds << "s，按空格取消匹配" << flush;
            lastShownSeconds = elapsedSeconds;
        }

        if (_kbhit())
        {
            const int ch = _getch();
            if (ch == ' ')
            {
                cout << endl;

                Message cancelMsg = MessageUtil::Create(MessageTypes::CancelMatch, {});
                string cancelReply = Request(MessageUtil::Build(cancelMsg));

                if (cancelReply.empty())
                {
                    cout << "服务器已断开连接" << endl;
                    m_connected = false;
                    m_running = false;
                    return;
                }

                PrintReply(cancelReply);
                return;
            }

            if (ch == 0 || ch == 224)
            {
                _getch();
            }
        }

        if (now < nextPollTime)
        {
            this_thread::sleep_for(chrono::milliseconds(100));
            continue;
        }

        reply = Request(MessageUtil::Build(msg));

        if (reply.empty())
        {
            cout << endl;
            cout << "服务器已断开连接" << endl;
            m_connected = false;
            m_running = false;
            return;
        }

        cout << endl;
        PrintReply(reply);
        replyMsg = MessageUtil::Parse(reply);
        nextPollTime = chrono::steady_clock::now() + chrono::milliseconds(500);
    }

    if (replyMsg.type == MessageTypes::Ok && !replyMsg.params.empty() && replyMsg.params[0] == "MATCHED")
    {
        StopUEPolling();
        m_matched = true;

        if (replyMsg.params.size() >= 6)
        {
            m_currentRoomId = replyMsg.params[1];
            m_playerIndex = atoi(replyMsg.params[2].c_str());
            m_currentModeName = replyMsg.params[4];
        }

        cout << "你已进入会话，服务器会主动向客户端和UE广播状态。" << endl;
    }
}

void Client::DoSessionInfo()
{
    if (!m_loggedIn || !m_matched)
    {
        cout << "请先进入会话" << endl;
        return;
    }

    Message msg = MessageUtil::Create(MessageTypes::SessionInfo, {});
    string reply = Request(MessageUtil::Build(msg));

    if (reply.empty())
    {
        cout << "服务器已断开连接" << endl;
        m_connected = false;
        m_running = false;
        StopUEPolling();
        return;
    }

    PrintReply(reply);
}

void Client::DoCurrentMode()
{
    if (!m_loggedIn || !m_matched)
    {
        cout << "请先进入会话" << endl;
        return;
    }

    Message msg = MessageUtil::Create(MessageTypes::GameMode, {});
    string reply = Request(MessageUtil::Build(msg));

    if (reply.empty())
    {
        cout << "服务器已断开连接" << endl;
        m_connected = false;
        m_running = false;
        StopUEPolling();
        return;
    }

    PrintReply(reply);
}

void Client::DoGameConfig()
{
    if (!m_loggedIn || !m_matched)
    {
        cout << "请先进入会话" << endl;
        return;
    }

    Message msg = MessageUtil::Create(MessageTypes::GameConfig, {});
    string reply = Request(MessageUtil::Build(msg));

    if (reply.empty())
    {
        cout << "服务器已断开连接" << endl;
        m_connected = false;
        m_running = false;
        StopUEPolling();
        return;
    }

    PrintReply(reply);
}

void Client::DoGameState()
{
    if (!m_loggedIn || !m_matched)
    {
        cout << "请先进入会话" << endl;
        return;
    }

    Message msg = MessageUtil::Create(MessageTypes::State, {});
    string reply = Request(MessageUtil::Build(msg));

    if (reply.empty())
    {
        cout << "服务器已断开连接" << endl;
        m_connected = false;
        m_running = false;
        StopUEPolling();
        return;
    }

    PrintReply(reply);

    Message replyMsg = MessageUtil::Parse(reply);
    if (replyMsg.type == MessageTypes::End)
    {
        m_matched = false;
        StopUEPolling();
        ClearBattleStateFile();
        m_currentRoomId = "";
        m_playerIndex = 0;
        cout << "你已返回大厅，可重新匹配。" << endl;
    }
}

void Client::DoUEState()
{
    if (!m_loggedIn || !m_matched)
    {
        cout << "请先进入会话" << endl;
        return;
    }

    Message msg = MessageUtil::Create(MessageTypes::UEState, {});
    string reply = Request(MessageUtil::Build(msg));

    if (reply.empty())
    {
        cout << "服务器已断开连接" << endl;
        m_connected = false;
        m_running = false;
        StopUEPolling();
        return;
    }

    PrintReply(reply);

    Message replyMsg = MessageUtil::Parse(reply);
    if (replyMsg.type == MessageTypes::UEState)
    {
        cout << "已收到UE状态；正式同步由服务器直接广播到UE，客户端不再写入同步文件。" << endl;
    }
    else if (replyMsg.type == MessageTypes::End)
    {
        m_matched = false;
        StopUEPolling();
        ClearBattleStateFile();
        m_currentRoomId = "";
        m_playerIndex = 0;
        cout << "你已返回大厅，可重新匹配。" << endl;
    }
}

void Client::DoLegacySummon(const string& typeName)
{
    if (!m_loggedIn || !m_matched)
    {
        cout << "请先进入会话" << endl;
        return;
    }

    Message msg = MessageUtil::Create(MessageTypes::Summon, { typeName });
    string reply = Request(MessageUtil::Build(msg));

    if (reply.empty())
    {
        cout << "服务器已断开连接" << endl;
        m_connected = false;
        m_running = false;
        StopUEPolling();
        return;
    }

    PrintReply(reply);

    Message replyMsg = MessageUtil::Parse(reply);
    if (replyMsg.type == MessageTypes::End)
    {
        m_matched = false;
        StopUEPolling();
        ClearBattleStateFile();
        m_currentRoomId = "";
        m_playerIndex = 0;
        cout << "你已返回大厅，可重新匹配。" << endl;
    }
}

void Client::DoRacingBoost()
{
    if (!m_loggedIn || !m_matched)
    {
        cout << "请先进入会话" << endl;
        return;
    }

    Message msg = MessageUtil::Create(MessageTypes::GameAction, { "BOOST" });
    string reply = Request(MessageUtil::Build(msg));

    if (reply.empty())
    {
        cout << "服务器已断开连接" << endl;
        m_connected = false;
        m_running = false;
        StopUEPolling();
        return;
    }

    PrintReply(reply);

    Message replyMsg = MessageUtil::Parse(reply);
    if (replyMsg.type == MessageTypes::End)
    {
        m_matched = false;
        StopUEPolling();
        ClearBattleStateFile();
        m_currentRoomId = "";
        m_playerIndex = 0;
        cout << "你已返回大厅，可重新匹配。" << endl;
    }
}

void Client::DoGenericGameAction()
{
    if (!m_loggedIn || !m_matched)
    {
        cout << "请先进入会话" << endl;
        return;
    }

    string actionType;
    cout << "请输入通用动作类型，例如 SUMMON、STATE、UESTATE、SESSION_INFO: ";
    getline(cin, actionType);

    if (actionType.empty())
    {
        cout << "动作类型不能为空" << endl;
        return;
    }

    vector<string> params;
    while (true)
    {
        cout << "请输入参数，直接回车结束输入: ";
        string param;
        getline(cin, param);

        if (param.empty())
        {
            break;
        }

        params.push_back(param);
    }

    vector<string> payload;
    payload.push_back(actionType);
    for (const auto& p : params)
    {
        payload.push_back(p);
    }

    Message msg = MessageUtil::Create(MessageTypes::GameAction, payload);
    string reply = Request(MessageUtil::Build(msg));

    if (reply.empty())
    {
        cout << "服务器已断开连接" << endl;
        m_connected = false;
        m_running = false;
        StopUEPolling();
        return;
    }

    PrintReply(reply);

    Message replyMsg = MessageUtil::Parse(reply);
    if (replyMsg.type == MessageTypes::UEState)
    {
        cout << "已收到UE状态；正式同步由服务器直接广播到UE。" << endl;
    }
    else if (replyMsg.type == MessageTypes::End)
    {
        m_matched = false;
        StopUEPolling();
        ClearBattleStateFile();
        m_currentRoomId = "";
        m_playerIndex = 0;
    }
}

void Client::DoQuit()
{
    StopUEPolling();
    StopBroadcastReceiver();
    ClearBattleStateFile();

    if (!m_connected)
    {
        m_running = false;
        return;
    }

    Message msg = MessageUtil::Create(MessageTypes::Quit, {});
    string reply = Request(MessageUtil::Build(msg));

    if (!reply.empty())
    {
        PrintReply(reply);
    }

    m_connected = false;
    m_running = false;
    m_loggedIn = false;
    m_matched = false;
    m_username = "";
    m_currentRoomId = "";
    m_playerIndex = 0;
}

bool Client::SaveBattleStateToFile(const string& ueReply)
{
    (void)ueReply;
    return false;
}

void Client::ClearBattleStateFile()
{
    // 同步文件链路已停用；UE 现在直接接收服务端广播。
}

void Client::PrintReply(const string& reply)
{
    Message msg = MessageUtil::Parse(reply);

    if (msg.type == MessageTypes::Ok)
    {
        if (!msg.params.empty())
        {
            if (msg.params[0] == "REGISTER")
            {
                cout << "注册成功" << endl;
            }
            else if (msg.params[0] == "LOGIN")
            {
                cout << "登录成功" << endl;
            }
            else if (msg.params[0] == "LOGOUT")
            {
                cout << "已退出登录" << endl;
            }
            else if (msg.params[0] == "WAITING")
            {
                cout << "正在等待其他玩家加入..." << endl;
                if (msg.params.size() >= 3)
                {
                    cout << "模式: " << GetFriendlyModeName(msg.params[1]) << " (" << msg.params[1] << ")" << endl;
                    cout << "目标人数: " << msg.params[2] << endl;
                }
            }
            else if (msg.params[0] == "MATCH_CANCELLED")
            {
                cout << "已取消匹配" << endl;
            }
            else if (msg.params[0] == "MATCHED")
            {
                cout << "匹配成功" << endl;
                if (msg.params.size() >= 4)
                {
                    cout << "房间号: " << msg.params[1] << endl;
                    cout << "你的席位编号: " << msg.params[2] << endl;
                    cout << "其他参与者: " << msg.params[3] << endl;
                }
                if (msg.params.size() >= 6)
                {
                    cout << "模式: " << GetFriendlyModeName(msg.params[4]) << " (" << msg.params[4] << ")" << endl;
                    cout << "房间人数: " << msg.params[5] << endl;
                }
            }
            else if (msg.params[0] == "SUMMON")
            {
                if (msg.params.size() >= 2)
                {
                    cout << "召唤成功: " << GetUnitDisplayName(msg.params[1]) << endl;
                }
            }
            else if (msg.params[0] == "BOOST")
            {
                if (msg.params.size() >= 2)
                {
                    cout << "冲刺成功，当前位置: " << msg.params[1] << endl;
                }
                else
                {
                    cout << "冲刺成功" << endl;
                }
            }
            else if (msg.params[0] == "READY_ACCEPTED")
            {
                cout << "已记录准备状态" << endl;
            }
            else if (msg.params[0] == "SESSION_LEFT")
            {
                cout << "已离开会话" << endl;
                m_matched = false;
                m_currentRoomId = "";
                m_playerIndex = 0;
            }
            else if (msg.params[0] == "QUIT")
            {
                cout << "已退出游戏" << endl;
            }
            else
            {
                cout << "服务器回复: " << reply << endl;
            }
        }
        else
        {
            cout << "服务器回复: " << reply << endl;
        }

        return;
    }

    if (msg.type == MessageTypes::Error)
    {
        if (!msg.params.empty())
        {
            if (msg.params[0] == "PARAM_ERROR") cout << "参数错误" << endl;
            else if (msg.params[0] == "USER_EXISTS") cout << "用户已存在" << endl;
            else if (msg.params[0] == "USER_NOT_FOUND") cout << "用户不存在" << endl;
            else if (msg.params[0] == "PASSWORD_ERROR") cout << "密码错误" << endl;
            else if (msg.params[0] == "USER_ONLINE") cout << "该用户已在线" << endl;
            else if (msg.params[0] == "NOT_LOGIN") cout << "尚未登录" << endl;
            else if (msg.params[0] == "NOT_IN_ROOM") cout << "尚未进入房间" << endl;
            else if (msg.params[0] == "NOT_ENOUGH_MANA") cout << "资源不足，无法召唤该兵种" << endl;
            else if (msg.params[0] == "INVALID_UNIT") cout << "兵种名称无效" << endl;
            else if (msg.params[0] == "ALREADY_IN_ROOM") cout << "你已经在房间中，不能重复匹配" << endl;
            else if (msg.params[0] == "NOT_MATCHING") cout << "当前不在匹配队列中" << endl;
            else if (msg.params[0] == "SUMMON_COOLDOWN")
            {
                if (msg.params.size() >= 2) cout << "冷却时间剩余 " << msg.params[1] << " 秒" << endl;
                else cout << "动作仍在冷却中" << endl;
            }
            else if (msg.params[0] == "BOOST_COOLDOWN")
            {
                if (msg.params.size() >= 2) cout << "冲刺冷却剩余 " << msg.params[1] << " 秒" << endl;
                else cout << "冲刺仍在冷却中" << endl;
            }
            else if (msg.params[0] == "UNSUPPORTED_MODE") cout << "服务器暂不支持该模式" << endl;
            else if (msg.params[0] == "SCORE_QUERY_FAILED") cout << "无法获取匹配分数" << endl;
            else if (msg.params[0] == "MODE_CREATE_FAILED") cout << "模式实例创建失败" << endl;
            else if (msg.params[0] == "UNKNOWN_COMMAND") cout << "未知命令" << endl;
            else if (msg.params[0] == "UNKNOWN_GAME_COMMAND") cout << "未知游戏命令" << endl;
            else if (msg.params[0] == "DIRECT_JOIN_UNSUPPORTED") cout << "当前服务器不支持直接加入指定会话" << endl;
            else if (msg.params[0] == "DIRECT_CREATE_UNSUPPORTED") cout << "当前服务器不支持客户端直接创建会话" << endl;
            else if (msg.params[0] == "PUSH_EVENT_UNSUPPORTED") cout << "当前服务器未启用推送事件流" << endl;
            else cout << "服务器错误: " << msg.params[0] << endl;
        }
        else
        {
            cout << "服务器错误: " << reply << endl;
        }

        return;
    }

    if (msg.type == MessageTypes::Profile)
    {
        if (msg.params.size() >= 4)
        {
            cout << "========== 个人信息 ==========" << endl;
            cout << "用户名: " << msg.params[0] << endl;
            cout << "积分: " << msg.params[1] << endl;
            cout << "胜场: " << msg.params[2] << endl;
            cout << "败场: " << msg.params[3] << endl;
        }
        else
        {
            cout << "个人信息格式错误: " << reply << endl;
        }

        return;
    }

    if (msg.type == MessageTypes::State || msg.type == MessageTypes::GameState || msg.type == MessageTypes::GameSnapshot)
    {
        if (IsRacingMode() && msg.params.size() >= 6)
        {
            cout << "========== 竞速状态 ==========" << endl;
            cout << "房间号: " << msg.params[0] << endl;
            cout << "我的进度: " << msg.params[1] << endl;
            cout << "其他参与者综合视图: " << msg.params[2] << endl;
            cout << "我的冲刺冷却: " << msg.params[3] << endl;
            cout << "其他参与者冷却视图: " << msg.params[4] << endl;
            cout << "终点距离: " << msg.params[5] << endl;
        }
        else if (msg.params.size() >= 7)
        {
            cout << "========== 战场状态 ==========" << endl;
            cout << "房间号: " << msg.params[0] << endl;
            cout << "我方基地血量: " << msg.params[1] << endl;
            cout << "其他阵营/参与者目标血量视图: " << msg.params[2] << endl;
            cout << "我方资源: " << msg.params[3] << endl;
            cout << "其他参与者资源视图: " << msg.params[4] << endl;
            PrintUnitsBlock("---- 我方单位 ----", msg.params[5]);
            PrintUnitsBlock("---- 其他参与者相关单位 ----", msg.params[6]);
        }
        else
        {
            cout << "状态格式错误: " << reply << endl;
        }

        return;
    }

    if (msg.type == MessageTypes::UEState)
    {
        cout << "收到 UE 状态数据" << endl;
        return;
    }

    if (msg.type == MessageTypes::SessionInfo)
    {
        if (msg.params.size() >= 7)
        {
            cout << "========== 会话信息 ==========" << endl;
            cout << "房间号: " << msg.params[0] << endl;
            cout << "模式: " << GetFriendlyModeName(msg.params[1]) << " (" << msg.params[1] << ")" << endl;
            cout << "当前人数: " << msg.params[2] << endl;
            cout << "最大人数: " << msg.params[3] << endl;
            cout << "是否结束: " << (msg.params[4] == "1" ? "是" : "否") << endl;
            cout << "参与者信息: " << msg.params[5] << endl;
            cout << "支持动作:" << endl;
            PrintActionsList(msg.params[6]);
        }
        else
        {
            cout << "会话信息格式错误: " << reply << endl;
        }

        return;
    }

    if (msg.type == MessageTypes::GameConfig)
    {
        if (msg.params.size() >= 5)
        {
            cout << "========== 游戏配置 ==========" << endl;
            cout << "模式: " << GetFriendlyModeName(msg.params[0]) << " (" << msg.params[0] << ")" << endl;
            cout << "会话类型: " << msg.params[1] << endl;
            cout << "当前人数: " << msg.params[2] << endl;
            cout << "最大人数: " << msg.params[3] << endl;
            cout << "支持动作:" << endl;
            PrintActionsList(msg.params[4]);
        }
        else
        {
            cout << "游戏配置格式错误: " << reply << endl;
        }

        return;
    }

    if (msg.type == MessageTypes::GameMode)
    {
        if (msg.params.size() >= 2)
        {
            if (msg.params[0] == "SERVER_SUPPORTED_MODES")
            {
                cout << "========== 服务器支持模式 ==========" << endl;
                PrintModeList(msg.params[1]);
            }
            else if (msg.params[0] == "CURRENT_ROOM_MODE")
            {
                cout << "========== 当前房间模式 ==========" << endl;
                cout << GetFriendlyModeName(msg.params[1]) << " (" << msg.params[1] << ")" << endl;
            }
            else
            {
                cout << "模式信息: " << msg.params[0] << " | " << msg.params[1] << endl;
            }
        }
        else
        {
            cout << "模式信息格式错误: " << reply << endl;
        }

        return;
    }

    if (msg.type == MessageTypes::End)
    {
        if (msg.params.size() >= 4)
        {
            cout << "========== 会话结束 ==========" << endl;
            cout << "结果: " << msg.params[0] << endl;
            cout << "胜者: " << msg.params[1] << endl;
            cout << "我方剩余关键值: " << msg.params[2] << endl;
            cout << "其他参与者/目标剩余关键值: " << msg.params[3] << endl;
        }
        else
        {
            cout << "会话结束: " << reply << endl;
        }

        m_matched = false;
        m_currentRoomId = "";
        m_playerIndex = 0;
        return;
    }

    cout << "服务器回复: " << reply << endl;
}

void Client::Run()
{
    while (m_running)
    {
        if (!m_loggedIn)
        {
            HandleWelcomeMenu();
        }
        else if (!m_matched)
        {
            HandleLobbyMenu();
        }
        else
        {
            HandleBattleMenu();
        }
    }
}
