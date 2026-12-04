#include <iostream>
#include <string>
#include <cstdlib>
#include <ctime>
#include <cctype>

using namespace std;

class Monster
{
protected:
    string name;
    int health;
    int maxHealth;
    int damage;

public:
    Monster(string n, int h, int d) : name(n), health(h), maxHealth(h), damage(d) {}
    virtual ~Monster() {}

    string getName() const { return name; }
    int getHealth() const { return health; }
    int getMaxHealth() const { return maxHealth; }
    bool isAlive() const { return health > 0; }

    void takeDamage(int dmg)
    {
        health -= dmg;
        if (health < 0)
            health = 0;
    }

    void heal(int amount)
    {
        health += amount;
        if (health > maxHealth)
            health = maxHealth;
    }

    virtual bool attack(Monster *enemy) = 0;
    virtual void displayStatus() const
    {
        cout << name << " - Health: " << health << "/" << maxHealth << endl;
    }
};

class ShahRukh : public Monster
{
private:
    int dualSwordUses;
    bool dualSwordsReady; // set by chooseDualSwords(), used by attack()

public:
    ShahRukh() : Monster("Shah Rukh", 50, 10), dualSwordUses(1), dualSwordsReady(false) {}

    // Ask BEFORE anyone attacks, so the choice can decide turn order
    bool chooseDualSwords()
    {
        char choice = 'n';
        dualSwordsReady = false;

        if (dualSwordUses > 0)
        {
            cout << "\n"
                 << name << ", do you want to use DUAL SWORDS? (Uses remaining: "
                 << dualSwordUses << ") [y/n]: ";
            cin >> choice;
            dualSwordsReady = (choice == 'y' || choice == 'Y');
        }

        return dualSwordsReady;
    }

    bool attack(Monster *enemy) override
    {
        bool usedDualSwords = false;

        if (dualSwordsReady)
        {
            dualSwordsReady = false;
            // Dual sword attack - 2x damage but costs 5 HP
            int totalDamage = damage * 2;
            enemy->takeDamage(totalDamage);
            takeDamage(5); // Using dual swords costs 5 HP
            dualSwordUses--;
            usedDualSwords = true;
            cout << name << " uses DUAL SWORDS and attacks " << enemy->getName()
                 << " for " << totalDamage << " damage! (Lost 5 HP from the effort)" << endl;
        }
        else
        {
            // Normal sword attack
            enemy->takeDamage(damage);
            cout << name << " attacks " << enemy->getName()
                 << " with his sword for " << damage << " damage!" << endl;
        }

        return usedDualSwords;
    }

    void displayStatus() const override
    {
        Monster::displayStatus();
        cout << "  Dual Sword uses remaining: " << dualSwordUses << endl;
    }
};

class Sanjay : public Monster
{
private:
    int regenerationsRemaining;

public:
    Sanjay() : Monster("Sanjay", 25, 22), regenerationsRemaining(1) {}

    bool attack(Monster *enemy) override
    {
        enemy->takeDamage(damage);
        cout << name << " attacks " << enemy->getName()
             << " with his axe for " << damage << " damage!" << endl;
        return false; // Sanjay never gets priority
    }

    void checkRegeneration()
    {
        if (health <= 20 && health > 0 && regenerationsRemaining > 0)
        {
            int healAmount = maxHealth - health;
            heal(healAmount);
            regenerationsRemaining--;
            cout << "\n*** " << name << " regenerates " << healAmount
                 << " health! (Regenerations remaining: " << regenerationsRemaining << ") ***\n"
                 << endl;
        }
    }

    bool isDefeated() const
    {
        return health <= 0 && regenerationsRemaining == 0;
    }

    void displayStatus() const override
    {
        Monster::displayStatus();
        cout << "  Regenerations remaining: " << regenerationsRemaining << endl;
    }
};

void displayBattle(ShahRukh *shah, Sanjay *sanjay)
{
    cout << "\n================================================" << endl;
    shah->displayStatus();
    cout << "                    VS" << endl;
    sanjay->displayStatus();
    cout << "================================================\n"
         << endl;
}

