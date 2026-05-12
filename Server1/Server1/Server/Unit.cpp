#include "Unit.h"
#include <unordered_map>

using namespace std;

namespace
{
    unordered_map<string, UnitDefinition>& GetDefinitionRegistry()
    {
        static unordered_map<string, UnitDefinition> registry;
        return registry;
    }

    bool g_defaultsRegistered = false;
}

Unit::Unit()
{
    if (!g_defaultsRegistered)
    {
        RegisterDefaultDefinitions();
    }

    ResetState();
}

Unit::Unit(int id, int ownerIndex, const string& typeName, double position)
{
    if (!g_defaultsRegistered)
    {
        RegisterDefaultDefinitions();
    }

    ResetState();
    m_id = id;
    m_ownerIndex = ownerIndex;
    m_position = position;
    InitByType(typeName);
}

void Unit::ResetState()
{
    m_valid = false;
    m_isHealer = false;
    m_id = 0;
    m_ownerIndex = 0;
    m_typeName = "";
    m_category = "";
    m_hp = 0;
    m_maxHp = 0;
    m_attack = 0;
    m_cost = 0;
    m_healAmount = 0;
    m_range = 0.0;
    m_healRange = 0.0;
    m_speed = 0.0;
    m_attackInterval = 0.0;
    m_cooldown = 0.0;
    m_position = 0.0;
}

bool Unit::InitByType(const string& typeName)
{
    if (!HasDefinition(typeName))
    {
        m_valid = false;
        return false;
    }

    UnitDefinition definition = GetDefinition(typeName);

    m_valid = true;
    m_isHealer = definition.isHealer;
    m_typeName = definition.typeName;
    m_category = definition.category;
    m_hp = definition.maxHp;
    m_maxHp = definition.maxHp;
    m_attack = definition.attack;
    m_cost = definition.cost;
    m_healAmount = definition.healAmount;
    m_range = definition.range;
    m_healRange = definition.healRange;
    m_speed = definition.speed;
    m_attackInterval = definition.attackInterval;
    m_cooldown = 0.0;

    return true;
}

bool Unit::IsValid() const
{
    return m_valid;
}

bool Unit::IsHealer() const
{
    return m_isHealer;
}

bool Unit::IsAlive() const
{
    return m_hp > 0;
}

int Unit::GetId() const
{
    return m_id;
}

int Unit::GetOwnerIndex() const
{
    return m_ownerIndex;
}

string Unit::GetTypeName() const
{
    return m_typeName;
}

string Unit::GetCategory() const
{
    return m_category;
}

int Unit::GetHp() const
{
    return m_hp;
}

int Unit::GetMaxHp() const
{
    return m_maxHp;
}

int Unit::GetAttack() const
{
    return m_attack;
}

int Unit::GetCost() const
{
    return m_cost;
}

int Unit::GetHealAmount() const
{
    return m_healAmount;
}

double Unit::GetRange() const
{
    return m_range;
}

double Unit::GetHealRange() const
{
    return m_healRange;
}

double Unit::GetSpeed() const
{
    return m_speed;
}

double Unit::GetAttackInterval() const
{
    return m_attackInterval;
}

double Unit::GetCooldown() const
{
    return m_cooldown;
}

double Unit::GetPosition() const
{
    return m_position;
}

void Unit::SetCooldown(double value)
{
    m_cooldown = value;
}

void Unit::SetPosition(double value)
{
    m_position = value;
}

void Unit::TakeDamage(int damage)
{
    if (damage <= 0)
    {
        return;
    }

    m_hp -= damage;
    if (m_hp < 0)
    {
        m_hp = 0;
    }
}

void Unit::Heal(int value)
{
    if (value <= 0)
    {
        return;
    }

    m_hp += value;
    if (m_hp > m_maxHp)
    {
        m_hp = m_maxHp;
    }
}

