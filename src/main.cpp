// Bad Time Simulator: Wii U Edition - camada de tela, som e controles (SDL2).
// Versão de teste: escolhe um ataque do jogo original e roda a luta.
// Toda a lógica da luta fica em src/core (sem dependência de plataforma).
#include <SDL2/SDL.h>
#include <SDL2/SDL_image.h>
#include <SDL2/SDL_mixer.h>

#include <dirent.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

#include "battle.hpp"
#include "game.hpp"

using namespace bts;


#ifdef HAVE_ROMFS
#include <romfs-wiiu.h>
#endif

static std::string gRoot = "romfs/";
static std::string gRootInfo;   // mostrado no menu para diagnóstico
static int gTexOk = 0, gTexFail = 0;

static SDL_Renderer* gR = nullptr;

static std::string path(const std::string& rel) { return gRoot + rel; }

static bool fileExists(const std::string& p) {
    std::ifstream f(p, std::ios::binary);
    return f.good();
}

// O Wii U monta o conteúdo do .wuhb em lugares diferentes conforme o carregador; testamos os mais comuns.
static void findRoot() {
    const char* cands[] = {"romfs:/", "/vol/content/", "fs:/vol/content/", "content:/", "romfs/", "./romfs/", "wiiu/apps/bts/romfs/"};
    gRootInfo = "NENHUM CAMINHO FUNCIONOU";
    for (const char* c : cands) {
        if (fileExists(std::string(c) + "attacks/sans_spare.csv")) {
            gRoot = c;
            gRootInfo = std::string("ARQUIVOS: ") + c;
            return;
        }
    }
}

