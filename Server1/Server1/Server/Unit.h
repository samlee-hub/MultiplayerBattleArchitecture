#pragma once
#include <string>
#include <vector>

using namespace std;

struct UnitDefinition
{
    string typeName;
    string category;
    bool isHealer;
    int maxHp;
    int attack;
    int cost;
    int healAmount;
    double range;
    double healRange;
    double speed;
    double attackInterval;
};

class Unit
{
public:
    Unit();
    Unit(int id, int ownerIndex, const string& typeName, double position);

    bool IsValid() const;
    bool IsHealer() const;
    bool IsAlive() const;

    int GetId() const;
    int GetOwnerIndex() const;
    string GetTypeName() const;
    string GetCategory() const;

    int GetHp() const;
    int GetMaxHp() const;
    int GetAttack() const;
    int GetCost() const;
    int GetHealAmount() const;

    double GetRange() const;
    double GetHealRange() const;
    double GetSpeed() const;
    double GetAttackInterval() const;
    double GetCooldown() const;
    double GetPosition() const;

    void SetCooldown(double value);
    void SetPosition(double value);

    void TakeDamage(int damage);
    void Heal(int value);

    static bool RegisterDefinition(const UnitDefinition& definition);
    static bool HasDefinition(const string& typeName);
    static UnitDefinition GetDefinition(const string& typeName);
    static vector<UnitDefinition> GetAllDefinitions();
    static vector<string> GetAllTypeNames();
    static void ResetDefinitions();
    static void RegisterDefaultDefinitions();

private:
    void ResetState();
    bool InitByType(const string& typeName);

private:
    bool m_valid;
    bool m_isHealer;

    int m_id;
    int m_ownerIndex;

    string m_typeName;
    string m_category;

    int m_hp;
    int m_maxHp;
    int m_attack;
    int m_cost;
    int m_healAmount;

    double m_range;
    double m_healRange;
    double m_speed;
    double m_attackInterval;
    double m_cooldown;
    double m_position;
};