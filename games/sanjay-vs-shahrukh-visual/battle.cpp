// Sanjay vs Shah Rukh: visual edition (raylib)
// Same turn-based rules as the text version, with an arena, animated fighters, and strike effects.

#include "raylib.h"
#include <string>
#include <vector>
#include <deque>
#include <random>
#include <cmath>
#include <algorithm>
#if defined(PLATFORM_WEB)
#include <emscripten/emscripten.h>
#endif

// ===== Balance settings (same as the text version) =====
const int SHAH_HP = 70, SHAH_VAJRA = 12;
const int SANJAY_HP = 52, SANJAY_TRIDENT = 10;
const int SANJAY_REGEN_AT = 20;
const int DAMAGE_VARIANCE = 2;
const int THUNDERBOLT_COST = 5;

const int SCREEN_W = 960, SCREEN_H = 540;
const float ACTION_TIME = 0.9f; // seconds per attack animation (impact at the halfway point)
const float REGEN_TIME = 1.1f;

int randomInt(int lo, int hi)
{
    static std::mt19937 rng(std::random_device{}());
    return std::uniform_int_distribution<int>(lo, hi)(rng);
}
float randomFloat(float lo, float hi) { return lo + (hi - lo) * (randomInt(0, 10000) / 10000.0f); }

// ===================== Game logic (OOP, same rules as the text game) =====================
class Fighter
{
protected:
    std::string name;
    int health, maxHealth, damage;

public:
    float shownHealth; // health bar animates toward the real value

    Fighter(std::string n, int h, int d) : name(n), health(h), maxHealth(h), damage(d), shownHealth((float)h) {}
    virtual ~Fighter() {}

    const std::string &getName() const { return name; }
    int getHealth() const { return health; }
    int getMaxHealth() const { return maxHealth; }
    bool isAlive() const { return health > 0; }

    void takeDamage(int dmg) { health = std::max(0, health - dmg); }
    void heal(int amount) { health = std::min(maxHealth, health + amount); }
    int rollDamage() const { return std::max(1, damage + randomInt(-DAMAGE_VARIANCE, DAMAGE_VARIANCE)); }

    // Returns damage dealt
    virtual int attack(Fighter &enemy) = 0;
};

class ShahRukh : public Fighter
{
    int thunderboltUses = 1;
    bool thunderboltReady = false;

public:
    ShahRukh() : Fighter("Shah Rukh", SHAH_HP, SHAH_VAJRA) {}

    int getThunderboltUses() const { return thunderboltUses; }
    // Needs uses left, and enough HP that the cost won't knock him out
    bool canUseThunderbolt() const { return thunderboltUses > 0 && health > THUNDERBOLT_COST; }
    void readyThunderbolt(bool ready) { thunderboltReady = ready; }
    bool isThunderboltReady() const { return thunderboltReady; }

    int attack(Fighter &enemy) override
    {
        if (thunderboltReady)
        {
            thunderboltReady = false;
            thunderboltUses--;
            int dmg = rollDamage() * 2;
            enemy.takeDamage(dmg);
            takeDamage(THUNDERBOLT_COST);
            return dmg;
        }
        int dmg = rollDamage();
        enemy.takeDamage(dmg);
        return dmg;
    }
};

class Sanjay : public Fighter
{
    int regenerationsRemaining = 1;

public:
    Sanjay() : Fighter("Sanjay", SANJAY_HP, SANJAY_TRIDENT) {}

    int getRegens() const { return regenerationsRemaining; }
    bool shouldRegenerate() const { return health <= SANJAY_REGEN_AT && regenerationsRemaining > 0; }
    int regenerate()
    {
        int amount = maxHealth - health;
        heal(amount);
        regenerationsRemaining--;
        return amount;
    }
    bool isDefeated() const { return health <= 0 && regenerationsRemaining == 0; }

    int attack(Fighter &enemy) override
    {
        int dmg = rollDamage();
        enemy.takeDamage(dmg);
        return dmg;
    }
};

// ===================== Visual effects =====================
struct FloatText
{
    std::string text;
    Vector2 pos;
    Color color;
    float t;
};
struct Particle
{
    Vector2 pos, vel;
    Color color;
    float life, maxLife, size;
};
struct Slash
{
    Vector2 pos;
    Color color;
    bool twin;
    float t;
};

struct FighterAnim
{
    Vector2 home;
    float lunge = 0; // 0..1 how far toward the enemy
    float swing = 0; // 0..1 weapon swing progress
    float flash = 0; // white hit flash
    float shake = 0;
    float glow = 0; // regen aura
};

// ===================== Drawing helpers =====================
static float gFlash = 0; // current fighter's hit flash, mixed into every color it draws

Color Mix(Color a, Color b, float t)
{
    t = std::clamp(t, 0.0f, 1.0f);
    return Color{(unsigned char)(a.r + (b.r - a.r) * t), (unsigned char)(a.g + (b.g - a.g) * t),
                 (unsigned char)(a.b + (b.b - a.b) * t), (unsigned char)(a.a + (b.a - a.a) * t)};
}
Color C(Color c) { return Mix(c, WHITE, gFlash * 0.85f); }

Vector2 V(float x, float y) { return Vector2{x, y}; }
Vector2 Add(Vector2 a, Vector2 b) { return V(a.x + b.x, a.y + b.y); }
Vector2 Scale(Vector2 a, float s) { return V(a.x * s, a.y * s); }
Vector2 Dir(float deg)
{
    float r = deg * DEG2RAD;
    return V(cosf(r), sinf(r));
}
float Lerp(float a, float b, float t) { return a + (b - a) * t; }
float EaseOut(float t) { return 1 - (1 - t) * (1 - t); }