static std::string readFile(const std::string& p) {
    std::ifstream f(p, std::ios::binary);
    std::stringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

static SDL_Texture* loadTex(const std::string& rel) {
    SDL_Texture* t = IMG_LoadTexture(gR, path(rel).c_str());
    if (!t) { ++gTexFail; std::fprintf(stderr, "textura nao carregou: %s (%s)\n", rel.c_str(), IMG_GetError()); }
    else ++gTexOk;
    return t;
}

// ---------------------------------------------------------------- fontes (sprite fonts do jogo original)
struct SpriteFont {
    SDL_Texture* tex = nullptr;
    int cw = 0, ch = 0;
    int widths[256];
    int scale = 1;
    void init(int cellW, int cellH, int sc) {
        cw = cellW; ch = cellH; scale = sc;
        for (int& w : widths) w = cellW;
    }
    void set(const char* chars, int w) {
        for (const char* p = chars; *p; ++p) widths[(unsigned char)*p] = w;
    }
};
static SpriteFont gBattleFont, gDefaultFont, gSansFont, gDamageFont;

static void setupFonts() {
    gBattleFont.init(6, 6, 3);
    gBattleFont.set("!\"#%-/0123456789<=>?ABCDEFGHIJKLNOPQRSTUVXYZ[\\]_", 5);
    gBattleFont.set("\"()<>[]", 4);
    gBattleFont.set(" -", 3);
    gBattleFont.set("',.:;", 2);
    gDamageFont.init(33, 32, 1);
    gDamageFont.set("~", 29);
    gDamageFont.set("\"/<>I^j{}", 25);
    gDamageFont.set("(),1[]`", 21);
    gDamageFont.set("!'.:;il|", 17);
    gDefaultFont.init(10, 16, 2);
    gDefaultFont.set("#%&MWmw~", 9);
    gDefaultFont.set(" $*+-./0123456789=?@ABCDEFGHIJKLNOPQRSTUVXYZ\\^abcdefghijklnopqrstuvxyz", 8);
    gDefaultFont.set("\"<>{}", 7);
    gDefaultFont.set("!()[]_", 6);
    gDefaultFont.set("`", 5);
    gDefaultFont.set("',:;|", 4);
    gSansFont.init(16, 16, 1);
    gSansFont.set("W", 15);
    gSansFont.set("@", 14);
    gSansFont.set("%Q", 13);
    gSansFont.set("MO", 12);
    gSansFont.set("#&GNVX_", 11);
    gSansFont.set(" $ACHJSTUYZmw", 10);
    gSansFont.set("247?BDEKdxy~", 9);
    gSansFont.set("*+/0135689FILR\\^abcefghknopqrtuvz", 8);
    gSansFont.set("-=Pjs{}", 7);
    gSansFont.set("()<>[]", 6);
    gSansFont.set(";`", 5);
    gSansFont.set("!',.:il|", 4);
}

// Desenha texto com a fonte; limit = quantas letras mostrar (-1 = todas).
static void drawFont(const SpriteFont& f, const std::string& s, double x, double y, int scale = 0, Uint8 r = 255,
                     Uint8 g = 255, Uint8 b = 255, int limit = -1) {
    if (!f.tex) return;
    if (scale <= 0) scale = f.scale;
    SDL_SetTextureColorMod(f.tex, r, g, b);
    double px = x, py = y;
    int n = 0;
    for (unsigned char c : s) {
        if (limit >= 0 && n >= limit) break;
        ++n;
        if (c == '\n') { px = x; py += f.ch * scale; continue; }
        int i = (c >= 32 && c < 128) ? c - 32 : 0;
        SDL_Rect src{(i % 16) * f.cw, (i / 16) * f.ch, f.cw, f.ch};
        SDL_Rect dst{(int)std::lround(px), (int)std::lround(py), f.cw * scale, f.ch * scale};
        SDL_RenderCopy(gR, f.tex, &src, &dst);
        px += f.widths[c] * scale;
    }
}

// texto simples (diagnóstico, FPS): usa a fonte de batalha
static void drawText(const std::string& s, int x, int y, int scale = 2, Uint8 r = 255, Uint8 g = 255, Uint8 b = 255) {
    drawFont(gBattleFont, s, x, y, scale, r, g, b);
}

// ---------------------------------------------------------------- som
static std::map<std::string, Mix_Chunk*> gSounds;

static void loadSounds() {
    const char* names[] = {"BattleText", "BoneStab", "Ding", "Flash", "GasterBlast", "GasterBlast2", "GasterBlaster",
                           "HeartShatter", "HeartSplit", "MenuCursor", "MenuSelect", "PlayerDamaged",
                           "PlayerFight", "PlayerHeal", "SansSpeak", "Slam", "Warning"};
    for (const char* n : names) {
        Mix_Chunk* c = Mix_LoadWAV(path(std::string("sounds/") + n + ".ogg").c_str());
        if (c) gSounds[n] = c;
        else std::fprintf(stderr, "som nao carregou: %s\n", n);
    }
}

static void playSound(const std::string& n) {
    auto it = gSounds.find(n);
    if (it != gSounds.end()) Mix_PlayChannel(-1, it->second, 0);
}

// ---------------------------------------------------------------- controles
static std::vector<SDL_GameController*> gPads;

static void openPads() {
    for (int i = 0; i < SDL_NumJoysticks(); ++i) {
        if (!SDL_IsGameController(i)) continue;
        bool dup = false;
        for (auto* p : gPads)
            if (SDL_GameControllerFromInstanceID(SDL_JoystickGetDeviceInstanceID(i)) == p) dup = true;
        if (dup) continue;
        if (SDL_GameController* c = SDL_GameControllerOpen(i)) gPads.push_back(c);
    }
}

static bool anyButton(SDL_GameControllerButton b) {
    for (auto* p : gPads)
        if (SDL_GameControllerGetButton(p, b)) return true;
    return false;
}

static double axis(SDL_GameControllerAxis a) {
    double best = 0;
    for (auto* p : gPads) {
        double v = SDL_GameControllerGetAxis(p, a) / 32767.0;
        if (std::fabs(v) > std::fabs(best)) best = v;
    }
    return best;
}

static Input readInput() {
    Input in;
    const double dead = 0.5;
    in.up = anyButton(SDL_CONTROLLER_BUTTON_DPAD_UP) || axis(SDL_CONTROLLER_AXIS_LEFTY) < -dead;
    in.down = anyButton(SDL_CONTROLLER_BUTTON_DPAD_DOWN) || axis(SDL_CONTROLLER_AXIS_LEFTY) > dead;
    in.left = anyButton(SDL_CONTROLLER_BUTTON_DPAD_LEFT) || axis(SDL_CONTROLLER_AXIS_LEFTX) < -dead;
    in.right = anyButton(SDL_CONTROLLER_BUTTON_DPAD_RIGHT) || axis(SDL_CONTROLLER_AXIS_LEFTX) > dead;
    in.confirm = anyButton(SDL_CONTROLLER_BUTTON_A);
    in.cancel = anyButton(SDL_CONTROLLER_BUTTON_B);
    return in;
}

// ---------------------------------------------------------------- desenho
struct Tex {
    SDL_Texture *heart = nullptr, *boneH = nullptr, *boneV = nullptr, *platform = nullptr,
                *blaster = nullptr, *white = nullptr, *target = nullptr, *hpLabel = nullptr, *krLabel = nullptr,
                *hpBg = nullptr, *hpBar = nullptr, *krBar = nullptr;
    SDL_Texture *heartSplit = nullptr, *stabH = nullptr, *stabV = nullptr, *stabWarn = nullptr;
    SDL_Texture *btn[4] = {nullptr, nullptr, nullptr, nullptr}, *btnHi[4] = {nullptr, nullptr, nullptr, nullptr};
    SDL_Texture *targetChoice[2] = {nullptr, nullptr}, *strike[6] = {nullptr, nullptr, nullptr, nullptr, nullptr, nullptr};
    SDL_Texture* shard[4] = {nullptr, nullptr, nullptr, nullptr};
    SDL_Texture* blasterFire[5] = {nullptr, nullptr, nullptr, nullptr, nullptr};
} T;

static void fillRect(double l, double t, double w, double h, Uint8 r, Uint8 g, Uint8 b, Uint8 a = 255) {
    SDL_SetRenderDrawBlendMode(gR, a == 255 ? SDL_BLENDMODE_NONE : SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(gR, r, g, b, a);
    SDL_Rect rc{static_cast<int>(std::lround(l)), static_cast<int>(std::lround(t)),
                static_cast<int>(std::lround(w)), static_cast<int>(std::lround(h))};
    SDL_RenderFillRect(gR, &rc);
}

static void colorFor(int c, Uint8& r, Uint8& g, Uint8& b) {
    r = g = b = 255;
    if (c == 1) { r = 0; g = 162; b = 232; }   // azul
    if (c == 2) { r = 252; g = 166; b = 0; }   // laranja
}

// Textura em 3 partes (tampa, meio esticado, tampa) na horizontal ou vertical.
static void drawThree(SDL_Texture* t, int tw, int th, bool vertical, int cap, double x, double y, double w, double h,
                      Uint8 r, Uint8 g, Uint8 b) {
    if (!t) return;
    SDL_SetTextureColorMod(t, r, g, b);
    if (!vertical) {
        int c = static_cast<int>(std::min<double>(cap, w / 2));
        SDL_Rect s1{0, 0, cap, th}, d1{static_cast<int>(x), static_cast<int>(y), c, static_cast<int>(h)};
        SDL_Rect s2{cap, 0, tw - 2 * cap, th}, d2{static_cast<int>(x) + c, static_cast<int>(y), static_cast<int>(w) - 2 * c, static_cast<int>(h)};
        SDL_Rect s3{tw - cap, 0, cap, th}, d3{static_cast<int>(x + w) - c, static_cast<int>(y), c, static_cast<int>(h)};
        SDL_RenderCopy(gR, t, &s1, &d1);
        SDL_RenderCopy(gR, t, &s2, &d2);
        SDL_RenderCopy(gR, t, &s3, &d3);
    } else {
        int c = static_cast<int>(std::min<double>(cap, h / 2));
        SDL_Rect s1{0, 0, tw, cap}, d1{static_cast<int>(x), static_cast<int>(y), static_cast<int>(w), c};
        SDL_Rect s2{0, cap, tw, th - 2 * cap}, d2{static_cast<int>(x), static_cast<int>(y) + c, static_cast<int>(w), static_cast<int>(h) - 2 * c};
        SDL_Rect s3{0, th - cap, tw, cap}, d3{static_cast<int>(x), static_cast<int>(y + h) - c, static_cast<int>(w), c};
        SDL_RenderCopy(gR, t, &s1, &d1);
        SDL_RenderCopy(gR, t, &s2, &d2);
        SDL_RenderCopy(gR, t, &s3, &d3);
    }
}

static void drawTex(SDL_Texture* t, double x, double y, double w, double h, double angle = 0) {
    if (!t) return;
    SDL_Rect dst{(int)std::lround(x), (int)std::lround(y), (int)std::lround(w), (int)std::lround(h)};
    SDL_RenderCopyEx(gR, t, nullptr, &dst, angle, nullptr, SDL_FLIP_NONE);
}

static void texSize(SDL_Texture* t, int& w, int& h) {
    w = h = 0;
    if (t) SDL_QueryTexture(t, nullptr, nullptr, &w, &h);
}

// Inimigo: figura genérica (retângulos) na posição e com o movimento de espera do inimigo original.
static void drawEnemyBuiltin(const Game& g, int sx, int sy) {
    const Battle& b = g.battle;
    const double t = std::fmod(g.sansT, 1.2);
    double bodyDx = 0, bodyDy = 0, headDy = 0;
    if (b.sans.animation == "Idle" || b.sans.animation.empty()) {
        bodyDx = std::sin(2 * 3.14159265 * t / 1.2);
        bodyDy = std::sin(4 * 3.14159265 * t / 1.2);
        headDy = -std::sin(4 * 3.14159265 * t / 1.2) * 0.4;
    }
    const double cx = b.sans.x + sx;
    const double feet = g.sansLegsY + sy;
    const double bx = cx + bodyDx, by = feet + bodyDy;
    auto R = [&](double x, double y, double w, double h, Uint8 r, Uint8 gg, Uint8 bb) { fillRect(x, y, w, h, r, gg, bb); };
    const Uint8 bone = 235;
    // pernas e pés (ossos finos com botas escuras)
    R(cx - 26, feet - 40, 10, 30, bone, bone, bone);
    R(cx + 16, feet - 40, 10, 30, bone, bone, bone);
    R(cx - 34, feet - 12, 26, 12, 40, 40, 60);
    R(cx + 8, feet - 12, 26, 12, 40, 40, 60);
    // pelve
    R(cx - 22, feet - 52, 44, 14, bone, bone, bone);
    // caixa torácica com costelas
    R(bx - 30, by - 100, 60, 46, 25, 25, 40);
    for (int i = 0; i < 4; ++i) R(bx - 26, by - 94 + i * 10, 52, 4, bone, bone, bone);
    R(bx - 3, by - 100, 6, 46, bone, bone, bone);
    // ombros e braços de osso
    R(bx - 50, by - 98, 20, 8, bone, bone, bone);
    R(bx + 30, by - 98, 20, 8, bone, bone, bone);
    R(bx - 50, by - 98, 8, 40, bone, bone, bone);
    R(bx + 42, by - 98, 8, 40, bone, bone, bone);
    R(bx - 54, by - 62, 16, 10, bone, bone, bone);
    R(bx + 38, by - 62, 16, 10, bone, bone, bone);
    // crânio redondo com órbitas e mandíbula
    const double hx = bx, hy = by - 160 + headDy;
    R(hx - 28, hy + 6, 56, 44, bone, bone, bone);
    R(hx - 20, hy, 40, 8, bone, bone, bone);
    R(hx - 22, hy + 44, 44, 14, bone, bone, bone);
    const bool tired = b.sans.head == "Tired2";
    R(hx - 20, hy + 18, 14, tired ? 6 : 14, 0, 0, 0);
    R(hx + 6, hy + 18, 14, tired ? 6 : 14, 0, 0, 0);
    R(hx - 3, hy + 36, 6, 6, 0, 0, 0);
    for (int i = -2; i <= 2; ++i) R(hx + i * 8 - 1, hy + 48, 2, 10, 0, 0, 0);
    if (b.sans.sweat > 0) R(hx + 24, hy + 8, 6, 12, 120, 200, 255);
}

// Sprites do inimigo fornecidos por você: pasta "enemy sprites" com head.png, torso.png, legs.png
// (e, se quiser, head_tired.png e layout.txt com scale=2, torso_dy=0, head_dy=0).
static std::string findAppSubdir(const std::string& sub);

struct EnemyArt {
    SDL_Texture *head = nullptr, *torso = nullptr, *legs = nullptr, *headTired = nullptr, *bubble = nullptr;
    double scale = 2, torsoDy = 0, headDy = 0;
    double bubbleScale = 1, bubbleDx = 0, bubbleDy = 0, textDx = 0, textDy = 0;
    bool any() const { return head || torso || legs; }
};
static EnemyArt gEnemyArt;

static SDL_Texture* loadTexAbs(const std::string& p) {
    SDL_Surface* sf = IMG_Load(p.c_str());
    if (!sf) return nullptr;
    SDL_Texture* t = SDL_CreateTextureFromSurface(gR, sf);
    SDL_FreeSurface(sf);
    return t;
}

static void loadEnemyArt() {
    gEnemyArt = EnemyArt();
    std::string dir = findAppSubdir("enemy sprites");
    if (dir.empty()) return;
    gEnemyArt.head = loadTexAbs(dir + "/head.png");
    gEnemyArt.torso = loadTexAbs(dir + "/torso.png");
    gEnemyArt.legs = loadTexAbs(dir + "/legs.png");
    gEnemyArt.headTired = loadTexAbs(dir + "/head_tired.png");
    gEnemyArt.bubble = loadTexAbs(dir + "/bubble.png");
    std::string cfg = readFile(dir + "/layout.txt");
    size_t pos = 0;
    while (pos < cfg.size()) {
        size_t nl = cfg.find('\n', pos);
        std::string line = cfg.substr(pos, nl == std::string::npos ? std::string::npos : nl - pos);
        pos = nl == std::string::npos ? cfg.size() : nl + 1;
        size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        std::string k = line.substr(0, eq);
        double v = std::atof(line.c_str() + eq + 1);
        if (k == "scale" && v > 0) gEnemyArt.scale = v;
        else if (k == "torso_dy") gEnemyArt.torsoDy = v;
        else if (k == "head_dy") gEnemyArt.headDy = v;
        else if (k == "bubble_scale" && v > 0) gEnemyArt.bubbleScale = v;
        else if (k == "bubble_dx") gEnemyArt.bubbleDx = v;
        else if (k == "bubble_dy") gEnemyArt.bubbleDy = v;
        else if (k == "text_dx") gEnemyArt.textDx = v;
        else if (k == "text_dy") gEnemyArt.textDy = v;
    }
}

static void drawEnemy(const Game& g, int sx, int sy) {
    if (!gEnemyArt.any()) { drawEnemyBuiltin(g, sx, sy); return; }
    const Battle& b = g.battle;
    const double t = std::fmod(g.sansT, 1.2);
    double bodyDx = 0, bodyDy = 0, headDy = 0;
    if (b.sans.animation == "Idle" || b.sans.animation.empty()) {
        bodyDx = std::sin(2 * 3.14159265 * t / 1.2);
        bodyDy = std::sin(4 * 3.14159265 * t / 1.2);
        headDy = -std::sin(4 * 3.14159265 * t / 1.2) * 0.4;
    }
    const double sc = gEnemyArt.scale;
    const double cx = b.sans.x + sx;
    double y = g.sansLegsY + sy;  // base de cada peça
    int w = 0, h = 0;
    if (gEnemyArt.legs) {
        texSize(gEnemyArt.legs, w, h);
        drawTex(gEnemyArt.legs, cx - w * sc / 2, y - h * sc, w * sc, h * sc);
        y -= h * sc;
    }
    y += gEnemyArt.torsoDy;
    if (gEnemyArt.torso) {
        texSize(gEnemyArt.torso, w, h);
        drawTex(gEnemyArt.torso, cx + bodyDx - w * sc / 2, y + bodyDy - h * sc, w * sc, h * sc);
        y -= h * sc;
    }
    y += gEnemyArt.headDy;
    SDL_Texture* ht = (b.sans.head == "Tired2" && gEnemyArt.headTired) ? gEnemyArt.headTired : gEnemyArt.head;
    if (ht) {
        texSize(ht, w, h);
        drawTex(ht, cx + bodyDx - w * sc / 2, y + bodyDy + headDy - h * sc, w * sc, h * sc);
    }
}

// Balão de fala (desenho próprio): cantos em degrau, contorno azul-escuro, miolo creme e rabinho à esquerda.
static void steppedRect(double x, double y, double w, double h, Uint8 r, Uint8 g, Uint8 b) {
    fillRect(x + 6, y, w - 12, h, r, g, b);
    fillRect(x, y + 6, w, h - 12, r, g, b);
    fillRect(x + 3, y + 3, w - 6, h - 6, r, g, b);
}

static void drawBubble(double x, double y, double w, double h) {
    steppedRect(x, y, w, h, 40, 60, 140);          // contorno
    steppedRect(x + 3, y + 3, w - 6, h - 6, 250, 246, 232);  // miolo
    for (int j = 0; j < 6; ++j) fillRect(x - (6 - j) * 3, y + 34 + j * 3, (6 - j) * 3 + 3, 3, 40, 60, 140);
    for (int j = 1; j < 5; ++j) fillRect(x - ((6 - j) * 3 - 6), y + 34 + j * 3, (6 - j) * 3 - 6 + 3, 3, 250, 246, 232);
    fillRect(x, y + 37, 3, 12, 250, 246, 232);
}

static void drawBattle(const Game& g, double clock) {
    const Battle& b = g.battle;
    const int sx = static_cast<int>(b.shakeX), sy = static_cast<int>(b.shakeY);

    if (!b.blackScreen) {
        drawEnemy(g, sx, sy);
        if (g.speechVisible) {
            double bx = b.sans.x + 64, by = g.sansLegsY - 128;
            double tx = 32, ty = 16;
            if (gEnemyArt.bubble) {
                int bw, bh;
                texSize(gEnemyArt.bubble, bw, bh);
                drawTex(gEnemyArt.bubble, bx + gEnemyArt.bubbleDx, by + gEnemyArt.bubbleDy, bw * gEnemyArt.bubbleScale, bh * gEnemyArt.bubbleScale);
                tx += gEnemyArt.textDx;
                ty += gEnemyArt.textDy;
            } else {
                drawBubble(bx, by, 237, 104);
            }
            drawFont(gSansFont, g.speech.full, bx + tx, by + ty, 1, 0, 0, 0, (int)g.speech.shown);
        }
        // zona de combate: borda branca de 5 px com o interior preto
        if (b.zoneVisible) {
            fillRect(b.zone.l + sx, b.zone.t + sy, b.zone.w(), b.zone.h(), 255, 255, 255);
            fillRect(b.zone.l + 5 + sx, b.zone.t + 5 + sy, b.zone.w() - 10, b.zone.h() - 10, 0, 0, 0);
        }
        // Tudo que é ataque (ossos, plataformas, avisos, espetos) é cortado na área da caixa.
        // Única exceção: o ataque "boneslidev", cujos ossos passam por fora normalmente.
        // Tudo que é ataque é cortado na área da caixa. Única exceção: os ossos do "boneslidev"
        // (BoneHRepeat), também quando aparecem dentro do ataque final.
        const bool clip = g.state == Game::ST_ATTACK && b.zoneVisible;
        const SDL_Rect cr{(int)std::lround(b.zone.l + 5 + sx), (int)std::lround(b.zone.t + 5 + sy),
                          (int)std::lround(b.zone.w() - 10), (int)std::lround(b.zone.h() - 10)};
        if (clip) SDL_RenderSetClipRect(gR, &cr);
        for (const StabWarn& w : b.warns) {
            if (static_cast<int>(clock * 10) % 2 == 0) continue;
            if (T.stabWarn) {
                SDL_SetTextureAlphaMod(T.stabWarn, 120);
                SDL_SetTextureColorMod(T.stabWarn, 255, 255, 255);
                for (double yy = w.area.t; yy < w.area.b; yy += 16)
                    for (double xx = w.area.l; xx < w.area.r; xx += 16) {
                        SDL_Rect s{0, 0, (int)std::min(16.0, w.area.r - xx), (int)std::min(16.0, w.area.b - yy)};
                        SDL_Rect d{(int)xx + sx, (int)yy + sy, s.w, s.h};
                        SDL_RenderCopy(gR, T.stabWarn, &s, &d);
                    }
            } else {
                fillRect(w.area.l + sx, w.area.t + sy, w.area.w(), w.area.h(), 255, 0, 0, 90);
            }
        }
        for (const Platform& p : b.platforms) {
            fillRect(p.x + sx + 1, p.y + sy + 1, std::max(0.0, p.w - 2), 5, 46, 95, 46);   // miolo verde escuro
            drawThree(T.platform, 16, 7, false, 3, p.x + sx, p.y + sy, p.w, 7, 0, 255, 0);  // borda verde
        }
        for (const Bone& bn : b.bones) {
            Uint8 r, gg, bl;
            colorFor(bn.color, r, gg, bl);
            if (bn.noClip || !clip) SDL_RenderSetClipRect(gR, nullptr);
            else {
                SDL_RenderSetClipRect(gR, &cr);
                if (bn.x + bn.w < b.zone.l || bn.x > b.zone.r || bn.y + bn.h < b.zone.t || bn.y > b.zone.b) continue;
            }
            if (bn.vertical) drawThree(T.boneV, 10, 24, true, 8, bn.x + sx, bn.y + sy, bn.w, bn.h, r, gg, bl);
            else drawThree(T.boneH, 24, 10, false, 8, bn.x + sx, bn.y + sy, bn.w, bn.h, r, gg, bl);
        }
        if (clip) SDL_RenderSetClipRect(gR, &cr);
        // Espetos: uma fileira de ossos lado a lado (como no original), não um osso esticado.
        for (const Stab& s : b.stabs) {
            if (s.vertical) {
                for (double xx = s.x; xx < s.x + s.w - 0.5; xx += 12) {
                    double w = std::min(12.0, s.x + s.w - xx);
                    drawThree(T.stabV, 12, 24, true, 8, xx + sx, s.y + sy, w, s.h, 255, 255, 255);
                }
            } else {
                for (double yy = s.y; yy < s.y + s.h - 0.5; yy += 12) {
                    double h = std::min(12.0, s.y + s.h - yy);
                    drawThree(T.stabH, 24, 12, false, 8, s.x + sx, yy + sy, s.w, h, 255, 255, 255);
                }
            }
        }
        SDL_RenderSetClipRect(gR, nullptr);

        // alvo de ataque, barra e golpe
        if (g.targetVisible && T.target) {
            double w = std::max(0.0, g.targetW);
            SDL_SetTextureAlphaMod(T.target, (Uint8)(std::max(0.0, std::min(100.0, g.targetOpacity)) * 2.55));
            drawTex(T.target, 320 - w / 2, 320 - 117 / 2.0, w, 117);
        }
        if (g.barVisible) {
            int f = ((int)(clock * 8)) % 2;
            if (T.targetChoice[f]) drawTex(T.targetChoice[f], g.barX - 7, 320 - 64, 14, 128);
        }
        if (g.strikeVisible) {
            int f = std::min(5, (int)(g.strikeTime * 10));
            int w, h;
            texSize(T.strike[f], w, h);
            if (T.strike[f]) drawTex(T.strike[f], b.sans.x - w * 1.5 / 2, g.sansLegsY - 96 - h * 1.5 / 2, w * 1.5, h * 1.5);
        }
        if (g.missVisible) {
            if (g.missGray) SDL_SetTextureColorMod(gDamageFont.tex, 191, 191, 191);
            drawFont(gDamageFont, g.missText, g.missX, g.missY, 1, g.missGray ? 191 : 255, g.missGray ? 191 : 255, g.missGray ? 191 : 255);
        }

        // texto do quadro
        if (g.infoVisible) drawFont(gDefaultFont, g.info.full, 48, 272, 2, 255, 255, 255, (int)g.info.shown);

        // listas do menu
        if (g.state == Game::ST_LIST) {
            for (const MenuItem& it : g.items) {
                if (g.items.size() > 4 && it.arg / 4 != g.itemPage && it.action == Game::A_USE_ITEM) continue;
                drawFont(gDefaultFont, it.text, it.x + 32, it.y, 2);
            }
            if (g.showPageLabel) drawFont(gDefaultFont, "PAGE " + std::to_string(g.itemPage + 1), 384, 336, 2);
        }
    }

    // botões
    if (g.buttonsVisible && !b.blackScreen) {
        static const double bx[4] = {32, 184, 344, 496};
        for (int i = 0; i < 4; ++i) {
            SDL_Texture* t = (g.buttonSel == i && g.state == Game::ST_MENU) ? T.btnHi[i] : T.btn[i];
            drawTex(t, bx[i], 432, 110, 42);
        }
    }

    // blasters e feixes
    for (const Blaster& bl : b.blasters) {
        if (bl.beamVisible && bl.opacity > 0) {
            const double sc = bl.h / 44.0 / 2.0;
            const double ang = bl.ang * 3.14159265358979 / 180.0;
            const double ox = bl.x + std::cos(ang) * 70.0 * sc, oy = bl.y + std::sin(ang) * 70.0 * sc;
            const double thick = std::max(2.0, bl.baseSize * 3.0 / 4.0 + bl.sineSize);
            const Uint8 alpha = static_cast<Uint8>(std::max(0.0, std::min(100.0, bl.opacity)) * 2.55);
            if (T.white) {
                SDL_SetTextureAlphaMod(T.white, alpha);
                SDL_Rect dst{static_cast<int>(ox) + sx, static_cast<int>(oy - thick / 2) + sy, 900, static_cast<int>(thick)};
                SDL_Point pivot{0, static_cast<int>(thick / 2)};
                SDL_RenderCopyEx(gR, T.white, nullptr, &dst, bl.ang, &pivot, SDL_FLIP_NONE);
            }
        }
        SDL_Texture* tex = T.blaster;
        if (bl.fireAnim) {
            int f = std::min(4, static_cast<int>(std::max(0.0, bl.beamTimer) * 15));
            if (bl.state == Blaster::FIRE) f = 0;
            if (T.blasterFire[f]) tex = T.blasterFire[f];
        }
        if (tex) {
            SDL_Rect dst{static_cast<int>(bl.x - bl.w / 2) + sx, static_cast<int>(bl.y - bl.h / 2) + sy,
                         static_cast<int>(bl.w), static_cast<int>(bl.h)};
            SDL_SetTextureColorMod(tex, 255, 255, 255);
            SDL_RenderCopyEx(gR, tex, nullptr, &dst, bl.ang, nullptr, SDL_FLIP_NONE);
        }
    }

    // coração
    if (g.state != Game::ST_DEAD && b.heartVisible && b.heartMode != HEART_DEAD && T.heart) {
        if (b.heartMode == HEART_BLUE) SDL_SetTextureColorMod(T.heart, 0, 60, 255);
        else SDL_SetTextureColorMod(T.heart, 255, 0, 0);
        drawTex(T.heart, std::lround(b.heartX) - 8 + sx, std::lround(b.heartY) - 8 + sy, 16, 16, b.heartAngle);
    }
    if (g.state == Game::ST_DEAD) {
        if (g.deathStage == 0 && T.heart) {  // coração inteiro, parado
            SDL_SetTextureColorMod(T.heart, 255, 0, 0);
            drawTex(T.heart, std::lround(b.heartX) - 8, std::lround(b.heartY) - 8, 16, 16, 90);
        } else if (g.deathStage == 1) {      // coração partido ao meio (quadro "Split")
            SDL_Texture* sp = T.heartSplit ? T.heartSplit : T.heart;
            if (sp) {
                SDL_SetTextureColorMod(sp, 255, 0, 0);
                drawTex(sp, std::lround(b.heartX) - 8, std::lround(b.heartY) - 10, 16, 20, 0);
            }
        }
        for (const auto& s : g.shards) {
            int f = ((int)(g.sansT * 15)) % 4;
            if (T.shard[f]) { SDL_SetTextureColorMod(T.shard[f], 255, 0, 0); drawTex(T.shard[f], s.x - 4, s.y - 4, 8, 8); }
        }
        return;
    }

    // HP e KR (mesmo layout do original)
    if (!b.blackScreen) {
        drawFont(gBattleFont, "CHARA   LV 19", 32, 402, 3);
        drawTex(T.hpLabel, 224, 416 - 10, 23, 10);
        const double w = std::floor(b.maxHp * 1.2);
        fillRect(256, 400, w, 21, 191, 0, 0);
        const double cur = std::max(0.0, b.hp);
        fillRect(256, 400, std::floor(w * cur / b.maxHp), 21, 255, 255, 0);
        if (b.kr > 0) fillRect(256 + std::floor(w * (cur - b.kr) / b.maxHp), 400, std::ceil(w * b.kr / b.maxHp), 21, 255, 0, 255);
        drawTex(T.krLabel, 400 - 23, 416 - 10, 23, 10);
        char buf[32];
        std::snprintf(buf, sizeof buf, "%02d / %d", (int)std::ceil(cur), (int)b.maxHp);
        const bool kr = b.kr > 0;
        drawFont(gBattleFont, buf, 416, 400, 3, 255, kr ? 0 : 255, 255 * (kr ? 1 : 1));
    }
    if (!b.panicMessage.empty()) drawText(b.panicMessage, 8, 8, 2, 255, 80, 80);
}

// ---------------------------------------------------------------- programa
static void drawFrameOutline() {
    // contorno branco fino em volta da área do jogo (640x480)
    SDL_SetRenderDrawBlendMode(gR, SDL_BLENDMODE_NONE);
    SDL_SetRenderDrawColor(gR, 255, 255, 255, 255);
    SDL_Rect a{0, 0, 640, 480}, b{1, 1, 638, 478};
    SDL_RenderDrawRect(gR, &a);
    SDL_RenderDrawRect(gR, &b);
}

static Mix_Music* gMusic = nullptr;
static bool gMusicPaused = false;
static int gVolSfx = 100, gVolMusic = 100;  // 0..100 (Settings)
static bool gShowFps = false;
static void applyVolumes();
static int gFpsCap = 60;   // 30, 60, 120 ou 240
static const int kFpsCaps[4] = {30, 60, 120, 240};

static void applyVsync() {
#if SDL_VERSION_ATLEAST(2, 0, 18)
    SDL_RenderSetVSync(gR, gFpsCap <= 60 ? 1 : 0);
#endif
}

static std::vector<std::string> settingsLines() {
    return {"Music  < " + std::to_string(gVolMusic) + "% >", "Effects  < " + std::to_string(gVolSfx) + "% >",
            std::string("Show FPS  < ") + (gShowFps ? "ON" : "OFF") + " >",
            "FPS limit  < " + std::to_string(gFpsCap) + " >", "Back"};
}

// esquerda/direita mudam o valor da linha selecionada
static void settingsAdjust(int sel, int dir) {
    if (sel == 0) gVolMusic = std::max(0, std::min(100, gVolMusic + 10 * dir));
    if (sel == 1) gVolSfx = std::max(0, std::min(100, gVolSfx + 10 * dir));
    if (sel == 2) gShowFps = !gShowFps;
    if (sel == 3) {
        int i = 0;
        for (int k = 0; k < 4; ++k) if (kFpsCaps[k] == gFpsCap) i = k;
        gFpsCap = kFpsCaps[(i + 4 + dir) % 4];
        applyVsync();
    }
    applyVolumes();
}

static void applyVolumes() {
    Mix_Volume(-1, MIX_MAX_VOLUME * gVolSfx / 100);
    Mix_VolumeMusic(MIX_MAX_VOLUME * gVolMusic / 100);
}

static void handleSounds(Game& g) {
    for (const SoundEvent& s : g.sounds) {
        if (s.name == "__stop_all") {
            Mix_HaltChannel(-1);
            Mix_HaltMusic();
            gMusicPaused = false;
        } else if (s.name == "__music_pause") {
            if (Mix_PlayingMusic()) Mix_PauseMusic();
            gMusicPaused = true;
        } else if (s.name == "__music_resume") {
            if (gMusicPaused) { Mix_ResumeMusic(); gMusicPaused = false; }
        } else if (s.music) {
            if (!gMusic) gMusic = Mix_LoadMUS(path("music/mus_zz_megalovania.ogg").c_str());
            if (gMusic && !Mix_PlayingMusic()) Mix_PlayMusic(gMusic, -1);
        } else {
            playSound(s.name);
        }
    }
    g.sounds.clear();
}

// ---------------------------------------------------------------- menus (tela de título do original)
static const char* kAttackNames[] = {
    "sans_bluebone", "sans_bonegap1", "sans_bonegap1fast", "sans_bonegap2", "sans_boneslideh", "sans_boneslidev",
    "sans_bonestab1", "sans_bonestab2", "sans_bonestab3", "sans_final", "sans_intro", "sans_multi1", "sans_multi2",
    "sans_multi3", "sans_platformblaster", "sans_platformblasterfast", "sans_platforms1", "sans_platforms2",
    "sans_platforms3", "sans_platforms4", "sans_platforms4hard", "sans_randomblaster1", "sans_randomblaster2",
    "sans_spare"};
static const int kAttackCount = sizeof(kAttackNames) / sizeof(kAttackNames[0]);

// ---------------------------------------------------------------- pasta "custom attacks"
static bool isDir(const std::string& p) {
    DIR* d = opendir(p.c_str());
    if (!d) return false;
    closedir(d);
    return true;
}

// Procura uma subpasta (ex.: "custom attacks") dentro de SD:/wiiu/apps/<qualquer pasta>/ (o pacote já vem organizado assim).
static std::string findAppSubdir(const std::string& sub) {
    static const char* kApps[] = {"fs:/vol/external01/wiiu/apps", "sd:/wiiu/apps", "/vol/external01/wiiu/apps", "wiiu/apps"};
    static const char* kNames[] = {"Bad Time Simulator Wii U Edition", "Bad Time Simulator"};
    for (const char* base : kApps) {
        for (const char* n : kNames) {
            std::string p = std::string(base) + "/" + n + "/" + sub;
            if (isDir(p)) return p;
        }
        DIR* d = opendir(base);
        if (!d) continue;
        std::string found;
        while (dirent* e = readdir(d)) {
            std::string n = e->d_name;
            if (n == "." || n == "..") continue;
            std::string p = std::string(base) + "/" + n + "/" + sub;
            if (isDir(p)) { found = p; break; }
        }
        closedir(d);
        if (!found.empty()) return found;
    }
    if (isDir(sub)) return sub;
    return "";
}

static std::string findCustomDir() { return findAppSubdir("custom attacks"); }

static std::string gCustomDir;
static std::vector<std::string> gCustomFiles;  // nomes dos .csv (com extensão)

static void refreshCustom() {
    gCustomDir = findCustomDir();
    gCustomFiles.clear();
    if (gCustomDir.empty()) return;
    DIR* d = opendir(gCustomDir.c_str());
    if (!d) return;
    while (dirent* e = readdir(d)) {
        std::string n = e->d_name;
        if (n.size() > 4) {
            std::string ext = n.substr(n.size() - 4);
            for (char& c : ext) c = (char)std::tolower((unsigned char)c);
            if (ext == ".csv") gCustomFiles.push_back(n);
        }
    }
    closedir(d);
    std::sort(gCustomFiles.begin(), gCustomFiles.end());
}

enum Screen { SC_MAIN, SC_ENDLESS, SC_SINGLE, SC_CUSTOM, SC_CUSTOMLIST, SC_SETTINGS };
enum TitleAction { TA_NONE, TA_NORMAL, TA_PRACTICE, TA_ENDLESS_MENU, TA_ENDLESS, TA_SINGLE_MENU, TA_SINGLE,
                   TA_CUSTOM_MENU, TA_CUSTOM_LOAD, TA_CUSTOM_PICK, TA_CUSTOM_RUN, TA_SETTINGS };

struct Title {
    Screen screen = SC_MAIN;
    std::vector<MenuItem> items;
    int sel = 0;
    std::string heading;
    std::string customCsv, customName, note;
    double noteT = 0;
};

static void addItem(Title& t, int idx, const std::string& text, int action, int arg = 0, bool gray = false) {
    MenuItem m;
    m.text = text;
    m.x = 192;
    m.y = 96 + 32 * idx;
    m.action = action;
    m.arg = arg;
    m.gray = gray;
    t.items.push_back(m);
}

static void buildScreen(Title& t, Screen sc, int sel = 0) {
    t.screen = sc;
    t.items.clear();
    t.sel = sel;
    switch (sc) {
        case SC_MAIN:
            t.heading = "Select your bad time";
            addItem(t, 0, "Normal", TA_NORMAL);
            addItem(t, 1, "Practice", TA_PRACTICE);
            addItem(t, 2, "Endless", TA_ENDLESS_MENU);
            addItem(t, 3, "Single attack", TA_SINGLE_MENU);
            addItem(t, 4, "Custom attack", TA_CUSTOM_MENU);
            addItem(t, 5, "Settings", TA_SETTINGS);
            break;
        case SC_SETTINGS:
            t.heading = "Settings";
            break;
        case SC_ENDLESS:
            t.heading = "";
            addItem(t, 0, "Phase 1", TA_ENDLESS, 0);
            addItem(t, 1, "Phase 2", TA_ENDLESS, 1);
            break;
        case SC_SINGLE:
            t.heading = "Choose an attack";
            for (int i = 0; i < kAttackCount; ++i) addItem(t, i, kAttackNames[i], TA_SINGLE, i);
            break;
        case SC_CUSTOM:
            t.heading = "Custom attack";
            addItem(t, 0, "Load attack", TA_CUSTOM_LOAD);
            addItem(t, 1, "Run attack", t.customCsv.empty() ? TA_NONE : TA_CUSTOM_RUN, 0, t.customCsv.empty());
            break;
        case SC_CUSTOMLIST:
            t.heading = "Choose an attack";
            for (size_t i = 0; i < gCustomFiles.size(); ++i) {
                std::string n = gCustomFiles[i].substr(0, gCustomFiles[i].size() - 4);
                if (n.size() > 25) n = n.substr(0, 25);
                addItem(t, (int)i, n, TA_CUSTOM_PICK, (int)i);
            }
            break;
    }
}

static void drawCentered(const SpriteFont& f, const std::string& s, double y, int scale, Uint8 r = 255, Uint8 g = 255, Uint8 b = 255) {
    double w = 0;
    for (unsigned char c : s) w += f.widths[c] * scale;
    drawFont(f, s, (640 - w) / 2, y, scale, r, g, b);
}

static double titleScroll(const Title& t) {
    if (t.items.empty()) return 0;
    double center = t.items[t.sel].y - 16;
    return std::max(0.0, center - 240);
}

static void drawTitle(const Title& t) {
    const double sc = (t.screen == SC_SINGLE || t.screen == SC_CUSTOMLIST) ? titleScroll(t) : 0;
    if (!t.heading.empty()) drawCentered(gDefaultFont, t.heading, 32 - sc, 2);
    if (t.screen == SC_SETTINGS) {
        std::vector<std::string> ls = settingsLines();
        for (size_t i = 0; i < ls.size(); ++i) drawFont(gDefaultFont, ls[i], 224, 96 + 32 * (int)i, 2);
        if (T.heart) {
            SDL_SetTextureColorMod(T.heart, 255, 0, 0);
            drawTex(T.heart, 200 - 8, 96 + 32 * t.sel + 12 - 8, 16, 16, 90);
        }
        return;
    }
    for (size_t i = 0; i < t.items.size(); ++i) {
        const MenuItem& m = t.items[i];
        drawFont(gDefaultFont, m.text, m.x + 32, m.y - sc, 2, m.gray ? 128 : 255, m.gray ? 128 : 255, m.gray ? 128 : 255);
    }
    if (!t.items.empty() && T.heart) {
        const MenuItem& m = t.items[t.sel];
        SDL_SetTextureColorMod(T.heart, 255, 0, 0);
        drawTex(T.heart, m.x + 8 - 8, m.y + 12 - 8 - sc, 16, 16, 90);
    }
    if (t.screen == SC_CUSTOM && !t.customName.empty()) drawCentered(gBattleFont, "LOADED: " + t.customName, 240, 3, 120, 255, 120);
    if (t.noteT > 0 && !t.note.empty()) drawCentered(gBattleFont, t.note, 8, 3);
}

// Menu do botão + durante a luta: Resume / Settings / Exit
enum PauseScreen { PS_MAIN, PS_SETTINGS };
struct Pause {
    bool open = false;
    PauseScreen screen = PS_MAIN;
    int sel = 0;
};

static void drawPause(const Pause& p) {
    fillRect(0, 0, 640, 480, 0, 0, 0, 215);
    std::vector<std::string> lines;
    if (p.screen == PS_MAIN) {
        drawCentered(gDefaultFont, "Menu", 32, 2);
        lines = {"Resume", "Settings", "Exit"};
    } else {
        drawCentered(gDefaultFont, "Settings", 32, 2);
        lines = settingsLines();
    }
    for (size_t i = 0; i < lines.size(); ++i) drawFont(gDefaultFont, lines[i], 224, 96 + 32 * (int)i, 2);
    if (T.heart) {
        SDL_SetTextureColorMod(T.heart, 255, 0, 0);
        drawTex(T.heart, 200 - 8, 96 + 32 * p.sel + 12 - 8, 16, 16, 90);
    }
}

static void drawNotice(const Game& g) {
    if (g.noticeT > 0) drawFont(gDamageFont, g.noticeText, 16, 16, 1, 0, 255, 0);
    if (g.mode == Game::MODE_SINGLE) drawCentered(gBattleFont, "PRESS 'X' TO QUIT", 32, 3);
}

enum Mode { M_TITLE, M_GAME };

int main(int, char**) {
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMECONTROLLER | SDL_INIT_JOYSTICK) != 0) {
        std::fprintf(stderr, "SDL_Init falhou: %s\n", SDL_GetError());
        return 1;
    }
    IMG_Init(IMG_INIT_PNG);
    SDL_Window* win = SDL_CreateWindow("Bad Time Simulator", SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED, 1280, 720, 0);
    gR = SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (!gR) gR = SDL_CreateRenderer(win, -1, 0);
    SDL_RenderSetLogicalSize(gR, 640, 480);

#ifdef HAVE_ROMFS
    romfsInit();
#endif
    Mix_OpenAudio(48000, MIX_DEFAULT_FORMAT, 2, 2048);
    Mix_AllocateChannels(32);

    findRoot();
    setupFonts();
    gBattleFont.tex = loadTex("img/BattleFont.png");
    gDefaultFont.tex = loadTex("img/DefaultFont.png");
    gSansFont.tex = loadTex("img/SansFont.png");
    gDamageFont.tex = loadTex("img/DamageFont.png");
    T.heart = loadTex("img/heart.png");
    T.heartSplit = loadTex("img/heart_split.png");
    T.boneH = loadTex("img/boneh.png");
    T.boneV = loadTex("img/bonev.png");
    T.platform = loadTex("img/platform.png");
    T.blaster = loadTex("img/blaster.png");
    for (int i = 0; i < 5; ++i) T.blasterFire[i] = loadTex("img/blaster_fire" + std::to_string(i) + ".png");
    T.stabH = loadTex("img/stabh.png");
    T.stabV = loadTex("img/stabv.png");
    T.stabWarn = loadTex("img/stabwarn.png");
    T.target = loadTex("img/target.png");
    T.hpLabel = loadTex("img/hp.png");
    T.krLabel = loadTex("img/kr.png");
    static const char* kBtn[4] = {"fight", "act", "item", "mercy"};
    for (int i = 0; i < 4; ++i) {
        T.btn[i] = loadTex(std::string("img/btn_") + kBtn[i] + ".png");
        T.btnHi[i] = loadTex(std::string("img/btn_") + kBtn[i] + "_hi.png");
    }
    for (int i = 0; i < 2; ++i) T.targetChoice[i] = loadTex("img/targetchoice" + std::to_string(i) + ".png");
    for (int i = 0; i < 6; ++i) T.strike[i] = loadTex("img/strike" + std::to_string(i) + ".png");
    for (int i = 0; i < 4; ++i) T.shard[i] = loadTex("img/shard" + std::to_string(i) + ".png");
    {
        SDL_Surface* ws = SDL_CreateRGBSurfaceWithFormat(0, 1, 1, 32, SDL_PIXELFORMAT_RGBA32);
        if (ws) {
            SDL_FillRect(ws, nullptr, SDL_MapRGBA(ws->format, 255, 255, 255, 255));
            T.white = SDL_CreateTextureFromSurface(gR, ws);
            SDL_FreeSurface(ws);
            if (T.white) SDL_SetTextureBlendMode(T.white, SDL_BLENDMODE_BLEND);
        }
    }
    loadSounds();
    openPads();
    applyVolumes();
    applyVsync();
    refreshCustom();
    loadEnemyArt();

    Title title;
    buildScreen(title, SC_MAIN);
    Pause pause;
    Mode mode = M_TITLE;
    Game* game = nullptr;
    std::string customCsv;
    auto loader = [&customCsv](const std::string& n) {
        return n == "custom" ? customCsv : readFile(path("attacks/" + n + ".csv"));
    };

    auto startGame = [&](Game::Mode m, int arg, const std::string& single) {
        delete game;
        game = new Game(loader, m, arg, single);
        mode = M_GAME;
        pause = Pause();
    };
    auto backToTitle = [&]() {
        Mix_HaltChannel(-1);
        Mix_HaltMusic();
        gMusicPaused = false;
        delete game;
        game = nullptr;
        mode = M_TITLE;
        buildScreen(title, SC_MAIN);
    };

    Uint32 last = SDL_GetTicks();
    bool quit = false;
    int fpsFrames = 0, fpsShown = 0;
    double fpsClock = 0, clock = 0, footerT = 6;
    Input prev;
    bool prevStart = false;

    while (!quit) {
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_QUIT) quit = true;
            if (e.type == SDL_CONTROLLERDEVICEADDED) openPads();
        }
        Uint32 now = SDL_GetTicks();
        double dt = std::min(0.05, (now - last) / 1000.0);
        last = now;
        clock += dt;
        footerT -= dt;

        Input in = readInput();
        const bool startNow = anyButton(SDL_CONTROLLER_BUTTON_START);
        const bool startEdge = startNow && !prevStart;
        prevStart = startNow;
        const bool upE = in.up && !prev.up, downE = in.down && !prev.down;
        const bool leftE = in.left && !prev.left, rightE = in.right && !prev.right;
        const bool okE = in.confirm && !prev.confirm, backE = in.cancel && !prev.cancel;
        prev = in;

        SDL_SetRenderDrawBlendMode(gR, SDL_BLENDMODE_NONE);
        SDL_SetRenderDrawColor(gR, 0, 0, 0, 255);
        SDL_RenderClear(gR);

        if (mode == M_TITLE) {
            if (title.noteT > 0) title.noteT -= dt;
            int dx = (rightE ? 1 : 0) - (leftE ? 1 : 0), dy = (downE ? 1 : 0) - (upE ? 1 : 0);
            if (title.screen == SC_SETTINGS) {
                if (dy) { title.sel = (title.sel + 5 + dy) % 5; playSound("MenuCursor"); }
                if (dx && title.sel < 4) { settingsAdjust(title.sel, dx); playSound("MenuCursor"); }
                if ((okE && title.sel == 4) || backE) { playSound("MenuSelect"); buildScreen(title, SC_MAIN, 5); }
                drawTitle(title);
                goto frame_end;
            }
            if (dx || dy) {
                int ns = menuNavigate(title.items, title.sel, dx, dy);
                if (ns != title.sel) { title.sel = ns; playSound("MenuCursor"); }
            }
            if (okE && !title.items.empty() && !title.items[title.sel].gray) {
                const MenuItem it = title.items[title.sel];
                playSound("MenuSelect");
                switch (it.action) {
                    case TA_NORMAL: startGame(Game::MODE_NORMAL, 0, ""); break;
                    case TA_PRACTICE: startGame(Game::MODE_PRACTICE, 0, ""); break;
                    case TA_ENDLESS_MENU: buildScreen(title, SC_ENDLESS); break;
                    case TA_ENDLESS: startGame(Game::MODE_ENDLESS, it.arg, ""); break;
                    case TA_SINGLE_MENU: buildScreen(title, SC_SINGLE); break;
                    case TA_SINGLE: startGame(Game::MODE_SINGLE, 0, kAttackNames[it.arg]); break;
                    case TA_CUSTOM_MENU: buildScreen(title, SC_CUSTOM); break;
                    case TA_SETTINGS: buildScreen(title, SC_SETTINGS); break;
                    case TA_CUSTOM_LOAD:
                        refreshCustom();  // a lista é atualizada toda vez que você abre
                        if (gCustomFiles.empty()) {
                            title.note = gCustomDir.empty() ? "FOLDER 'custom attacks' NOT FOUND" : "NO .csv ATTACKS IN THE FOLDER";
                            title.noteT = 4;
                            buildScreen(title, SC_CUSTOM, 0);
                        } else {
                            buildScreen(title, SC_CUSTOMLIST);
                        }
                        break;
                    case TA_CUSTOM_PICK: {
                        std::string txt = readFile(gCustomDir + "/" + gCustomFiles[it.arg]);
                        if (txt.empty()) {
                            title.note = "EMPTY OR UNREADABLE FILE";
                            title.noteT = 3;
                            buildScreen(title, SC_CUSTOMLIST, it.arg);
                        } else {
                            customCsv = txt;
                            title.customCsv = txt;
                            title.customName = it.text;
                            buildScreen(title, SC_CUSTOM, 1);
                        }
                        break;
                    }
                    case TA_CUSTOM_RUN: startGame(Game::MODE_SINGLE, 0, "custom"); break;
                }
            } else if (backE && title.screen != SC_MAIN) {
                playSound("MenuSelect");
                Screen from = title.screen;
                if (from == SC_CUSTOMLIST) buildScreen(title, SC_CUSTOM, 0);
                else buildScreen(title, SC_MAIN, from == SC_ENDLESS ? 2 : from == SC_SINGLE ? 3 : 4);
            }
            drawTitle(title);
        } else {
            if (startEdge) { pause.open = !pause.open; pause.screen = PS_MAIN; pause.sel = 0; playSound("MenuSelect"); }
            if (pause.open) {
                const int n = pause.screen == PS_MAIN ? 3 : 5;
                if (downE) { pause.sel = (pause.sel + 1) % n; playSound("MenuCursor"); }
                if (upE) { pause.sel = (pause.sel + n - 1) % n; playSound("MenuCursor"); }
                if (pause.screen == PS_SETTINGS && (leftE || rightE) && pause.sel < 4) {
                    settingsAdjust(pause.sel, rightE ? 1 : -1);
                    playSound("MenuCursor");
                }
                if (backE) {
                    if (pause.screen == PS_SETTINGS) { pause.screen = PS_MAIN; pause.sel = 1; }
                    else pause.open = false;
                    playSound("MenuSelect");
                }
                if (okE) {
                    playSound("MenuSelect");
                    if (pause.screen == PS_MAIN) {
                        if (pause.sel == 0) pause.open = false;
                        else if (pause.sel == 1) { pause.screen = PS_SETTINGS; pause.sel = 0; }
                        else { backToTitle(); drawTitle(title); goto frame_end; }
                    } else if (pause.sel == 4) {
                        pause.screen = PS_MAIN;
                        pause.sel = 1;
                    }
                }
                drawBattle(*game, clock);
                drawNotice(*game);
                drawPause(pause);
            } else {
                game->update(dt, in);
                handleSounds(*game);
                drawBattle(*game, clock);
                drawNotice(*game);
                if (game->finished) {  // venceu, morreu ou saiu: volta ao menu principal (como no original)
                    backToTitle();
                }
            }
        }
    frame_end:
        ++fpsFrames;
        fpsClock += dt;
        if (fpsClock >= 1.0) {
            fpsShown = static_cast<int>(fpsFrames / fpsClock + 0.5);
            fpsFrames = 0;
            fpsClock = 0;
        }
        if (footerT > 0 || gTexFail > 0) {
            drawText(gRootInfo + "  IMG " + std::to_string(gTexOk) + "/" + std::to_string(gTexOk + gTexFail) +
                     "  SOM " + std::to_string(gSounds.size()), 8, 462, 1,
                     gRootInfo.rfind("ARQUIVOS", 0) == 0 ? 120 : 255, gRootInfo.rfind("ARQUIVOS", 0) == 0 ? 255 : 80, 80);
        }
        if (gShowFps) drawText("FPS " + std::to_string(fpsShown), 560, 8, 1, 120, 255, 120);
        drawFrameOutline();
        SDL_RenderPresent(gR);
        {   // limite de FPS escolhido nos Settings
            Uint32 spent = SDL_GetTicks() - now;
            Uint32 want = 1000 / (Uint32)gFpsCap;
            if (spent < want) SDL_Delay(want - spent);
        }
    }

    delete game;
    for (auto& kv : gSounds) Mix_FreeChunk(kv.second);
    if (gMusic) Mix_FreeMusic(gMusic);
    Mix_CloseAudio();
    SDL_DestroyRenderer(gR);
    SDL_DestroyWindow(win);
    IMG_Quit();
    SDL_Quit();
    return 0;
}