bool Unit::RegisterDefinition(const UnitDefinition& definition)
{
    if (definition.typeName.empty())
    {
        return false;
    }

    if (definition.maxHp <= 0)
    {
        return false;
    }

    if (definition.attack < 0 || definition.cost < 0 || definition.healAmount < 0)
    {
        return false;
    }

    if (definition.range < 0.0 || definition.healRange < 0.0 || definition.speed < 0.0 || definition.attackInterval <= 0.0)
    {
        return false;
    }

    GetDefinitionRegistry()[definition.typeName] = definition;
    return true;
}

bool Unit::HasDefinition(const string& typeName)
{
    return GetDefinitionRegistry().find(typeName) != GetDefinitionRegistry().end();
}

UnitDefinition Unit::GetDefinition(const string& typeName)
{
    auto& registry = GetDefinitionRegistry();
    auto it = registry.find(typeName);
    if (it != registry.end())
    {
        return it->second;
    }

    UnitDefinition definition;
    definition.typeName = "";
    definition.category = "";
    definition.isHealer = false;
    definition.maxHp = 0;
    definition.attack = 0;
    definition.cost = 0;
    definition.healAmount = 0;
    definition.range = 0.0;
    definition.healRange = 0.0;
    definition.speed = 0.0;
    definition.attackInterval = 1.0;
    return definition;
}

vector<UnitDefinition> Unit::GetAllDefinitions()
{
    vector<UnitDefinition> result;
    auto& registry = GetDefinitionRegistry();

    for (const auto& pair : registry)
    {
        result.push_back(pair.second);
    }

    return result;
}

vector<string> Unit::GetAllTypeNames()
{
    vector<string> result;
    auto& registry = GetDefinitionRegistry();

    for (const auto& pair : registry)
    {
        result.push_back(pair.first);
    }

    return result;
}

void Unit::ResetDefinitions()
{
    GetDefinitionRegistry().clear();
    g_defaultsRegistered = false;
}

void Unit::RegisterDefaultDefinitions()
{
    auto& registry = GetDefinitionRegistry();
    registry.clear();

    UnitDefinition tank;
    tank.typeName = "TANK";
    tank.category = "FRONTLINE";
    tank.isHealer = false;
    tank.maxHp = 120;
    tank.attack = 10;
    tank.cost = 5;
    tank.healAmount = 0;
    tank.range = 2.0;
    tank.healRange = 0.0;
    tank.speed = 4.0;
    tank.attackInterval = 1.5;
    RegisterDefinition(tank);

    UnitDefinition warrior;
    warrior.typeName = "WARRIOR";
    warrior.category = "MELEE";
    warrior.isHealer = false;
    warrior.maxHp = 70;
    warrior.attack = 20;
    warrior.cost = 3;
    warrior.healAmount = 0;
    warrior.range = 2.0;
    warrior.healRange = 0.0;
    warrior.speed = 6.0;
    warrior.attackInterval = 1.0;
    RegisterDefinition(warrior);

    UnitDefinition archer;
    archer.typeName = "ARCHER";
    archer.category = "RANGED";
    archer.isHealer = false;
    archer.maxHp = 50;
    archer.attack = 15;
    archer.cost = 3;
    archer.healAmount = 0;
    archer.range = 12.0;
    archer.healRange = 0.0;
    archer.speed = 5.0;
    archer.attackInterval = 1.0;
    RegisterDefinition(archer);

    UnitDefinition knight;
    knight.typeName = "KNIGHT";
    knight.category = "FAST_MELEE";
    knight.isHealer = false;
    knight.maxHp = 60;
    knight.attack = 25;
    knight.cost = 4;
    knight.healAmount = 0;
    knight.range = 2.0;
    knight.healRange = 0.0;
    knight.speed = 9.0;
    knight.attackInterval = 0.8;
    RegisterDefinition(knight);

    UnitDefinition healer;
    healer.typeName = "HEALER";
    healer.category = "SUPPORT";
    healer.isHealer = true;
    healer.maxHp = 55;
    healer.attack = 0;
    healer.cost = 4;
    healer.healAmount = 12;
    healer.range = 0.0;
    healer.healRange = 10.0;
    healer.speed = 5.0;
    healer.attackInterval = 1.0;
    RegisterDefinition(healer);

    g_defaultsRegistered = true;
}