// raylib wants counter-clockwise triangles; this accepts either order
void Tri(Vector2 a, Vector2 b, Vector2 c, Color col)
{
    float cross = (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
    if (cross > 0)
        std::swap(b, c);
    DrawTriangle(a, b, c, col);
}
void Quad(Vector2 a, Vector2 b, Vector2 c, Vector2 d, Color col)
{
    Tri(a, b, c, col);
    Tri(a, c, d, col);
}

void TextShadow(const char *s, int x, int y, int size, Color c)
{
    DrawText(s, x + 2, y + 2, size, Fade(BLACK, 0.7f));
    DrawText(s, x, y, size, c);
}
void TextCentered(const char *s, int cx, int y, int size, Color c) { TextShadow(s, cx - MeasureText(s, size) / 2, y, size, c); }

// ===================== Arena: open-air tournament stadium =====================
struct CrowdDot
{
    float x, y;
    Color color;
    float phase;
};

// Build the crowd once (fixed seed so it looks the same every frame)
const std::vector<CrowdDot> &Crowd()
{
    static std::vector<CrowdDot> dots;
    if (dots.empty())
    {
        std::mt19937 rng(42);
        auto rf = [&](float lo, float hi)
        { return std::uniform_real_distribution<float>(lo, hi)(rng); };
        Color shirts[] = {{200, 80, 90, 255}, {90, 110, 200, 255}, {230, 210, 120, 255}, {240, 240, 240, 255}, {120, 180, 120, 255}, {170, 90, 170, 255}, {230, 140, 70, 255}, {80, 60, 90, 255}};
        for (int i = 0; i < 2600; i++)
        {
            float y = rf(96, 326);
            // Stands curve slightly upward toward the sides
            float x = rf(0, SCREEN_W);
            float curve = powf((x - SCREEN_W / 2.0f) / (SCREEN_W / 2.0f), 2) * 18;
            y -= curve;
            if (y < 92)
                continue;
            Color c = shirts[(int)rf(0, 8)];
            // Blend toward the stand color so the crowd reads as one mass; upper stands are in shadow
            c = Mix(c, y < 200 ? Color{70, 60, 110, 255} : Color{130, 75, 95, 255}, y < 200 ? 0.6f : 0.4f);
            dots.push_back({x, y, c, rf(0, 6.28f)});
        }
    }
    return dots;
}

void DrawArena(float time, float hype)
{
    // Sky through the open roof, with drifting clouds
    DrawRectangleGradientV(0, 0, SCREEN_W, 110, Color{40, 110, 210, 255}, Color{140, 190, 240, 255});
    for (int i = 0; i < 7; i++)
    {
        float cx = fmodf(i * 170 + time * 8, SCREEN_W + 200) - 100, cy = 30 + (i % 3) * 18.0f;
        DrawEllipse((int)cx, (int)cy + 6, 70, 16, Color{200, 205, 230, 255});
        DrawEllipse((int)cx - 30, (int)cy, 40, 18, WHITE);
        DrawEllipse((int)cx + 25, (int)cy - 2, 46, 20, WHITE);
    }

    // Roof rim: dark curved band with support struts
    for (int x = 0; x <= SCREEN_W; x += 8)
    {
        float t = (x - SCREEN_W / 2.0f) / (SCREEN_W / 2.0f);
        float top = 58 + t * t * -40, bottom = top + 40;
        DrawRectangle(x, (int)top, 8, (int)(bottom - top), Color{55, 35, 70, 255});
        DrawRectangle(x, (int)bottom - 4, 8, 4, Color{90, 70, 110, 255});
    }
    for (int i = 0; i <= 8; i++)
    {
        float x = i * SCREEN_W / 8.0f, t = (x - SCREEN_W / 2.0f) / (SCREEN_W / 2.0f);
        float top = 58 + t * t * -40;
        DrawLineEx(V(x, top), V(x + (x - SCREEN_W / 2.0f) * 0.06f, top + 40), 3, Color{30, 20, 40, 255});
    }

    // Stands: upper tier in shadow, lower tier warmer
    for (int x = 0; x <= SCREEN_W; x += 8)
    {
        float t = (x - SCREEN_W / 2.0f) / (SCREEN_W / 2.0f);
        float top = 96 + t * t * -40;
        DrawRectangle(x, (int)top, 8, (int)(200 - top), Color{75, 65, 115, 255});
    }
    DrawRectangleGradientV(0, 196, SCREEN_W, 134, Color{105, 75, 130, 255}, Color{130, 70, 85, 255});
    DrawRectangle(0, 196, SCREEN_W, 4, Color{60, 45, 80, 255});

    // Crowd: bounces more when hype is high (big hits)
    for (const CrowdDot &d : Crowd())
    {
        float jump = fabsf(sinf(time * (4 + hype * 8) + d.phase)) * (0.6f + hype * 4);
        DrawRectangle((int)d.x, (int)(d.y - jump), 3, 4, d.color);
        DrawRectangle((int)d.x, (int)(d.y - jump) - 2, 3, 2, Color{215, 170, 130, 255}); // head
    }

    // Aisle stairs on both sides
    for (int side = 0; side < 2; side++)
    {
        float x0 = side == 0 ? 60.0f : SCREEN_W - 60.0f, x1 = side == 0 ? 110.0f : SCREEN_W - 110.0f;
        Quad(V(x0 - 10, 110), V(x0 + 10, 110), V(x1 + 14, 330), V(x1 - 14, 330), Color{170, 120, 100, 255});
        for (int k = 0; k < 18; k++)
        {
            float t = k / 18.0f, y = 110 + t * 220, xa = Lerp(x0 - 10, x1 - 14, t), xb = Lerp(x0 + 10, x1 + 14, t);
            DrawLineEx(V(xa, y), V(xb, y), 2, Color{120, 80, 70, 255});
        }
        // Light tower with glowing lamp
        float lx = side == 0 ? 46.0f : SCREEN_W - 46.0f;
        DrawRectangle((int)lx - 7, 120, 14, 50, Color{25, 20, 35, 255});
        float glow = 0.6f + sinf(time * 3 + side) * 0.15f;
        DrawCircle((int)lx, 122, 16, Fade(Color{255, 80, 200, 255}, 0.25f * glow));
        DrawCircle((int)lx, 122, 6, Color{255, 120, 220, 255});
    }

    // Front wall around the floor
    DrawRectangleGradientV(0, 330, SCREEN_W, 42, Color{170, 120, 135, 255}, Color{140, 95, 110, 255});
    for (int i = 0; i <= 12; i++)
        DrawLineEx(V(i * 80.0f, 330), V(i * 80.0f, 372), 2, Color{110, 70, 85, 255});
    DrawRectangle(0, 330, SCREEN_W, 3, Color{200, 160, 170, 255});

    // Tiled fighting floor with perspective grid
    DrawRectangleGradientV(0, 372, SCREEN_W, 168, Color{200, 225, 200, 255}, Color{170, 205, 175, 255});
    Color grid = {95, 145, 115, 255};
    for (int i = -14; i <= 14; i++)
        DrawLineEx(V(480 + i * 50.0f, 372), V(480 + i * 150.0f, 540), 2, grid);
    float rows[] = {380, 392, 408, 428, 454, 486, 524};
    for (float y : rows)
        DrawLineEx(V(0, y), V((float)SCREEN_W, y), 2, grid);
    // Soft shadow where the wall meets the floor
    DrawRectangleGradientV(0, 372, SCREEN_W, 16, Fade(BLACK, 0.25f), Fade(BLACK, 0));
}

// ===================== Fighters (drawn from traditional iconography) =====================
// Indra's vajra: a short double-ended thunderbolt with curved prongs at each end
void DrawVajra(Vector2 hand, float angle, float charge, float time)
{
    Vector2 d = Dir(angle), p = Dir(angle + 90);
    Color gold = {245, 200, 70, 255}, light = {255, 235, 150, 255};
    // Electric glow (much stronger while charged for the Thunderbolt)
    DrawCircleV(hand, 22 + charge * 14, C(Fade(Color{150, 200, 255, 255}, 0.18f + charge * 0.25f)));
    DrawLineEx(Add(hand, Scale(d, -9)), Add(hand, Scale(d, 9)), 8, C(Color{170, 120, 40, 255})); // grip
    for (int end = -1; end <= 1; end += 2)
    {
        Vector2 bulb = Add(hand, Scale(d, 13.0f * end));
        DrawCircleV(bulb, 6, C(gold));
        Vector2 tip = Add(hand, Scale(d, 36.0f * end));
        DrawLineEx(bulb, tip, 4, C(light)); // center prong
        for (int s = -1; s <= 1; s += 2)    // curved side prongs meeting at the tip
        {
            Vector2 bow = Add(Add(hand, Scale(d, 24.0f * end)), Scale(p, 9.0f * s));
            DrawLineEx(bulb, bow, 3.5f, C(gold));
            DrawLineEx(bow, tip, 3.5f, C(gold));
        }
        DrawCircleV(tip, 3, C(WHITE));
    }
    // Crackling sparks when charged
    if (charge > 0)
        for (int i = 0; i < 4; i++)
        {
            float a0 = time * 400 + i * 90;
            Vector2 s1 = Add(hand, Scale(Dir(a0), 18)), s2 = Add(hand, Scale(Dir(a0 + 25), 32 + sinf(time * 50 + i) * 6));
            DrawLineEx(s1, s2, 2, C(Fade(WHITE, charge)));
        }
}

// Indra's conch shell, held in his other hand
void DrawConch(Vector2 hand)
{
    DrawEllipse((int)hand.x, (int)hand.y - 6, 9, 13, C(Color{245, 240, 230, 255}));
    DrawCircleSector(V(hand.x, hand.y - 6), 9, 200, 340, 10, C(Color{235, 200, 170, 255}));
    DrawLineEx(V(hand.x - 6, hand.y - 10), V(hand.x + 6, hand.y - 4), 1.5f, C(Color{200, 180, 160, 255}));
    DrawLineEx(V(hand.x - 6, hand.y - 3), V(hand.x + 6, hand.y + 3), 1.5f, C(Color{200, 180, 160, 255}));
}

// Airavata, Indra's white elephant, standing behind Shah Rukh
void DrawElephant(float x, float y, float time)
{
    Color hide = {215, 212, 220, 255}, shade = {185, 182, 195, 255}, gold = {235, 190, 70, 255};
    DrawEllipse((int)x, (int)y + 4, 70, 12, Fade(BLACK, 0.3f));
    for (int i = 0; i < 4; i++) // legs
        DrawRectangleRounded(Rectangle{x - 48 + i * 26.0f, y - 50, 18, 52}, 0.4f, 4, i % 2 ? shade : hide);
    DrawEllipse((int)x, (int)y - 62, 62, 40, hide);
    DrawRectangleRounded(Rectangle{x - 40, y - 100, 66, 34}, 0.3f, 6, Color{170, 40, 60, 255}); // saddle blanket
    DrawRectangle((int)x - 40, (int)y - 72, 66, 5, gold);
    for (int i = 0; i < 6; i++)
        DrawCircle((int)x - 34 + i * 11, (int)y - 64, 3, gold);
    float earFlap = sinf(time * 2.2f) * 4;
    Vector2 head = V(x + 52, y - 82);
    DrawEllipse((int)head.x - 12, (int)head.y + 2, 20 + earFlap, 28, shade); // ear
    DrawCircleV(head, 28, hide);
    // Trunk: curved segments that sway
    Vector2 prev = V(head.x + 18, head.y + 10);
    for (int i = 1; i <= 6; i++)
    {
        float sway = sinf(time * 1.8f + i * 0.5f) * i * 1.5f;
        Vector2 next = V(head.x + 24 + i * 3 + sway, head.y + 10 + i * 10);
        DrawLineEx(prev, next, 14 - i * 1.4f, hide);
        prev = next;
    }
    DrawLineEx(V(head.x + 14, head.y + 16), V(head.x + 30, head.y + 30), 5, WHITE); // tusk
    DrawCircle((int)head.x + 12, (int)head.y - 4, 3, Color{60, 80, 160, 255});      // eye
    // Jeweled headdress
    Tri(V(head.x - 14, head.y - 22), V(head.x + 18, head.y - 22), V(head.x + 2, head.y + 6), gold);
    DrawCircle((int)head.x + 2, (int)head.y - 10, 5, Color{40, 90, 200, 255});
    for (int i = 0; i < 5; i++)
        DrawCircle((int)head.x - 10 + i * 7, (int)head.y - 24, 2.5f, WHITE);
}

// Shah Rukh as Indra: golden skin, jeweled crown, radiant halo, pearls, blue dhoti, cape, vajra and conch
void DrawShahRukh(const FighterAnim &a, float time, bool thunderboltActive)
{
    DrawElephant(a.home.x - 150, a.home.y - 6, time);

    float bob = sinf(time * 3) * 3;
    float shakeX = sinf(time * 70) * a.shake * 7;
    float x = a.home.x + EaseOut(a.lunge) * 230 + shakeX, y = a.home.y;
    gFlash = a.flash;

    Color skin = {225, 175, 110, 255}, skinDark = {195, 145, 85, 255};
    Color blue = {45, 80, 190, 255}, blueDark = {30, 55, 140, 255}, gold = {240, 195, 70, 255};

    DrawEllipse((int)x, (int)y + 4, 46, 10, Fade(BLACK, 0.35f));
    float hip = y - 72 + bob;
    Vector2 head = V(x + 3, hip - 84);

    // Radiant halo with slowly turning rays
    DrawCircleV(head, 40, Fade(Color{255, 220, 120, 255}, 0.25f));
    for (int i = 0; i < 12; i++)
    {
        Vector2 r = Dir(i * 30 + time * 15);
        DrawLineEx(Add(head, Scale(r, 30)), Add(head, Scale(r, 50)), 3, Fade(Color{255, 230, 150, 255}, 0.5f));
    }
    DrawCircleV(head, 30, Fade(Color{255, 240, 180, 255}, 0.35f));

    // Flowing cape behind him
    float wave = sinf(time * 3) * 6;
    Quad(V(x - 16, hip - 62), V(x + 4, hip - 64), V(x - 34 + wave, hip + 18), V(x - 58 + wave, hip + 4), C(blueDark));
    Quad(V(x - 16, hip - 62), V(x - 6, hip - 63), V(x - 44 + wave, hip + 10), V(x - 58 + wave, hip + 4), C(blue));

    // Vajra swing: raised at rest (higher when charged for the Thunderbolt), strikes down at impact
    float restAngle = thunderboltActive ? -95.0f : -35.0f;
    float swingAngle = Lerp(restAngle, 35, EaseOut(a.swing));
    Vector2 backShoulder = V(x - 13, hip - 56), frontShoulder = V(x + 14, hip - 56);

    // Back arm holding the conch
    Vector2 backHand = V(x - 34, hip - 44 + sinf(time * 2) * 2);
    DrawLineEx(backShoulder, backHand, 10, C(skinDark));
    DrawCircleV(Add(backShoulder, Scale(V(backHand.x - backShoulder.x, backHand.y - backShoulder.y), 0.45f)), 5, C(gold)); // armband
    DrawConch(backHand);

    // Legs: golden skin below the dhoti, gold anklets, bare feet
    DrawLineEx(V(x - 10, hip + 30), V(x - 16, y - 4), 11, C(skin));
    DrawLineEx(V(x + 10, hip + 30), V(x + 18, y - 4), 11, C(skin));
    DrawRectangle((int)x - 22, (int)y - 14, 12, 4, C(gold));
    DrawRectangle((int)x + 12, (int)y - 14, 12, 4, C(gold));
    DrawEllipse((int)x - 13, (int)y - 2, 11, 5, C(skinDark));
    DrawEllipse((int)x + 23, (int)y - 2, 11, 5, C(skinDark));

    // Blue dhoti with gold belt
    Quad(V(x - 24, hip - 10), V(x + 24, hip - 10), V(x + 30, hip + 36), V(x - 30, hip + 36), C(blue));
    DrawLineEx(V(x, hip - 6), V(x + 4, hip + 34), 4, C(blueDark));
    DrawRectangle((int)x - 24, (int)hip - 14, 48, 7, C(gold));
    DrawCircle((int)x, (int)hip - 10, 4, C(Color{60, 110, 220, 255}));

    // Bare golden torso with pearl necklaces
    DrawRectangleRounded(Rectangle{x - 20, hip - 66, 40, 58}, 0.35f, 6, C(skin));
    DrawLineEx(V(x - 12, hip - 44), V(x - 2, hip - 42), 2, C(skinDark));
    DrawLineEx(V(x + 2, hip - 42), V(x + 12, hip - 44), 2, C(skinDark));
    for (int k = 0; k < 3; k++)
        for (int i = 0; i <= 8; i++)
        {
            Vector2 pt = Add(V(x, hip - 66), Scale(Dir(20 + i * 17.5f), 12.0f + k * 8));
            DrawCircleV(pt, 2.2f, C(k == 1 ? gold : WHITE));
        }
    DrawCircle((int)x, (int)hip - 40, 4, C(Color{60, 110, 220, 255}));

    // Head: long hair, face, earring, tall jeweled crown
    DrawEllipse((int)head.x - 15, (int)head.y + 14, 9, 28, C(Color{70, 45, 25, 255})); // long hair down his back
    DrawCircleV(head, 18, C(skin));
    DrawCircleSector(V(head.x - 1, head.y - 4), 18.5f, 180, 360, 20, C(Color{70, 45, 25, 255}));
    Quad(V(head.x - 15, head.y - 10), V(head.x + 15, head.y - 10), V(head.x + 10, head.y - 34), V(head.x - 10, head.y - 34), C(gold));
    Tri(V(head.x - 6, head.y - 34), V(head.x + 6, head.y - 34), V(head.x, head.y - 48), C(gold));
    DrawCircle((int)head.x, (int)head.y - 22, 5, C(Color{40, 90, 210, 255}));
    DrawCircle((int)head.x - 9, (int)head.y - 16, 2.5f, C(Color{200, 40, 60, 255}));
    DrawCircle((int)head.x + 9, (int)head.y - 16, 2.5f, C(Color{200, 40, 60, 255}));
    DrawLineEx(V(head.x - 15, head.y - 10), V(head.x + 15, head.y - 10), 3, C(Color{255, 225, 120, 255}));
    DrawCircle((int)head.x - 4, (int)head.y + 8, 3, C(gold)); // earring
    DrawCircle((int)head.x + 9, (int)head.y + 1, 2.5f, C(Color{30, 20, 20, 255}));
    DrawLineEx(V(head.x + 5, head.y - 3), V(head.x + 13, head.y - 4), 2, C(Color{70, 45, 25, 255}));

    // Front arm with armband, raising the vajra
    Vector2 frontHand = Add(frontShoulder, Scale(Dir(swingAngle + 20), 32));
    DrawLineEx(frontShoulder, frontHand, 10, C(skin));
    DrawCircleV(Add(frontShoulder, Scale(Dir(swingAngle + 20), 14)), 5, C(gold));
    DrawVajra(Add(frontHand, Scale(Dir(swingAngle), 6)), swingAngle + 90, thunderboltActive ? 1.0f : 0.0f, time);
    DrawCircleV(frontHand, 6, C(skin));

    gFlash = 0;
}

// Bhairava's black dog, sitting beside Sanjay
void DrawDog(float x, float y, float time)
{
    Color fur = {30, 28, 32, 255};
    DrawEllipse((int)x, (int)y + 3, 36, 8, Fade(BLACK, 0.3f));
    float wag = sinf(time * 8) * 10;
    DrawLineEx(V(x + 26, y - 28), V(x + 44, y - 46 + wag), 6, fur); // tail
    DrawEllipse((int)x + 8, (int)y - 26, 26, 16, fur);              // body
    DrawLineEx(V(x + 22, y - 18), V(x + 24, y), 7, fur);            // back leg
    DrawLineEx(V(x - 12, y - 34), V(x - 14, y), 7, fur);            // front legs
    DrawLineEx(V(x - 4, y - 30), V(x - 4, y), 7, fur);
    DrawCircle((int)x - 16, (int)y - 50, 12, fur);    // head
    DrawEllipse((int)x - 28, (int)y - 46, 9, 6, fur); // snout
    DrawCircle((int)x - 35, (int)y - 47, 2.5f, Color{10, 10, 10, 255});
    Tri(V(x - 12, y - 60), V(x - 4, y - 58), V(x - 6, y - 72), fur);              // ear
    DrawCircle((int)x - 19, (int)y - 53, 2, Color{230, 190, 80, 255});            // eye glint
    DrawLineEx(V(x - 22, y - 40), V(x - 6, y - 42), 3, Color{220, 180, 60, 255}); // gold collar
}

// Sanjay as Bhairava: blue skin, four arms, fiery halo, crown and tilak, beads, tiger-skin sash, trident
void DrawSanjay(const FighterAnim &a, float time)
{
    DrawDog(a.home.x + 95, a.home.y, time);

    float bob = sinf(time * 2.4f + 1) * 3;
    float shakeX = sinf(time * 70) * a.shake * 7;
    float x = a.home.x - EaseOut(a.lunge) * 230 + shakeX, y = a.home.y;

    if (a.glow > 0) // regeneration aura
    {
        float pulse = 1 + sinf(time * 12) * 0.08f;
        DrawEllipse((int)x, (int)y - 80, 75 * pulse, 115 * pulse, Fade(Color{80, 255, 120, 255}, 0.25f * a.glow));
        DrawEllipse((int)x, (int)y - 80, 55 * pulse, 95 * pulse, Fade(Color{150, 255, 170, 255}, 0.2f * a.glow));
    }

    gFlash = a.flash;
    Color skin = {85, 115, 200, 255}, skinDark = {60, 85, 160, 255}, gold = {240, 195, 70, 255};
    Color hair = {25, 22, 30, 255};

    DrawEllipse((int)x, (int)y + 4, 58, 12, Fade(BLACK, 0.35f));
    float hip = y - 80 + bob;
    Vector2 head = V(x - 3, hip - 96);

    // Fiery halo: flickering flames around a glowing ring
    DrawCircleV(head, 44, Fade(Color{255, 120, 30, 255}, 0.3f));
    for (int i = 0; i < 16; i++)
    {
        float ang = i * 22.5f, flick = 10 + sinf(time * 11 + i * 1.7f) * 5;
        Vector2 dir = Dir(ang), side = Dir(ang + 90);
        Vector2 base = Add(head, Scale(dir, 32));
        Tri(Add(base, Scale(side, 7)), Add(base, Scale(side, -7)), Add(base, Scale(dir, flick + 8)), C(Color{255, 140, 40, 255}));
        Tri(Add(base, Scale(side, 4)), Add(base, Scale(side, -4)), Add(base, Scale(dir, flick)), C(Color{255, 220, 90, 255}));
    }

    // Long matted hair falling behind the shoulders
    DrawEllipse((int)head.x + 8, (int)head.y + 30, 22, 44, C(hair));

    // Upper (back) arms: one holds a damaru drum, one a golden bowl
    Vector2 shL = V(x - 26, hip - 68), shR = V(x + 26, hip - 68);
    Vector2 upL = V(x - 50, hip - 112 + sinf(time * 2) * 3), upR = V(x + 48, hip - 110 - sinf(time * 2) * 3);
    DrawLineEx(shL, upL, 11, C(skinDark));
    DrawLineEx(shR, upR, 11, C(skinDark));
    Tri(V(upL.x - 9, upL.y - 16), V(upL.x + 9, upL.y - 16), upL, C(Color{180, 130, 70, 255}));
    Tri(V(upL.x - 9, upL.y + 16), V(upL.x + 9, upL.y + 16), upL, C(Color{180, 130, 70, 255}));
    DrawCircleV(upL, 5, C(skin));
    DrawCircleSector(V(upR.x, upR.y - 4), 11, 0, 180, 12, C(gold));
    DrawCircleV(upR, 5, C(skin));

    // Legs: blue skin, gold anklets, bare feet
    DrawLineEx(V(x - 13, hip + 20), V(x - 20, y - 4), 15, C(skin));
    DrawLineEx(V(x + 13, hip + 20), V(x + 20, y - 4), 15, C(skin));
    DrawRectangle((int)x - 28, (int)y - 16, 16, 5, C(gold));
    DrawRectangle((int)x + 12, (int)y - 16, 16, 5, C(gold));
    DrawEllipse((int)x - 26, (int)y - 2, 13, 6, C(skinDark));
    DrawEllipse((int)x + 16, (int)y - 2, 13, 6, C(skinDark));

    // Dark garment with tiger-skin sash and red-gold belt
    Quad(V(x - 30, hip - 14), V(x + 30, hip - 14), V(x + 34, hip + 30), V(x - 34, hip + 30), C(Color{35, 30, 40, 255}));
    Quad(V(x - 30, hip - 14), V(x + 6, hip - 14), V(x - 4, hip + 22), V(x - 30, hip + 12), C(Color{225, 140, 50, 255}));
    for (int i = 0; i < 4; i++)
        DrawLineEx(V(x - 27 + i * 8.0f, hip - 12), V(x - 30 + i * 8.0f, hip + 10), 2.5f, C(Color{40, 25, 20, 255}));
    DrawRectangle((int)x - 31, (int)hip - 18, 62, 8, C(Color{180, 40, 45, 255}));
    DrawRectangle((int)x - 31, (int)hip - 18, 62, 2, C(gold));

    // Bare blue torso, rudraksha beads and gold chain, serpent around the neck
    DrawRectangleRounded(Rectangle{x - 28, hip - 78, 56, 66}, 0.35f, 6, C(skin));
    DrawLineEx(V(x - 16, hip - 54), V(x - 3, hip - 51), 2, C(skinDark));
    DrawLineEx(V(x + 3, hip - 51), V(x + 16, hip - 54), 2, C(skinDark));
    for (int i = 0; i <= 10; i++)
        DrawCircleV(Add(V(x, hip - 78), Scale(Dir(15 + i * 15), 24)), 3, C(Color{110, 60, 35, 255}));
    for (int i = 0; i <= 8; i++)
        DrawCircleV(Add(V(x, hip - 78), Scale(Dir(25 + i * 16), 15)), 2, C(gold));
    DrawLineEx(V(x - 20, hip - 76), V(x - 24, hip - 40), 5, C(Color{60, 140, 80, 255}));
    DrawLineEx(V(x + 20, hip - 76), V(x + 22, hip - 46), 5, C(Color{60, 140, 80, 255}));
    DrawCircle((int)x + 22, (int)hip - 44, 5, C(Color{60, 140, 80, 255}));

    // Head: blue face, beard and mustache, tilak with third eye, tall gold crown
    DrawCircleV(head, 20, C(skin));
    DrawCircleSector(V(head.x - 1, head.y + 8), 15, 10, 170, 16, C(hair));
    DrawLineEx(V(head.x - 14, head.y + 6), V(head.x + 2, head.y + 6), 3, C(hair));
    DrawLineEx(V(head.x - 12, head.y - 8), V(head.x + 2, head.y - 8), 2, C(WHITE));
    DrawLineEx(V(head.x - 12, head.y - 5), V(head.x + 2, head.y - 5), 2, C(WHITE));
    DrawCircle((int)head.x - 5, (int)head.y - 11, 2.5f, C(Color{220, 40, 40, 255}));
    DrawCircle((int)head.x - 10, (int)head.y, 2.5f, C(Color{240, 240, 240, 255}));
    DrawCircle((int)head.x - 11, (int)head.y, 1.4f, C(Color{20, 15, 15, 255}));
    Quad(V(head.x - 17, head.y - 14), V(head.x + 17, head.y - 14), V(head.x + 11, head.y - 38), V(head.x - 11, head.y - 38), C(gold));
    Tri(V(head.x - 7, head.y - 38), V(head.x + 7, head.y - 38), V(head.x, head.y - 52), C(gold));
    DrawCircle((int)head.x, (int)head.y - 26, 5, C(Color{200, 40, 50, 255}));
    DrawLineEx(V(head.x - 17, head.y - 14), V(head.x + 17, head.y - 14), 3, C(Color{255, 225, 120, 255}));

    // Trident (trishula): upright at rest, thrusts toward the enemy on the left
    float tAngle = Lerp(-100, -172, EaseOut(a.swing));
    Vector2 shoulder = V(x - 22, hip - 66);
    Vector2 hand = Add(shoulder, Scale(Dir(tAngle - 60), 30)); // held out to the side, clear of his face
    Vector2 d = Dir(tAngle), p = Dir(tAngle + 90);
    Vector2 butt = Add(hand, Scale(d, -45)), top = Add(hand, Scale(d, 95));
    DrawLineEx(butt, top, 6, C(Color{120, 110, 100, 255}));
    DrawLineEx(Add(top, Scale(p, -14)), Add(top, Scale(p, 14)), 5, C(Color{200, 205, 215, 255}));
    DrawLineEx(top, Add(top, Scale(d, 28)), 5, C(Color{220, 225, 235, 255}));
    for (int s = -1; s <= 1; s += 2)
    {
        Vector2 base = Add(top, Scale(p, 14.0f * s));
        Vector2 mid = Add(base, Add(Scale(d, 12), Scale(p, 3.0f * s)));
        DrawLineEx(base, mid, 4, C(Color{220, 225, 235, 255}));
        DrawLineEx(mid, Add(mid, Add(Scale(d, 10), Scale(p, -3.0f * s))), 4, C(Color{220, 225, 235, 255}));
    }
    Vector2 drum = Add(Add(top, Scale(d, -16)), Scale(p, 9)); // small damaru tied below the prongs
    DrawCircleV(drum, 5, C(Color{180, 130, 70, 255}));

    // Front arm gripping the trident
    DrawLineEx(shoulder, hand, 13, C(skin));
    DrawCircleV(Add(shoulder, Scale(Dir(tAngle - 60), 14)), 6, C(gold));
    DrawCircleV(hand, 7, C(skin));

    gFlash = 0;
}

// ===================== UI =====================
struct Button
{
    Rectangle rect;
    const char *label;
    bool enabled;
};

bool DrawButton(const Button &b, Color base)
{
    Vector2 m = GetMousePosition();
    bool hover = b.enabled && CheckCollisionPointRec(m, b.rect);
    Color fill = !b.enabled ? Color{70, 70, 75, 220} : hover ? Mix(base, WHITE, 0.25f)
                                                             : base;
    DrawRectangleRounded(Rectangle{b.rect.x + 3, b.rect.y + 4, b.rect.width, b.rect.height}, 0.25f, 6, Fade(BLACK, 0.4f));
    DrawRectangleRounded(b.rect, 0.25f, 6, fill);
    DrawRectangleLinesEx(b.rect, 2, Fade(WHITE, b.enabled ? 0.5f : 0.15f));
    int size = 18;
    TextCentered(b.label, (int)(b.rect.x + b.rect.width / 2), (int)(b.rect.y + b.rect.height / 2 - size / 2), size,
                 b.enabled ? WHITE : Color{150, 150, 155, 255});
    return hover && IsMouseButtonReleased(MOUSE_BUTTON_LEFT);
}

void DrawHealthPanel(int x, int y, const Fighter &f, Color barColor, const char *extra, bool alignRight)
{
    int w = 300;
    DrawRectangleRounded(Rectangle{(float)x, (float)y, (float)w, 74}, 0.2f, 6, Fade(BLACK, 0.55f));
    int nameX = alignRight ? x + w - 14 - MeasureText(f.getName().c_str(), 24) : x + 14;
    TextShadow(f.getName().c_str(), nameX, y + 8, 24, WHITE);

    float pct = f.shownHealth / f.getMaxHealth();
    Rectangle bar = {(float)x + 14, (float)y + 38, (float)w - 28, 16};
    DrawRectangleRec(bar, Color{40, 20, 20, 255});
    Rectangle fill = bar;
    fill.width *= std::clamp(pct, 0.0f, 1.0f);
    if (alignRight)
        fill.x = bar.x + bar.width - fill.width;
    Color c = pct > 0.5f ? barColor : pct > 0.25f ? Color{230, 180, 50, 255}
                                                  : Color{220, 60, 50, 255};
    DrawRectangleRec(fill, c);
    DrawRectangleLinesEx(bar, 2, Fade(WHITE, 0.6f));

    std::string hp = std::to_string(f.getHealth()) + "/" + std::to_string(f.getMaxHealth());
    int hpX = alignRight ? x + 14 : x + w - 14 - MeasureText(hp.c_str(), 16);
    DrawText(hp.c_str(), hpX, y + 58, 16, Color{230, 230, 230, 255});
    int exX = alignRight ? x + w - 14 - MeasureText(extra, 16) : x + 14;
    DrawText(extra, exX, y + 58, 16, Color{240, 210, 120, 255});
}

// ===================== Game state =====================
enum class State
{
    CallCoin,
    Flipping,
    CoinResult,
    Choose,
    Animating,
    GameOver
};
enum class ActionType
{
    ShahAttack,
    SanjayAttack,
    SanjayRegen
};
struct Action
{
    ActionType type;
    float t = 0;
    bool impactDone = false;
};

struct Game
{
    ShahRukh shah;
    Sanjay sanjay;
    FighterAnim shahAnim, sanjayAnim;
    State state = State::CallCoin;
    std::deque<Action> actions;
    std::vector<FloatText> floats;
    std::vector<Particle> particles;
    std::vector<Slash> slashes;
    std::deque<std::string> log;
    float time = 0, stateTime = 0, screenShake = 0, hype = 0, lightning = 0;
    Vector2 lightningAt = {0, 0}; // hype: how excited the crowd is
    int turn = 0;
    bool calledHeads = true, landedHeads = true, shahGoesFirst = true, thunderboltThisTurn = false, shahWon = false;

    Game() { reset(); }

    void reset()
    {
        shah = ShahRukh();
        sanjay = Sanjay();
        shahAnim = FighterAnim();
        shahAnim.home = V(250, 420);
        sanjayAnim = FighterAnim();
        sanjayAnim.home = V(710, 420);
        actions.clear();
        floats.clear();
        particles.clear();
        slashes.clear();
        log.clear();
        turn = 0;
        thunderboltThisTurn = false;
        setState(State::CallCoin);
        addLog("Call the coin toss to decide who strikes first!");
    }

    void setState(State s)
    {
        state = s;
        stateTime = 0;
    }
    void addLog(const std::string &s)
    {
        log.push_back(s);
        while (log.size() > 3)
            log.pop_front();
    }

    Vector2 chest(const FighterAnim &a, bool isShah) const
    {
        float x = isShah ? a.home.x + EaseOut(a.lunge) * 230 : a.home.x - EaseOut(a.lunge) * 230;
        return V(x, a.home.y - (isShah ? 120 : 135));
    }

    void spawnSparks(Vector2 at, Color c, int count, float speed)
    {
        for (int i = 0; i < count; i++)
        {
            float ang = randomFloat(0, 360), spd = randomFloat(speed * 0.4f, speed);
            float life = randomFloat(0.3f, 0.7f);
            particles.push_back({at, Scale(Dir(ang), spd), c, life, life, randomFloat(2, 5)});
        }
    }
    void floatText(const std::string &s, Vector2 at, Color c) { floats.push_back({s, at, c, 0}); }

    // ----- Player choices -----
    void callCoin(bool heads)
    {
        calledHeads = heads;
        landedHeads = randomInt(0, 1) == 0;
        shahGoesFirst = (landedHeads == calledHeads);
        setState(State::Flipping);
    }

    void chooseAttack(bool thunderbolt)
    {
        turn++;
        thunderboltThisTurn = thunderbolt;
        shah.readyThunderbolt(thunderbolt);
        bool shahFirst = thunderbolt || shahGoesFirst;
        addLog("--- Turn " + std::to_string(turn) + " ---");
        if (thunderbolt && !shahGoesFirst)
            addLog("The THUNDERBOLT gives Shah Rukh priority!");
        if (shahFirst)
        {
            actions.push_back({ActionType::ShahAttack});
            actions.push_back({ActionType::SanjayAttack});
        }
        else
        {
            actions.push_back({ActionType::SanjayAttack});
            actions.push_back({ActionType::ShahAttack});
        }
        setState(State::Animating);
    }

    // ----- Battle actions: logic is applied at the moment of impact -----
    void impact(Action &act)
    {
        if (act.type == ActionType::ShahAttack)
        {
            bool bolt = shah.isThunderboltReady();
            int dmg = shah.attack(sanjay);
            Vector2 hit = chest(sanjayAnim, false);
            sanjayAnim.flash = 1;
            sanjayAnim.shake = 1;
            hype = std::max(hype, bolt ? 1.0f : 0.5f);
            slashes.push_back({hit, bolt ? Color{170, 210, 255, 255} : Color{255, 230, 150, 255}, bolt, 0});
            spawnSparks(hit, bolt ? Color{180, 220, 255, 255} : Color{255, 230, 160, 255}, bolt ? 40 : 18, bolt ? 440 : 300);
            floatText("-" + std::to_string(dmg), V(hit.x, hit.y - 40), Color{255, 90, 80, 255});
            if (bolt)
            {
                screenShake = 1;
                lightning = 0.35f;
                lightningAt = hit;
                floatText("-" + std::to_string(THUNDERBOLT_COST), V(chest(shahAnim, true).x, chest(shahAnim, true).y - 60), Color{255, 170, 60, 255});
                addLog("Shah Rukh hurls a THUNDERBOLT for " + std::to_string(dmg) + "! (costs " + std::to_string(THUNDERBOLT_COST) + " HP)");
            }
            else
            {
                addLog("Shah Rukh strikes Sanjay with his vajra for " + std::to_string(dmg) + " damage.");
            }
        }
        else if (act.type == ActionType::SanjayAttack)
        {
            if (!sanjay.isAlive())
                return;
            int dmg = sanjay.attack(shah);
            Vector2 hit = chest(shahAnim, true);
            shahAnim.flash = 1;
            shahAnim.shake = 1;
            hype = std::max(hype, 0.5f);
            slashes.push_back({hit, Color{255, 120, 90, 255}, false, 0});
            spawnSparks(hit, Color{255, 150, 90, 255}, 20, 320);
            floatText("-" + std::to_string(dmg), V(hit.x, hit.y - 40), Color{255, 90, 80, 255});
            addLog("Sanjay strikes Shah Rukh with his trident for " + std::to_string(dmg) + ".");
        }
        else // regeneration
        {
            int amount = sanjay.regenerate();
            sanjayAnim.glow = 1;
            hype = 1;
            Vector2 at = chest(sanjayAnim, false);
            for (int i = 0; i < 40; i++)
            {
                float life = randomFloat(0.6f, 1.2f);
                particles.push_back({V(at.x + randomFloat(-50, 50), at.y + randomFloat(0, 120)), V(randomFloat(-20, 20), randomFloat(-140, -60)),
                                     Color{120, 255, 140, 255}, life, life, randomFloat(2, 5)});
            }
            floatText("+" + std::to_string(amount), V(at.x, at.y - 50), Color{120, 255, 140, 255});
            addLog("Sanjay REGENERATES " + std::to_string(amount) + " HP!");
        }
    }

    // Called when an action's animation finishes
    void finishAction(const Action &act)
    {
        if (act.type == ActionType::ShahAttack)
        {
            if (sanjay.shouldRegenerate())
            {
                actions.push_front({ActionType::SanjayRegen});
                return;
            }
            if (sanjay.isDefeated())
                endBattle(true);
        }
        else if (act.type == ActionType::SanjayAttack)
        {
            if (!shah.isAlive())
                endBattle(false);
        }
    }

    void endBattle(bool shahWins)
    {
        shahWon = shahWins;
        actions.clear();
        addLog(shahWins ? "Sanjay has been defeated!" : "Shah Rukh has been defeated!");
        setState(State::GameOver);
    }

    // ----- Per-frame update -----
    void update(float dt)
    {
        time += dt;
        stateTime += dt;

        if (state == State::CallCoin)
        {
            if (IsKeyPressed(KEY_H))
                callCoin(true);
            else if (IsKeyPressed(KEY_T))
                callCoin(false);
        }
        else if (state == State::Flipping && stateTime > 1.6f)
        {
            setState(State::CoinResult);
            addLog(std::string("The coin lands on ") + (landedHeads ? "HEADS" : "TAILS") +
                   (shahGoesFirst ? ". You called it! Shah Rukh strikes first." : ". Wrong call! Sanjay strikes first."));
        }
        else if (state == State::CoinResult)
        {
            if (IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_SPACE))
                setState(State::Choose);
        }
        else if (state == State::Choose)
        {
            if (IsKeyPressed(KEY_A))
                chooseAttack(false);
            else if (IsKeyPressed(KEY_D) && shah.canUseThunderbolt())
                chooseAttack(true);
        }
        else if (state == State::Animating)
        {
            if (actions.empty())
                setState(State::Choose);
            else
            {
                Action &act = actions.front();
                act.t += dt;
                float dur = act.type == ActionType::SanjayRegen ? REGEN_TIME : ACTION_TIME;
                float p = std::min(1.0f, act.t / dur);

                // Lunge in, strike at the halfway point, pull back
                if (act.type != ActionType::SanjayRegen)
                {
                    FighterAnim &who = act.type == ActionType::ShahAttack ? shahAnim : sanjayAnim;
                    bool canAct = act.type == ActionType::ShahAttack || sanjay.isAlive();
                    who.lunge = canAct ? sinf(p * PI) : 0;
                    who.swing = canAct ? std::clamp((p - 0.25f) / 0.3f, 0.0f, 1.0f) * (p < 0.8f ? 1.0f : (1 - p) / 0.2f) : 0;
                }
                float impactAt = act.type == ActionType::SanjayRegen ? 0.25f : 0.5f;
                if (!act.impactDone && p >= impactAt)
                {
                    act.impactDone = true;
                    impact(act);
                }
                if (p >= 1)
                {
                    Action done = act;
                    actions.pop_front();
                    shahAnim.lunge = sanjayAnim.lunge = shahAnim.swing = sanjayAnim.swing = 0;
                    finishAction(done);
                    if (state == State::Animating && actions.empty())
                    {
                        thunderboltThisTurn = false;
                        setState(State::Choose);
                    }
                }
            }
        }
        else if (state == State::GameOver)
        {
            if (IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_SPACE))
                reset();
        }

        // Decay effects
        for (FighterAnim *a : {&shahAnim, &sanjayAnim})
        {
            a->flash = std::max(0.0f, a->flash - dt * 4);
            a->shake = std::max(0.0f, a->shake - dt * 3);
            a->glow = std::max(0.0f, a->glow - dt * 0.6f);
        }
        screenShake = std::max(0.0f, screenShake - dt * 2.5f);
        lightning = std::max(0.0f, lightning - dt);
        hype = std::max(state == State::GameOver ? 0.6f : 0.0f, hype - dt * 0.7f); // crowd keeps cheering at the end
        for (Fighter *f : {(Fighter *)&shah, (Fighter *)&sanjay})
            f->shownHealth += (f->getHealth() - f->shownHealth) * std::min(1.0f, dt * 6);

        for (auto &f : floats)
        {
            f.t += dt;
            f.pos.y -= 45 * dt;
        }
        floats.erase(std::remove_if(floats.begin(), floats.end(), [](const FloatText &f)
                                    { return f.t > 1.2f; }),
                     floats.end());
        for (auto &p : particles)
        {
            p.life -= dt;
            p.pos = Add(p.pos, Scale(p.vel, dt));
            p.vel.y += 300 * dt;
        }
        particles.erase(std::remove_if(particles.begin(), particles.end(), [](const Particle &p)
                                       { return p.life <= 0; }),
                        particles.end());
        for (auto &s : slashes)
            s.t += dt;
        slashes.erase(std::remove_if(slashes.begin(), slashes.end(), [](const Slash &s)
                                     { return s.t > 0.35f; }),
                      slashes.end());
    }

    // ----- Drawing -----
    void draw()
    {
        DrawArena(time, hype);

        // Draw the attacker last so it appears in front
        bool shahInFront = !actions.empty() && actions.front().type == ActionType::ShahAttack;
        bool thunderboltPose = thunderboltThisTurn;
        if (shahInFront)
        {
            DrawSanjay(sanjayAnim, time);
            DrawShahRukh(shahAnim, time, thunderboltPose);
        }
        else
        {
            DrawShahRukh(shahAnim, time, thunderboltPose);
            DrawSanjay(sanjayAnim, time);
        }

        // Indra's lightning strikes the target on a Thunderbolt hit
        if (lightning > 0)
        {
            float alpha = lightning / 0.35f;
            Vector2 prev = V(lightningAt.x + randomFloat(-30, 30), 0);
            for (int i = 1; i <= 8; i++)
            {
                Vector2 next = i == 8 ? lightningAt : V(lightningAt.x + randomFloat(-28, 28), lightningAt.y * i / 8.0f);
                DrawLineEx(prev, next, 12, Fade(Color{150, 190, 255, 255}, 0.35f * alpha));
                DrawLineEx(prev, next, 4, Fade(WHITE, alpha));
                prev = next;
            }
            DrawRectangle(0, 0, SCREEN_W, SCREEN_H, Fade(WHITE, 0.25f * alpha * alpha));
        }

        // Slash arcs
        for (auto &s : slashes)
        {
            float p = s.t / 0.35f, alpha = 1 - p;
            float r = 50 + p * 30;
            DrawRing(s.pos, r - 6, r, -60 + p * 40, 60 + p * 40, 24, Fade(s.color, alpha));
            if (s.twin)
                DrawRing(V(s.pos.x, s.pos.y + 18), r - 5, r + 10, 120 + p * 40, 240 + p * 40, 24, Fade(s.color, alpha));
        }
        for (auto &p : particles)
            DrawCircleV(p.pos, p.size * (p.life / p.maxLife), Fade(p.color, p.life / p.maxLife));
        for (auto &f : floats)
        {
            float alpha = f.t < 0.9f ? 1 : 1 - (f.t - 0.9f) / 0.3f;
            int size = 34;
            int w = MeasureText(f.text.c_str(), size);
            DrawText(f.text.c_str(), (int)f.pos.x - w / 2 + 2, (int)f.pos.y + 2, size, Fade(BLACK, alpha * 0.8f));
            DrawText(f.text.c_str(), (int)f.pos.x - w / 2, (int)f.pos.y, size, Fade(f.color, alpha));
        }

        // Health panels
        std::string boltInfo = "Thunderbolt: " + std::to_string(shah.getThunderboltUses());
        std::string regenInfo = "Regen: " + std::to_string(sanjay.getRegens());
        DrawHealthPanel(16, 14, shah, Color{70, 200, 120, 255}, boltInfo.c_str(), false);
        DrawHealthPanel(SCREEN_W - 316, 14, sanjay, Color{70, 200, 120, 255}, regenInfo.c_str(), true);
        if (turn > 0)
            TextCentered(("TURN " + std::to_string(turn)).c_str(), SCREEN_W / 2, 22, 28, Color{255, 230, 160, 255});

        // Battle log
        DrawRectangleRounded(Rectangle{16, 446, 560, 80}, 0.15f, 6, Fade(BLACK, 0.6f));
        int ly = 456;
        for (size_t i = 0; i < log.size(); i++, ly += 22)
            DrawText(log[i].c_str(), 28, ly, 16, i + 1 == log.size() ? WHITE : Color{180, 180, 185, 255});

        // Controls for the current state
        if (state == State::CallCoin)
        {
            DrawRectangle(0, 0, SCREEN_W, SCREEN_H, Fade(BLACK, 0.35f));
            TextCentered("SANJAY  vs  SHAH RUKH", SCREEN_W / 2, 130, 52, Color{255, 220, 140, 255});
            TextCentered("You are Shah Rukh. Call the coin toss!", SCREEN_W / 2, 196, 22, WHITE);
            if (DrawButton({{600, 452, 160, 64}, "HEADS (H)", true}, Color{60, 120, 190, 255}))
                callCoin(true);
            if (DrawButton({{776, 452, 160, 64}, "TAILS (T)", true}, Color{60, 120, 190, 255}))
                callCoin(false);
        }
        else if (state == State::Flipping || state == State::CoinResult)
        {
            float p = std::min(1.0f, stateTime / 1.6f);
            float cy = 230 - sinf(p * PI) * 120;
            float spin = state == State::Flipping ? fabsf(cosf(stateTime * 14)) : 1;
            Color gold = {235, 190, 60, 255};
            DrawEllipse(SCREEN_W / 2, (int)cy, 42 * spin + 2, 42, Color{160, 120, 30, 255});
            DrawEllipse(SCREEN_W / 2, (int)cy, 36 * spin + 1, 36, gold);
            if (state == State::CoinResult || spin > 0.6f)
            {
                const char *face = (state == State::CoinResult ? landedHeads : (int)(stateTime * 4) % 2 == 0) ? "H" : "T";
                if (spin > 0.6f)
                    TextCentered(face, SCREEN_W / 2, (int)cy - 18, 38, Color{120, 80, 20, 255});
            }
            if (state == State::CoinResult)
            {
                TextCentered(shahGoesFirst ? "You called it! Shah Rukh strikes first." : "Wrong call! Sanjay strikes first.",
                             SCREEN_W / 2, 290, 26, WHITE);
                if (DrawButton({{690, 452, 246, 64}, "FIGHT! (Enter)", true}, Color{190, 70, 50, 255}))
                    setState(State::Choose);
            }
        }
        else if (state == State::Choose)
        {
            if (DrawButton({{592, 452, 150, 64}, "ATTACK (A)", true}, Color{190, 70, 50, 255}))
                chooseAttack(false);
            if (DrawButton({{752, 452, 192, 64}, "THUNDERBOLT (D)", shah.canUseThunderbolt()}, Color{200, 150, 40, 255}))
                chooseAttack(true);
            const char *hint = shah.getThunderboltUses() > 0 ? (shah.canUseThunderbolt() ? "Thunderbolt: 2x damage, costs 5 HP, strikes first"
                                                                                         : "Too hurt to call the Thunderbolt!")
                                                             : "Thunderbolt used. Keep fighting!";
            TextCentered(hint, 768, 426, 15, Color{255, 230, 170, 255});
        }
        else if (state == State::GameOver)
        {
            float a = std::min(1.0f, stateTime * 2);
            DrawRectangle(0, 0, SCREEN_W, SCREEN_H, Fade(BLACK, 0.45f * a));
            const char *msg = shahWon ? "SHAH RUKH WINS!" : "SANJAY WINS!";
            TextCentered(msg, SCREEN_W / 2, 170, 64, Fade(shahWon ? Color{120, 200, 255, 255} : Color{255, 120, 100, 255}, a));
            TextCentered(("Battle lasted " + std::to_string(turn) + " turns").c_str(), SCREEN_W / 2, 250, 24, Fade(WHITE, a));
            if (DrawButton({{690, 452, 246, 64}, "PLAY AGAIN (Enter)", true}, Color{60, 140, 90, 255}))
                reset();
        }
    }
};

Game *game = nullptr;

void UpdateDrawFrame()
{
    game->update(GetFrameTime());
    BeginDrawing();
    ClearBackground(BLACK);
    // Screen shake on big hits
    Camera2D cam = {};
    cam.zoom = 1;
    cam.offset = V(sinf(game->time * 90) * game->screenShake * 8, cosf(game->time * 77) * game->screenShake * 6);
    BeginMode2D(cam);
    game->draw();
    EndMode2D();

    EndDrawing();
}

int main()
{
    SetConfigFlags(FLAG_MSAA_4X_HINT);
    InitWindow(SCREEN_W, SCREEN_H, "Sanjay vs Shah Rukh");
    game = new Game();
#if defined(PLATFORM_WEB)
    emscripten_set_main_loop(UpdateDrawFrame, 0, 1);
#else
    SetTargetFPS(60);
    while (!WindowShouldClose())
        UpdateDrawFrame();
#endif
    delete game;
    CloseWindow();
    return 0;
}