// Ludo Wood Edition - C++17 / raylib 5.5
// Build (Linux):   g++ -std=c++17 -O2 main.cpp -o ludo -lraylib -lGL -lm -lpthread -ldl -lrt -lX11
// Build (Windows): g++ -std=c++17 -O2 main.cpp -o ludo.exe -lraylib -lopengl32 -lgdi32 -lwinmm
// Build (macOS):   clang++ -std=c++17 -O2 main.cpp -o ludo $(pkg-config --cflags --libs raylib)

#include "raylib.h"
#include "rlgl.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace {

// ---------- Constants ----------
constexpr float VW = 540, VH = 800;                // virtual screen
constexpr float BX = 6, BY = 70, BS = 528;         // board position and size
constexpr float S = BS / 15.0f;                    // tile size
constexpr float K = BS / 900.0f;                   // scale from the original 900px canvas

struct Cell { float r, c; };

struct Player {
    const char* name;
    Color color;
    int start;
    Cell yard;
};

const std::array<Player, 4> PLAYERS = {{
    {"Red",    {225, 29, 29, 255}, 0,  {0, 0}},
    {"Blue",   {22, 86, 230, 255}, 13, {0, 9}},
    {"Yellow", {245, 196, 0, 255}, 26, {9, 9}},
    {"Green",  {22, 163, 29, 255}, 39, {9, 0}},
}};

const Color INK   = {44, 21, 9, 255};
const Color DARK  = {36, 19, 9, 225};
const Color CREAM = {255, 251, 235, 255};

const Cell RING[52] = {
    {6,1},{6,2},{6,3},{6,4},{6,5},{5,6},{4,6},{3,6},{2,6},{1,6},{0,6},{0,7},{0,8},
    {1,8},{2,8},{3,8},{4,8},{5,8},{6,9},{6,10},{6,11},{6,12},{6,13},{6,14},{7,14},{8,14},
    {8,13},{8,12},{8,11},{8,10},{8,9},{9,8},{10,8},{11,8},{12,8},{13,8},{14,8},{14,7},{14,6},
    {13,6},{12,6},{11,6},{10,6},{9,6},{8,5},{8,4},{8,3},{8,2},{8,1},{8,0},{7,0},{6,0}
};

const Cell HOME[4][6] = {
    {{7,1},{7,2},{7,3},{7,4},{7,5},{7,6}},
    {{1,7},{2,7},{3,7},{4,7},{5,7},{6,7}},
    {{7,13},{7,12},{7,11},{7,10},{7,9},{7,8}},
    {{13,7},{12,7},{11,7},{10,7},{9,7},{8,7}}
};

const Cell YARD[4][4] = {
    {{2,2},{2,4},{4,2},{4,4}},
    {{2,11},{2,13},{4,11},{4,13}},
    {{11,11},{11,13},{13,11},{13,13}},
    {{11,2},{11,4},{13,2},{13,4}}
};

const int SAFE[8] = {0, 8, 13, 21, 26, 34, 39, 47};

// ---------- Settings (saved between launches) ----------
struct Settings {
    int turnSpeed = 1;          // 0 slow, 1 normal, 2 fast
    int diceSpeed = 1;          // 0 slow, 1 normal, 2 fast
    int openOnOne = 0;          // tokens leave the yard on 1 as well as 6
    int startOut = 0;           // each colour starts with one token on the board
    int captureBonus = 1;       // roll again after a capture
    int homeBonus = 0;          // roll again when a token reaches home
    int threeSixes = 1;         // third 6 in a row loses the turn
    int safeStars = 1;          // star squares protect tokens

    float turnScale() const { const float f[3] = {1.8f, 1.0f, 0.45f}; return f[turnSpeed]; }
    float diceFrame() const { const float f[3] = {0.12f, 0.06f, 0.025f}; return f[diceSpeed]; }
};

const char* SETTINGS_FILE = "settings.txt";

void saveSettings(const Settings& s) {
    std::string out = TextFormat("%d %d %d %d %d %d %d %d", s.turnSpeed, s.diceSpeed, s.openOnOne,
                                 s.startOut, s.captureBonus, s.homeBonus, s.threeSixes, s.safeStars);
    SaveFileText(SETTINGS_FILE, out.data());
}

Settings loadSettings() {
    Settings s;
    char* raw = LoadFileText(SETTINGS_FILE);    // null on first launch
    if (!raw) return s;
    int v[8];
    if (std::sscanf(raw, "%d %d %d %d %d %d %d %d", &v[0], &v[1], &v[2], &v[3],
                    &v[4], &v[5], &v[6], &v[7]) == 8) {
        int* fields[8] = {&s.turnSpeed, &s.diceSpeed, &s.openOnOne, &s.startOut,
                          &s.captureBonus, &s.homeBonus, &s.threeSixes, &s.safeStars};
        for (int i = 0; i < 8; ++i) *fields[i] = std::clamp(v[i], 0, i < 2 ? 2 : 1);
    }
    UnloadFileText(raw);
    return s;
}

