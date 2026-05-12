#pragma once
#include <string>
#include <vector>
#include <memory>
#include "IGameMode.h"

using namespace std;

struct GameModeDescriptor
{
    string modeName;
    vector<string> aliases;

    int minPlayers;
    int maxPlayers;
    int defaultMatchPlayers;

    bool useScore;
    int scoreWindow;
    int initialWaitSeconds;
    int extendedWaitSeconds;

    string sessionType;
    bool enabled;
};

class GameModeFactory
{
public:
    static const GameModeDescriptor* FindDescriptor(const string& modeName);
    static vector<string> GetSupportedModeNames();
    static vector<string> GetCanonicalModeNames();
    static unique_ptr<IGameMode> CreateMode(const string& modeName);

private:
    static const vector<GameModeDescriptor>& GetDescriptors();
};