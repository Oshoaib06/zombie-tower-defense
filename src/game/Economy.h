#pragma once

// The player's money.
class Economy {
public:
    void reset(int startingMoney) { m_money = startingMoney; }

    int money() const { return m_money; }
    bool canAfford(int cost) const { return m_money >= cost; }

    // Returns false (and changes nothing) if the player can't afford it.
    bool spend(int cost) {
        if (!canAfford(cost)) return false;
        m_money -= cost;
        return true;
    }
    void earn(int amount) { m_money += amount; }

private:
    int m_money = 0;
};