// Start squares are always safe; star squares only when the rule is on
bool isSafeTile(int tile, bool stars) {
    if (tile % 13 == 0) return true;
    return stars && std::find(std::begin(SAFE), std::end(SAFE), tile) != std::end(SAFE);
}

float randf() { return GetRandomValue(0, 10000) / 10000.0f; }

// ---------- Sound (synthesised, no asset files) ----------
enum class Osc { Sine, Triangle, Saw };

struct Note { float freq, endFreq; Osc type; float dur, vol, delay; };

Sound makeSound(const std::vector<Note>& notes) {
    constexpr int RATE = 44100;
    float total = 0;
    for (const auto& n : notes) total = std::max(total, n.delay + n.dur + 0.02f);
    std::vector<float> buf(static_cast<size_t>(total * RATE), 0.0f);

    for (const auto& n : notes) {
        size_t start = static_cast<size_t>(n.delay * RATE);
        int len = static_cast<int>(n.dur * RATE);
        float phase = 0;
        for (int i = 0; i < len && start + i < buf.size(); ++i) {
            float t = static_cast<float>(i) / len;
            float f = n.freq * std::pow(n.endFreq / n.freq, t);
            phase = std::fmod(phase + f / RATE, 1.0f);
            float v = 0;
            switch (n.type) {
                case Osc::Sine:     v = std::sin(phase * 2 * PI); break;
                case Osc::Triangle: v = 4 * std::fabs(phase - 0.5f) - 1; break;
                case Osc::Saw:      v = 2 * phase - 1; break;
            }
            float attack = std::min(1.0f, i / (0.01f * RATE));
            float env = attack * std::pow(0.001f, t);
            buf[start + i] += v * env * n.vol * 3.0f;
        }
    }

    std::vector<short> pcm(buf.size());
    for (size_t i = 0; i < buf.size(); ++i)
        pcm[i] = static_cast<short>(std::clamp(buf[i], -1.0f, 1.0f) * 32767);

    Wave w{static_cast<unsigned int>(pcm.size()), RATE, 16, 1, pcm.data()};
    return LoadSoundFromWave(w);   // copies the data
}

struct Sfx {
    Sound tick{}, hop{}, capture{}, bonus{}, win{};
    bool on = true;

    void load() {
        tick    = makeSound({{660, 660, Osc::Triangle, 0.045f, 0.06f, 0}});
        hop     = makeSound({{430, 680, Osc::Sine, 0.08f, 0.075f, 0}});
        capture = makeSound({{210, 65, Osc::Saw, 0.22f, 0.11f, 0}});
        bonus   = makeSound({{620, 620, Osc::Triangle, 0.11f, 0.08f, 0},
                             {920, 920, Osc::Triangle, 0.16f, 0.08f, 0.08f}});
        win     = makeSound({{523, 523, Osc::Triangle, 0.25f, 0.09f, 0},
                             {659, 659, Osc::Triangle, 0.25f, 0.09f, 0.11f},
                             {784, 784, Osc::Triangle, 0.25f, 0.09f, 0.22f},
                             {1046, 1046, Osc::Triangle, 0.25f, 0.09f, 0.33f}});
    }
    void unload() {
        for (Sound* s : {&tick, &hop, &capture, &bonus, &win}) UnloadSound(*s);
    }
    void play(const Sound& s) const { if (on) PlaySound(s); }
};

// ---------- Game ----------
enum class Mode { Human, AI, None };
enum class Level { Easy, Normal, Hard };
enum class Phase { Roll, Rolling, Think, Pick, Moving, Over };

const char* levelName(Level l) {
    return l == Level::Easy ? "Easy" : l == Level::Normal ? "Normal" : "Hard";
}

struct Seat { Mode mode; Level level; };

const std::array<Seat, 4> DEFAULT_SEATS = {{
    {Mode::Human, Level::Normal}, {Mode::AI, Level::Hard},
    {Mode::AI, Level::Normal},    {Mode::Human, Level::Easy}
}};

class Game {
public:
    Sfx sfx;
    Settings prefs;     // what the settings screen edits (speeds apply at once)
    Settings rules;     // copy taken when a game starts, so rules never change mid-game
    std::array<Seat, 4> seats = DEFAULT_SEATS;
    std::array<std::array<int, 4>, 4> tokens{};   // -1 = yard, 0..50 = ring, 51..56 = home
    Phase phase = Phase::Roll;
    int turn = 0;
    int dice = 6;       // real result
    int face = 6;       // face currently shown
    float popTime = 0;
    std::string status;
    std::string aiLabel = "AI: Mixed";

