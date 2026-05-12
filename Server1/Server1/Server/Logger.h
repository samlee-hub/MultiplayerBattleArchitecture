#pragma once
#include <string>
#include <mutex>
#include "DataManager.h"

using namespace std;

class Logger
{
public:
    Logger();

    void WriteBattleRecord(const string& roomId,
        const string& player1Name,
        const string& player2Name,
        const string& winnerName,
        const string& resultText);

private:
    mutex m_mutex;
    DataManager m_dataManager;
};
