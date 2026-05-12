#include "GameModeFactory.h"
#include "StrategyBattleMode.h"
#include "RacingMode.h"

using namespace std;

const vector<GameModeDescriptor>& GameModeFactory::GetDescriptors()
{
    static vector<GameModeDescriptor> descriptors =
    {
        {
            "STRATEGY_BATTLE_SAMPLE",
            { "DEFAULT", "STRATEGY" },
            2,
            8,
            2,
            true,
            200,
            5,
            2,
            "GAME_SESSION",
            true
        },
        {
            "RACING_DUEL_SAMPLE",
            { "RACING" },
            2,
            16,
            2,
            true,
            200,
            5,
            1,
            "GAME_SESSION",
            true
        }
    };

    return descriptors;
}

const GameModeDescriptor* GameModeFactory::FindDescriptor(const string& modeName)
{
    const vector<GameModeDescriptor>& descriptors = GetDescriptors();

    for (const auto& descriptor : descriptors)
    {
        if (!descriptor.enabled)
        {
            continue;
        }

        if (descriptor.modeName == modeName)
        {
            return &descriptor;
        }

        for (const auto& alias : descriptor.aliases)
        {
            if (alias == modeName)
            {
                return &descriptor;
            }
        }
    }

    return nullptr;
}

vector<string> GameModeFactory::GetSupportedModeNames()
{
    vector<string> result;
    const vector<GameModeDescriptor>& descriptors = GetDescriptors();

    for (const auto& descriptor : descriptors)
    {
        if (!descriptor.enabled)
        {
            continue;
        }

        result.push_back(descriptor.modeName);

        for (const auto& alias : descriptor.aliases)
        {
            result.push_back(alias);
        }
    }

    return result;
}

vector<string> GameModeFactory::GetCanonicalModeNames()
{
    vector<string> result;
    const vector<GameModeDescriptor>& descriptors = GetDescriptors();

    for (const auto& descriptor : descriptors)
    {
        if (!descriptor.enabled)
        {
            continue;
        }

        result.push_back(descriptor.modeName);
    }

    return result;
}

unique_ptr<IGameMode> GameModeFactory::CreateMode(const string& modeName)
{
    const GameModeDescriptor* descriptor = FindDescriptor(modeName);
    if (descriptor == nullptr)
    {
        return nullptr;
    }

    if (descriptor->modeName == "STRATEGY_BATTLE_SAMPLE")
    {
        return make_unique<StrategyBattleMode>();
    }

    if (descriptor->modeName == "RACING_DUEL_SAMPLE")
    {
        return make_unique<RacingMode>();
    }

    return nullptr;
}