    void reset() {
        rules = prefs;
        for (int c = 0; c < 4; ++c) {
            tokens[c].fill(-1);
            if (rules.startOut && seats[c].mode != Mode::None) tokens[c][0] = 0;
        }
        aiDelay = 0;
        turn = 0;
        while (seats[turn].mode == Mode::None) turn = (turn + 1) % 4;
        dice = face = 6; phase = Phase::Roll;
        sixStreak = 0; legal.clear(); timer = 0; popTime = 0;
        status = std::string(PLAYERS[turn].name) + "'s turn - tap center dice to roll.";
    }

    void cycleDifficulty() {
        level = (level + 1) % 3;
        Level next = static_cast<Level>(level);
        for (auto& s : seats)
            if (s.mode == Mode::AI) s.level = next;
        aiLabel = std::string("AI: ") + levelName(next);
    }

    // Human -> AI -> None -> Human. At least two colours always stay in the game.
    void cycleMode(int i) {
        Seat& seat = seats[i];
        if (seat.mode == Mode::Human) { seat.mode = Mode::AI; return; }
        if (seat.mode == Mode::None) {
            seat.mode = Mode::Human;
            if (rules.startOut) tokens[i][0] = 0;
            return;
        }

        int active = static_cast<int>(std::count_if(seats.begin(), seats.end(),
                         [](const Seat& s) { return s.mode != Mode::None; }));
        if (active <= 2) { seat.mode = Mode::Human; return; }

        seat.mode = Mode::None;
        tokens[i].fill(-1);
        if (i == turn && phase != Phase::Over) {
            nextTurn();
            legal.clear();
            status = std::string(PLAYERS[turn].name) + "'s turn - tap center dice.";
        }
    }

    bool humanCanRoll() const {
        return phase == Phase::Roll && seats[turn].mode == Mode::Human;
    }

    bool isPickable(int player, int idx) const {
        return phase == Phase::Pick && player == turn &&
               std::find(legal.begin(), legal.end(), idx) != legal.end();
    }

    void startRoll() {
        if (phase != Phase::Roll) return;
        phase = Phase::Rolling;
        rollFrames = 0;
        timer = 0;
        popTime = 0;
    }

    void pick(int idx) {
        if (isPickable(turn, idx)) startMove(idx);
    }

    Cell tokenCell(int c, int idx) const {
        int p = tokens[c][idx];
        if (p == -1) return YARD[c][idx];
        if (p <= 50) return RING[toRing(c, p)];
        if (p <= 56) return HOME[c][p - 51];
        return {7, 7};
    }

    float progressPct(int c) const {
        int sum = 0;
        for (int p : tokens[c]) sum += std::clamp(p, 0, 56);
        return sum * 100.0f / (4 * 56);
    }

    void update(float dt) {
        popTime = std::max(0.0f, popTime - dt);
        timer -= dt;

        switch (phase) {
        case Phase::Roll:
            // AI waits briefly before rolling
            if (seats[turn].mode == Mode::AI) {
                aiDelay += dt;
                if (aiDelay >= 0.36f * prefs.turnScale()) startRoll();
            } else {
                aiDelay = 0;
            }
            break;

        case Phase::Rolling:
            if (timer > 0) break;
            if (rollFrames < 8) {
                face = GetRandomValue(1, 6);
                sfx.play(sfx.tick);
                ++rollFrames;
                timer = prefs.diceFrame();
            } else {
                finishRoll();
            }
            break;

        case Phase::Think:
            if (timer <= 0) startMove(chooseAI());
            break;

        case Phase::Moving:
            if (timer > 0) break;
            if (stepsLeft > 0) {
                int& p = tokens[turn][moving];
                p = (p == -1) ? 0 : p + 1;
                --stepsLeft;
                sfx.play(sfx.hop);
                timer = 0.12f * prefs.turnScale();
            } else {
                finishMove();
            }
            break;

        case Phase::Pick:
        case Phase::Over:
            break;
        }
    }

private:
    std::vector<int> legal;
    int sixStreak = 0, moving = 0, stepsLeft = 0, rollFrames = 0, level = -1;
    float timer = 0, aiDelay = 0;

    static int toRing(int c, int prog) { return (PLAYERS[c].start + prog) % 52; }
    bool isSafe(int tile) const { return isSafeTile(tile, rules.safeStars); }

    void nextTurn() {
        do turn = (turn + 1) % 4;
        while (seats[turn].mode == Mode::None);
        sixStreak = 0;
        phase = Phase::Roll;
        aiDelay = 0;
    }

    // Pass the turn but keep the message on screen for a moment
    void skipTurn(const std::string& msg) {
        status = msg;
        nextTurn();
        aiDelay = -0.5f * prefs.turnScale();
    }