// Shah Rukh attacks, then Sanjay may regenerate. Returns true if Sanjay is defeated.
bool shahTurn(ShahRukh *shah, Sanjay *sanjay)
{
    shah->attack(sanjay);
    sanjay->checkRegeneration();

    if (sanjay->isDefeated())
    {
        cout << "\n"
             << sanjay->getName() << " has been defeated!" << endl;
        return true;
    }
    return false;
}

// Sanjay attacks. Returns true if Shah Rukh is defeated.
bool sanjayTurn(ShahRukh *shah, Sanjay *sanjay)
{
    if (sanjay->isAlive())
        sanjay->attack(shah);

    if (!shah->isAlive())
    {
        cout << "\n"
             << shah->getName() << " has been defeated!" << endl;
        return true;
    }
    return false;
}

void battle(ShahRukh *shah, Sanjay *sanjay)
{
    int turn = 1;

    cout << "\n*****************************************************" << endl;
    cout << "*          EPIC BATTLE: SHAH RUKH VS SANJAY        *" << endl;
    cout << "*****************************************************\n"
         << endl;

    cout << "FIGHTER STATS:" << endl;
    cout << "Shah Rukh - 50 HP | Sword: 10 damage | Special: Dual Swords (1 use, 20 damage, costs 5 HP, ATTACKS FIRST)" << endl;
    cout << "Sanjay - 25 HP | Axe: 22 damage | Special: Regenerates to full HP when below 20 (1 time)\n"
         << endl;

    // Coin toss to determine who goes first
    cout << "========== COIN TOSS ==========" << endl;
    // Player (Shah Rukh) calls the toss
    char call = ' ';
    while (call != 'h' && call != 't')
    {
        cout << "Shah Rukh, call it! Heads or tails? [h/t]: ";
        cin >> call;
        call = tolower(call);
    }

    cout << "\nFlipping coin...\n"
         << endl;

    bool landedHeads = (rand() % 2 == 0);
    string side = landedHeads ? "HEADS" : "TAILS";
    bool shahGoesFirst = (landedHeads == (call == 'h'));

    if (shahGoesFirst)
    {
        cout << "*** The coin lands on " << side << "! You called it! Shah Rukh attacks first! ***\n"
             << endl;
    }
    else
    {
        cout << "*** The coin lands on " << side << "! Wrong call! Sanjay attacks first! ***\n"
             << endl;
    }

    displayBattle(shah, sanjay);

    while (shah->isAlive() && !sanjay->isDefeated())
    {
        cout << "========== TURN " << turn << " ==========" << endl;

        // Shah Rukh decides on dual swords BEFORE anyone attacks
        bool shahUsesDualSwords = shah->chooseDualSwords();

        // Dual swords give priority; otherwise the coin toss decides
        bool shahAttacksFirst = shahUsesDualSwords || shahGoesFirst;

        if (shahUsesDualSwords && !shahGoesFirst)
        {
            cout << ">>> Shah Rukh's DUAL SWORDS give him priority! He attacks first this turn! <<<\n"
                 << endl;
        }

        // Each helper returns true if the battle is over.
        // || stops early, so the second fighter doesn't attack if the first one ended it.
        bool battleOver;
        if (shahAttacksFirst)
            battleOver = shahTurn(shah, sanjay) || sanjayTurn(shah, sanjay);
        else
            battleOver = sanjayTurn(shah, sanjay) || shahTurn(shah, sanjay);

        if (battleOver)
            break;

        displayBattle(shah, sanjay);

        turn++;
    }

    // Announce winner
    cout << "\n*****************************************************" << endl;
    if (shah->isAlive())
    {
        cout << "*** " << shah->getName() << " WINS THE BATTLE! ***" << endl;
    }
    else
    {
        cout << "*** " << sanjay->getName() << " WINS THE BATTLE! ***" << endl;
    }
    cout << "*****************************************************\n"
         << endl;

    // Final stats
    cout << "FINAL STATS:" << endl;
    shah->displayStatus();
    sanjay->displayStatus();
}

int main()
{
    srand(time(0));

    ShahRukh *shah = new ShahRukh();
    Sanjay *sanjay = new Sanjay();

    battle(shah, sanjay);

    delete shah;
    delete sanjay;

    return 0;
}