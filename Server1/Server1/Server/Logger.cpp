#include "Logger.h"

using namespace std;

Logger::Logger()
{
    m_dataManager.InitDatabase();
}

void Logger::WriteBattleRecord(const string& roomId,
    const string& player1Name,
    const string& player2Name,
    const string& winnerName,
    const string& resultText)
{
    lock_guard<mutex> lock(m_mutex);

    m_dataManager.InsertBattleRecord(
        roomId,
        player1Name,
        player2Name,
        winnerName,
        resultText
    );
}