    void finishRoll() {
        dice = face = GetRandomValue(1, 6);
        popTime = 0.22f;
        sixStreak = dice == 6 ? sixStreak + 1 : 0;

        const std::string name = PLAYERS[turn].name;
        if (rules.threeSixes && sixStreak == 3) {
            skipTurn(name + " rolled three 6s - turn skipped.");
            return;
        }

        legal.clear();
        for (int i = 0; i < 4; ++i) {
            int p = tokens[turn][i];
            if (p == 56) continue;
            bool canOpen = dice == 6 || (rules.openOnOne && dice == 1);
            if (p == -1 ? canOpen : p + dice <= 56) legal.push_back(i);
        }
        if (legal.empty()) {
            skipTurn(name + " rolled " + std::to_string(dice) + " - no legal moves.");
            return;
        }

        if (seats[turn].mode == Mode::AI) {
            phase = Phase::Think;
            timer = 0.24f * prefs.turnScale();
        } else {
            phase = Phase::Pick;
            status = name + " rolled " + std::to_string(dice) + " - tap a highlighted token.";
        }
    }

    int countCaptures(int c, int tile) const {
        if (isSafe(tile)) return 0;
        int hits = 0;
        for (int oc = 0; oc < 4; ++oc) {
            if (oc == c) continue;
            for (int p : tokens[oc])
                if (p >= 0 && p <= 50 && toRing(oc, p) == tile) ++hits;
        }
        return hits;
    }

    int countThreats(int c, int tile) const {
        if (isSafe(tile)) return 0;
        int threats = 0;
        for (int oc = 0; oc < 4; ++oc) {
            if (oc == c) continue;
            for (int p : tokens[oc]) {
                if (p < 0 || p > 50) continue;
                int dist = (tile - toRing(oc, p) + 52) % 52;
                if (dist >= 1 && dist <= 6 && p + dist <= 50) ++threats;
            }
        }
        return threats;
    }

    int chooseAI() const {
        const Level ai = seats[turn].level;
        if (legal.size() == 1) return legal[0];
        if (ai == Level::Easy)
            return legal[GetRandomValue(0, static_cast<int>(legal.size()) - 1)];

        int best = legal[0];
        float bestScore = -1e9f;
        for (int idx : legal) {
            int p = tokens[turn][idx];
            int next = p == -1 ? 0 : p + dice;
            float score = static_cast<float>(next);
            if (p == -1) score += 70;
            if (next == 56) score += 150;
            else if (next > 50) score += 50;
            if (next <= 50) {
                int tile = toRing(turn, next);
                score += countCaptures(turn, tile) * 160;
                if (isSafe(tile)) score += 40;
                if (ai == Level::Hard) {
                    if (p >= 0 && p <= 50) score += countThreats(turn, toRing(turn, p)) * 65;
                    score -= countThreats(turn, tile) * 90;
                }
            }
            if (ai == Level::Normal) score += (randf() - 0.5f) * 24;
            if (score > bestScore) { bestScore = score; best = idx; }
        }
        return best;
    }

    void startMove(int idx) {
        moving = idx;
        stepsLeft = tokens[turn][idx] == -1 ? 1 : dice;
        phase = Phase::Moving;
        timer = 0;
    }

    void finishMove() {
        int captured = 0;
        int np = tokens[turn][moving];
        if (np >= 0 && np <= 50) {
            int tile = toRing(turn, np);
            if (!isSafe(tile)) {
                for (int oc = 0; oc < 4; ++oc) {
                    if (oc == turn) continue;
                    for (int& op : tokens[oc])
                        if (op >= 0 && op <= 50 && toRing(oc, op) == tile) {
                            op = -1;
                            ++captured;
                        }
                }
            }
        }
        if (captured > 0) sfx.play(sfx.capture);

        const auto& mine = tokens[turn];
        if (std::all_of(mine.begin(), mine.end(), [](int v) { return v == 56; })) {
            phase = Phase::Over;
            sfx.play(sfx.win);
            status = std::string(PLAYERS[turn].name) + " wins the game!";
            return;
        }

        bool bonus = dice == 6 || (rules.captureBonus && captured > 0) ||
                     (rules.homeBonus && np == 56);
        if (bonus) {
            phase = Phase::Roll;
            aiDelay = 0;
            sfx.play(sfx.bonus);
            status = std::string(PLAYERS[turn].name) + " bonus roll - tap center dice!";
        } else {
            nextTurn();
            status = std::string(PLAYERS[turn].name) + "'s turn - tap center dice.";
        }
    }
};

// ---------- Drawing helpers ----------
void roundRect(Rectangle r, float radius, Color fill, float line = 0, Color stroke = BLANK) {
    float roundness = std::min(1.0f, 2 * radius / std::min(r.width, r.height));
    DrawRectangleRounded(r, roundness, 8, fill);
    if (line > 0) DrawRectangleRoundedLinesEx(r, roundness, 8, line, stroke);
}

void disc(Vector2 c, float radius, Color fill, float line = 0, Color stroke = BLANK) {
    DrawCircleV(c, radius, fill);
    if (line > 0) DrawRing(c, radius - line / 2, radius + line / 2, 0, 360, 48, stroke);
}

// align: 0 = left, 0.5 = centre, 1 = right
void text(const std::string& s, float x, float y, int size, Color col, float align = 0.5f) {
    int w = MeasureText(s.c_str(), size);
    DrawText(s.c_str(), static_cast<int>(x - w * align), static_cast<int>(y - size / 2.0f), size, col);
}

Vector2 cellCentre(Cell cell) {
    return {BX + (cell.c + 0.5f) * S, BY + (cell.r + 0.5f) * S};
}

void drawStar(Vector2 c, float radius, Color col) {
    Vector2 pts[10];
    for (int i = 0; i < 10; ++i) {
        float a = -PI / 2 + i * PI / 5;
        float r = i % 2 ? radius * 0.45f : radius;
        pts[i] = {c.x + std::cos(a) * r, c.y + std::sin(a) * r};
    }
    for (int i = 0; i < 10; ++i) DrawLineEx(pts[i], pts[(i + 1) % 10], 2, col);
}

void drawBoard(const Game& g) {
    roundRect({BX - 6, BY - 6, BS + 12, BS + 12}, 8, {59, 29, 14, 255});
    DrawRectangleRec({BX, BY, BS, BS}, {226, 190, 143, 255});

    for (int i = 0; i <= 15; ++i) {
        DrawLineEx({BX + i * S, BY}, {BX + i * S, BY + BS}, 1.2f, {72, 42, 18, 115});
        DrawLineEx({BX, BY + i * S}, {BX + BS, BY + i * S}, 1.2f, {72, 42, 18, 115});
    }

    for (int c = 0; c < 4; ++c) {
        Cell s = RING[PLAYERS[c].start];
        DrawRectangleRec({BX + s.c * S, BY + s.r * S, S, S}, PLAYERS[c].color);
        for (int i = 0; i < 5; ++i) {
            Cell h = HOME[c][i];
            DrawRectangleRec({BX + h.c * S + 1, BY + h.r * S + 1, S - 2, S - 2}, PLAYERS[c].color);
        }
    }

    const Vector2 mid = {BX + 7.5f * S, BY + 7.5f * S};
    const float angles[4] = {135, 225, 315, 45};
    for (int i = 0; i < 4; ++i) {
        DrawCircleSector(mid, 2.35f * S, angles[i] - 45, angles[i] + 45, 24, PLAYERS[i].color);
        DrawCircleSectorLines(mid, 2.35f * S, angles[i] - 45, angles[i] + 45, 24, INK);
    }

    for (int t : SAFE) {
        if (!isSafeTile(t, g.rules.safeStars)) continue;
        Vector2 p = cellCentre(RING[t]);
        disc(p, S * 0.36f, {255, 255, 255, 165});
        drawStar(p, S * 0.28f, INK);
    }

    for (int c = 0; c < 4; ++c) {
        const Player& p = PLAYERS[c];
        Rectangle r = {BX + p.yard.c * S + 8 * K, BY + p.yard.r * S + 8 * K,
                       6 * S - 16 * K, 6 * S - 16 * K};
        bool isTurn = c == g.turn && g.phase != Phase::Over;

        if (isTurn)
            roundRect({r.x - 6 * K, r.y - 6 * K, r.width + 12 * K, r.height + 12 * K},
                      52 * K, {255, 250, 210, 235}, 3, WHITE);
        roundRect(r, 46 * K, p.color, isTurn ? 4.0f : 3.0f,
                  isTurn ? Color{254, 240, 138, 255} : INK);

        const Seat& seat = g.seats[c];
        std::string tag = seat.mode == Mode::None ? "None"
                          : seat.mode == Mode::Human
                              ? "Human"
                              : std::string("AI:") + levelName(seat.level)[0];
        if (isTurn) tag = "> " + tag;
        text(tag, r.x + 14, r.y + 20, 20, WHITE, 0);
        text(TextFormat("%.1f%%", g.progressPct(c)), r.x + r.width - 14, r.y + 20, 20, WHITE, 1);

        for (const Cell& y : YARD[c]) {
            Vector2 pos = cellCentre(y);
            disc(pos, S * 0.44f, {0, 0, 0, 56});
            disc(pos, S * 0.36f, {231, 207, 169, 255}, 2.4f, INK);
        }
    }
}

void drawTokens(const Game& g) {
    struct Item { int c, i; Cell cell; };
    std::vector<std::vector<Item>> groups;

    for (int c = 0; c < 4; ++c) {
        if (g.seats[c].mode == Mode::None) continue;
        for (int i = 0; i < 4; ++i) {
            int prog = g.tokens[c][i];
            if (prog == 56) continue;
            Item item{c, i, g.tokenCell(c, i)};
            auto it = std::find_if(groups.begin(), groups.end(), [&](const std::vector<Item>& grp) {
                return grp[0].cell.r == item.cell.r && grp[0].cell.c == item.cell.c;
            });
            if (it == groups.end()) groups.push_back({item});
            else it->push_back(item);
        }
    }

    for (const auto& grp : groups) {
        int n = static_cast<int>(grp.size());
        for (int k = 0; k < n; ++k) {
            const Item& item = grp[k];
            float angle = 2 * PI * k / n;
            float spread = n > 1 ? S * 0.16f : 0;
            Vector2 p = cellCentre(item.cell);
            p.x += std::cos(angle) * spread;
            p.y += std::sin(angle) * spread;
            bool pickable = g.isPickable(item.c, item.i);

            if (pickable) disc(p, S * 0.46f, {255, 255, 255, 200});
            disc(p, S * (n > 1 ? 0.27f : 0.33f), PLAYERS[item.c].color,
                 pickable ? 3.0f : 2.0f, pickable ? Color{17, 24, 39, 255} : WHITE);
            disc(p, S * (n > 1 ? 0.11f : 0.14f), {255, 255, 255, 165});
        }
    }
}

Rectangle diceRect() {
    constexpr float size = 58;
    return {BX + BS / 2 - size / 2, BY + BS / 2 - size / 2, size, size};
}

void drawDice(const Game& g) {
    Rectangle r = diceRect();
    float t = static_cast<float>(GetTime());
    float scale = 1, angle = 0, lift = 0;

    if (g.phase == Phase::Rolling) {
        angle = std::sin(t * 2 * PI / 0.45f) * 22;
        lift = std::sin(t * 4 * PI / 0.45f) * 2.5f;
        scale = 1.1f;
    } else if (g.popTime > 0) {
        scale = 1 + 0.16f * std::sin((g.popTime / 0.22f) * PI);
    } else if (g.humanCanRoll()) {
        scale = 1 + 0.04f * (1 - std::cos(t * 2 * PI / 1.3f));
    }

    rlPushMatrix();
    rlTranslatef(r.x + r.width / 2, r.y + r.height / 2 + lift, 0);
    rlRotatef(angle, 0, 0, 1);
    rlScalef(scale, scale, 1);

    const float w = r.width, h = w / 2;
    if (g.humanCanRoll()) {
        Color glow = PLAYERS[g.turn].color;
        roundRect({-h - 8, -h - 8, w + 16, w + 16}, 18, Fade(glow, 0.5f));
        roundRect({-h - 4, -h - 4, w + 8, w + 8}, 15, WHITE);
    }
    roundRect({-h, -h + 4, w, w}, 12, {0, 0, 0, 90});
    roundRect({-h, -h, w, w}, 12, {241, 245, 249, 255}, 2.5f,
              g.humanCanRoll() ? PLAYERS[g.turn].color : INK);

    static const std::vector<Vector2> PIPS[6] = {
        {{.50f,.50f}},
        {{.73f,.27f},{.27f,.73f}},
        {{.73f,.27f},{.50f,.50f},{.27f,.73f}},
        {{.27f,.27f},{.73f,.27f},{.27f,.73f},{.73f,.73f}},
        {{.27f,.27f},{.73f,.27f},{.50f,.50f},{.27f,.73f},{.73f,.73f}},
        {{.27f,.27f},{.73f,.27f},{.27f,.50f},{.73f,.50f},{.27f,.73f},{.73f,.73f}},
    };
    for (const Vector2& p : PIPS[g.face - 1]) {
        bool ace = g.face == 1;
        Color col = ace ? Color{220, 38, 38, 255}
                  : g.face == 6 ? PLAYERS[g.turn].color : Color{20, 25, 35, 255};
        disc({-h + p.x * w, -h + p.y * w}, w * (ace ? 0.145f : 0.095f), col);
    }
    rlPopMatrix();
}

// ---------- UI ----------
struct Input { Vector2 pos; bool pressed; };

bool hit(const Input& in, Rectangle r) {
    return in.pressed && CheckCollisionPointRec(in.pos, r);
}

bool button(const Input& in, Rectangle r, const std::string& label, int size,
            float radius, Color fill, Color border) {
    roundRect({r.x, r.y + 3, r.width, r.height}, radius, {25, 12, 4, 170});
    roundRect(r, radius, fill, 2, border);
    text(label, r.x + r.width / 2, r.y + r.height / 2, size, CREAM);
    return hit(in, r);
}

void drawBackground() {
    const Color wood[4] = {{200,157,108,255}, {215,176,130,255}, {190,143,92,255}, {207,164,116,255}};
    for (int i = 0; i * 18 < VW; ++i)
        DrawRectangle(i * 18, 0, 18, static_cast<int>(VH), wood[i % 4]);
}

enum class Screen { Menu, Settings, Game };

struct App {
    Game game;
    Screen screen = Screen::Menu;
    bool started = false;       // a game exists that can be resumed
};

const Color ACCENT = {245, 158, 11, 255};

void menuScreen(App& app, const Input& in) {
    text("LUDO WOOD", VW / 2 + 3, 143, 60, INK);
    text("LUDO WOOD", VW / 2, 140, 60, CREAM);

    for (int i = 0; i < 4; ++i) {
        Vector2 p = {150.0f + i * 80, 260};
        disc(p, 30, PLAYERS[i].color, 4, WHITE);
        disc(p, 12, {255, 255, 255, 165});
    }

    float y = 360;
    bool canResume = app.started && app.game.phase != Phase::Over;
    if (canResume) {
        if (button(in, {120, y, 300, 66}, "RESUME", 30, 24, {22, 163, 29, 255}, CREAM))
            app.screen = Screen::Game;
        y += 90;
    }
    if (button(in, {120, y, 300, 66}, canResume ? "NEW GAME" : "START", 30, 24, ACCENT, CREAM)) {
        app.game.reset();
        app.started = true;
        app.screen = Screen::Game;
    }
    if (button(in, {120, y + 90, 300, 66}, "SETTINGS", 30, 24, DARK, CREAM))
        app.screen = Screen::Settings;
}

void settingsScreen(App& app, const Input& in) {
    Settings& s = app.game.prefs;
    const char* speeds[3] = {"Slow", "Normal", "Fast"};
    const char* onOff[2] = {"Off", "On"};

    text("SETTINGS", VW / 2, 45, 36, INK);
    bool changed = false;

    auto row = [&](float y, const char* label, int& value, int count, const char* shown) {
        roundRect({30, y, 480, 52}, 12, DARK);
        text(label, 46, y + 26, 18, CREAM, 0);
        if (button(in, {368, y + 9, 128, 34}, shown, 17, 12, ACCENT, CREAM)) {
            value = (value + 1) % count;
            changed = true;
        }
    };

    text("SPEED", 36, 92, 18, INK, 0);
    row(108, "Turn speed", s.turnSpeed, 3, speeds[s.turnSpeed]);
    row(168, "Dice rolling speed", s.diceSpeed, 3, speeds[s.diceSpeed]);

    text("RULES", 36, 250, 18, INK, 0);
    row(266, "Open a token on", s.openOnOne, 2, s.openOnOne ? "1 or 6" : "6 only");
    row(326, "Start with one token out", s.startOut, 2, onOff[s.startOut]);
    row(386, "Extra roll after capture", s.captureBonus, 2, onOff[s.captureBonus]);
    row(446, "Extra roll on reaching home", s.homeBonus, 2, onOff[s.homeBonus]);
    row(506, "Three 6s lose the turn", s.threeSixes, 2, onOff[s.threeSixes]);
    row(566, "Safe star squares", s.safeStars, 2, onOff[s.safeStars]);

    text("Rule changes apply when you start a new game.", VW / 2, 642, 15, INK);

    if (changed) saveSettings(s);
    if (button(in, {120, 680, 300, 60}, "BACK", 26, 22, DARK, CREAM)) app.screen = Screen::Menu;
}

void gameScreen(App& app, const Input& in) {
    Game& g = app.game;

    // Top bar
    const Color gold = {245, 158, 11, 255};
    if (button(in, {12, 10, 48, 48}, "<", 24, 24, gold, CREAM)) app.screen = Screen::Menu;
    if (button(in, {480, 10, 48, 48}, g.sfx.on ? "ON" : "OFF", 16, 24, gold, CREAM))
        g.sfx.on = !g.sfx.on;
    if (button(in, {160, 20, 105, 28}, "2H + 2AI", 14, 14, DARK, CREAM)) {
        for (int i = 0; i < 4; ++i)     // colours coming back from None
            if (g.seats[i].mode == Mode::None && g.rules.startOut) g.tokens[i][0] = 0;
        g.seats = DEFAULT_SEATS;
    }
    if (button(in, {275, 20, 105, 28}, g.aiLabel, 14, 14, DARK, CREAM)) g.cycleDifficulty();

    // Board
    drawBoard(g);
    drawTokens(g);
    drawDice(g);

    // Board input
    if (in.pressed) {
        if (g.humanCanRoll() && CheckCollisionPointRec(in.pos, diceRect())) {
            g.startRoll();
        } else if (g.phase == Phase::Pick) {
            for (int i = 0; i < 4; ++i) {
                if (!g.isPickable(g.turn, i)) continue;
                if (CheckCollisionPointCircle(in.pos, cellCentre(g.tokenCell(g.turn, i)), S * 0.65f)) {
                    g.pick(i);
                    break;
                }
            }
        }
    }
    if (IsKeyPressed(KEY_SPACE) || IsKeyPressed(KEY_ENTER)) {
        if (g.humanCanRoll()) g.startRoll();
    }

    // Status line
    roundRect({6, 610, 528, 30}, 10, DARK);
    DrawRectangle(10, 612, 5, 26, PLAYERS[g.turn].color);
    text(g.status, VW / 2, 625, 14, CREAM);

    // Seat pickers (tap to cycle)
    for (int i = 0; i < 4; ++i) {
        float x = 6 + i * 133.0f;
        bool active = i == g.turn && g.phase != Phase::Over;
        float y = active ? 649.0f : 652.0f;
        Seat& seat = g.seats[i];

        roundRect({x, y, 129, 88}, 10, DARK, active ? 3.0f : 2.0f,
                  active ? WHITE : PLAYERS[i].color);
        text(PLAYERS[i].name, x + 8, y + 14, 15, PLAYERS[i].color, 0);
        if (active) text("TURN", x + 121, y + 14, 10, {254, 240, 138, 255}, 1);

        const Color field = {31, 18, 9, 255}, edge = {255, 255, 255, 60};
        if (button(in, {x + 6, y + 27, 117, 25}, seat.mode == Mode::Human ? "Human" : seat.mode == Mode::AI ? "AI" : "None",
                   14, 6, field, edge))
            g.cycleMode(i);
        if (button(in, {x + 6, y + 57, 117, 25}, levelName(seat.level), 14, 6, field, edge))
            seat.level = static_cast<Level>((static_cast<int>(seat.level) + 1) % 3);
    }

    // Placeholder ad banner
    DrawRectangle(0, 750, 540, 50, {63, 83, 100, 255});
    DrawRectangle(0, 750, 540, 2, {30, 41, 59, 255});
    text("Test Banner Slot (Offline Placeholder)", 10, 765, 14, WHITE, 0);
    text("Switch any seat between Human & AI (Easy / Normal / Hard).", 10, 785, 10, WHITE, 0);
    DrawRectangle(465, 752, 75, 48, {225, 29, 43, 255});
    text("TEST AD", 502, 776, 12, WHITE);
}

} // namespace

int main() {
#ifdef __ANDROID__
    SetConfigFlags(FLAG_MSAA_4X_HINT | FLAG_VSYNC_HINT);
    InitWindow(0, 0, "Ludo Wood Edition");           // use the full phone screen
#else
    SetConfigFlags(FLAG_WINDOW_RESIZABLE | FLAG_MSAA_4X_HINT | FLAG_VSYNC_HINT);
    InitWindow(static_cast<int>(VW), static_cast<int>(VH), "Ludo Wood Edition");
#endif
    InitAudioDevice();
    SetTargetFPS(60);
    SetExitKey(KEY_NULL);                            // Esc / Android back go to the menu

    App app;
    Game& game = app.game;
    game.prefs = loadSettings();
    game.sfx.load();
    game.reset();

    while (!WindowShouldClose()) {
        // Scale the 540x800 layout to fit the window
        float zoom = std::min(GetScreenWidth() / VW, GetScreenHeight() / VH);
        Camera2D cam{};
        cam.zoom = zoom;
        cam.offset = {(GetScreenWidth() - VW * zoom) / 2, (GetScreenHeight() - VH * zoom) / 2};

#ifdef __ANDROID__
        Vector2 pointer = GetTouchPosition(0);
#else
        Vector2 pointer = GetMousePosition();
#endif
        Input in{GetScreenToWorld2D(pointer, cam), IsMouseButtonPressed(MOUSE_BUTTON_LEFT)};

        if (IsKeyPressed(KEY_BACK) || IsKeyPressed(KEY_ESCAPE)) app.screen = Screen::Menu;
        if (app.screen == Screen::Game) game.update(GetFrameTime());

        BeginDrawing();
        ClearBackground({59, 29, 14, 255});
        BeginMode2D(cam);
        drawBackground();
        if (app.screen == Screen::Menu) menuScreen(app, in);
        else if (app.screen == Screen::Settings) settingsScreen(app, in);
        else gameScreen(app, in);
        EndMode2D();
        EndDrawing();
    }

    game.sfx.unload();
    CloseAudioDevice();
    CloseWindow();
    return 0;
}
