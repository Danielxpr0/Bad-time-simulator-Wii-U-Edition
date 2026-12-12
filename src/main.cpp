// Bad Time Simulator: Wii U Edition - camada de tela, som e controles (SDL2).
// Versão de teste: escolhe um ataque do jogo original e roda a luta.
// Toda a lógica da luta fica em src/core (sem dependência de plataforma).
#include <SDL2/SDL.h>
#include <SDL2/SDL_image.h>
#include <SDL2/SDL_mixer.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

#include "battle.hpp"

using namespace bts;

#include "font_data.h"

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

// Textura com R e B trocados (o coração vermelho vira azul).
static SDL_Texture* loadSwapped(const std::string& rel) {
    SDL_Surface* s0 = IMG_Load(path(rel).c_str());
    if (!s0) return nullptr;
    SDL_Surface* s = SDL_ConvertSurfaceFormat(s0, SDL_PIXELFORMAT_RGBA32, 0);
    SDL_FreeSurface(s0);
    if (!s) return nullptr;
    SDL_LockSurface(s);
    for (int y = 0; y < s->h; ++y) {
        Uint8* row = static_cast<Uint8*>(s->pixels) + y * s->pitch;
        for (int x = 0; x < s->w; ++x) std::swap(row[x * 4 + 0], row[x * 4 + 2]);
    }
    SDL_UnlockSurface(s);
    SDL_Texture* t = SDL_CreateTextureFromSurface(gR, s);
    SDL_FreeSurface(s);
    return t;
}

// ---------------------------------------------------------------- texto
static SDL_Texture* gFont = nullptr;
static const int kCw = 8, kCh = 14;

static void drawText(const std::string& s, int x, int y, int scale = 2, Uint8 r = 255, Uint8 g = 255, Uint8 b = 255) {
    if (!gFont) return;
    SDL_SetTextureColorMod(gFont, r, g, b);
    for (char c : s) {
        int i = (c >= 32 && c < 127) ? c - 32 : 0;
        SDL_Rect src{(i % 16) * kCw, (i / 16) * kCh, kCw, kCh};
        SDL_Rect dst{x, y, kCw * scale, kCh * scale};
        SDL_RenderCopy(gR, gFont, &src, &dst);
        x += (kCw - 1) * scale;
    }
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
    SDL_Texture *heart = nullptr, *heartBlue = nullptr, *boneH = nullptr, *boneV = nullptr, *platform = nullptr,
                *blaster = nullptr, *white = nullptr;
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

static void drawBattle(const Battle& b, double clock) {
    const int sx = static_cast<int>(b.shakeX), sy = static_cast<int>(b.shakeY);
    SDL_Rect vp{sx, sy, 640, 480};
    (void)vp;

    if (!b.blackScreen) {
        // zona de combate: borda branca de 5 px com o interior preto
        if (b.zoneVisible) {
            fillRect(b.zone.l + sx, b.zone.t + sy, b.zone.w(), b.zone.h(), 255, 255, 255);
            fillRect(b.zone.l + 5 + sx, b.zone.t + 5 + sy, b.zone.w() - 10, b.zone.h() - 10, 0, 0, 0);
        }
        for (const StabWarn& w : b.warns) {
            if (static_cast<int>(clock * 10) % 2 == 0) continue;
            fillRect(w.area.l + sx, w.area.t + sy, w.area.w(), w.area.h(), 255, 0, 0, 90);
        }
        for (const Platform& p : b.platforms) {
            drawThree(T.platform, 16, 7, false, 3, p.x + sx, p.y + sy, p.w, 7, 0, 255, 0);
        }
        for (const Bone& bn : b.bones) {
            Uint8 r, g, bl;
            colorFor(bn.color, r, g, bl);
            if (bn.vertical) drawThree(T.boneV, 10, 24, true, 8, bn.x + sx, bn.y + sy, bn.w, bn.h, r, g, bl);
            else drawThree(T.boneH, 24, 10, false, 8, bn.x + sx, bn.y + sy, bn.w, bn.h, r, g, bl);
        }
        for (const Stab& s : b.stabs) fillRect(s.x + sx, s.y + sy, s.w, s.h, 255, 255, 255);
    }

    // blasters e feixes
    for (const Blaster& bl : b.blasters) {
        if (bl.beamVisible && bl.opacity > 0) {
            // feixe: um único retângulo girado (uma chamada de desenho só)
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
            SDL_RenderCopyEx(gR, tex, nullptr, &dst, bl.ang - 90.0, nullptr, SDL_FLIP_NONE);
        }
    }

    // coração
    if (b.heartVisible && b.heartMode != HEART_DEAD) {
        SDL_Texture* h = (b.heartMode == HEART_BLUE) ? T.heartBlue : T.heart;
        if (h) {
            SDL_Rect dst{static_cast<int>(std::lround(b.heartX)) - 8 + sx, static_cast<int>(std::lround(b.heartY)) - 8 + sy, 16, 16};
            SDL_RenderCopy(gR, h, nullptr, &dst);
        }
    }

    // HP e KR
    const int barX = 250, barY = 410;
    drawText("HP", barX - 50, barY - 4, 2);
    fillRect(barX, barY, b.maxHp * 1.2, 20, 191, 0, 0);
    fillRect(barX, barY, std::max(0.0, b.hp - b.kr) * 1.2, 20, 255, 255, 0);
    fillRect(barX + std::max(0.0, b.hp - b.kr) * 1.2, barY, std::max(0.0, b.kr) * 1.2, 20, 255, 0, 255);
    char buf[32];
    std::snprintf(buf, sizeof buf, "KR %d / %d", static_cast<int>(std::ceil(std::max(0.0, b.hp))), static_cast<int>(b.maxHp));
    drawText(buf, barX + static_cast<int>(b.maxHp * 1.2) + 12, barY - 4, 2);

    if (!b.panicMessage.empty()) drawText(b.panicMessage, 8, 8, 2, 255, 80, 80);
}

// ---------------------------------------------------------------- programa
static const char* kAttacks[] = {
    "sans_bluebone", "sans_bonegap1", "sans_bonegap1fast", "sans_bonegap2", "sans_boneslideh", "sans_boneslidev",
    "sans_bonestab1", "sans_bonestab2", "sans_bonestab3", "sans_final", "sans_multi1", "sans_multi2",
    "sans_multi3", "sans_platformblaster", "sans_platformblasterfast", "sans_platforms1", "sans_platforms2",
    "sans_platforms3", "sans_platforms4", "sans_platforms4hard", "sans_randomblaster1", "sans_randomblaster2",
    "sans_spare"};
static const int kAttackCount = sizeof(kAttacks) / sizeof(kAttacks[0]);

static void drawFrameOutline() {
    // contorno branco fino em volta da área do jogo (640x480)
    SDL_SetRenderDrawBlendMode(gR, SDL_BLENDMODE_NONE);
    SDL_SetRenderDrawColor(gR, 255, 255, 255, 255);
    SDL_Rect a{0, 0, 640, 480}, b{1, 1, 638, 478};
    SDL_RenderDrawRect(gR, &a);
    SDL_RenderDrawRect(gR, &b);
}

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
    gFont = IMG_LoadTexture_RW(gR, SDL_RWFromConstMem(kFontPng, static_cast<int>(kFontPngSize)), 1);
    T.heart = loadTex("img/heart.png");
    T.heartBlue = loadSwapped("img/heart.png");
    T.boneH = loadTex("img/boneh.png");
    T.boneV = loadTex("img/bonev.png");
    T.platform = loadTex("img/platform.png");
    T.blaster = loadTex("img/blaster.png");
    for (int i = 0; i < 5; ++i) T.blasterFire[i] = loadTex("img/blaster_fire" + std::to_string(i) + ".png");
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

    Battle battle;
    enum { MENU, FIGHT } mode = MENU;
    int sel = 0;
    Input prev;
    double clock = 0, hold = 0;
    Uint32 last = SDL_GetTicks();
    bool quit = false;
    int fpsFrames = 0, fpsShown = 0;
    double fpsClock = 0;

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

        Input in = readInput();
        const bool start = anyButton(SDL_CONTROLLER_BUTTON_START);

        SDL_SetRenderDrawBlendMode(gR, SDL_BLENDMODE_NONE);
        SDL_SetRenderDrawColor(gR, 0, 0, 0, 255);
        SDL_RenderClear(gR);

        if (mode == MENU) {
            drawText("BAD TIME SIMULATOR", 150, 20, 3);
            drawText("WII U EDITION (TESTE)", 190, 62, 2, 200, 200, 200);
            const int perCol = 12;
            for (int i = 0; i < kAttackCount; ++i) {
                int col = i / perCol, row = i % perCol;
                bool on = (i == sel);
                drawText(std::string(on ? "* " : "  ") + (kAttacks[i] + 5), 40 + col * 300, 120 + row * 26, 2,
                         on ? 255 : 200, on ? 255 : 200, on ? 0 : 200);
            }
            drawText("D-PAD: ESCOLHER   A: LUTAR", 110, 440, 2, 160, 160, 160);
            drawText(gRootInfo + "  IMG " + std::to_string(gTexOk) + "/" + std::to_string(gTexOk + gTexFail) +
                     "  SOM " + std::to_string(gSounds.size()), 8, 460, 1,
                     gRootInfo.rfind("ARQUIVOS", 0) == 0 ? 120 : 255, gRootInfo.rfind("ARQUIVOS", 0) == 0 ? 255 : 80, 80);

            if (in.down && !prev.down) sel = (sel + 1) % kAttackCount;
            if (in.up && !prev.up) sel = (sel + kAttackCount - 1) % kAttackCount;
            if (in.right && !prev.right) sel = std::min(kAttackCount - 1, sel + perCol);
            if (in.left && !prev.left) sel = std::max(0, sel - perCol);
            if (in.confirm && !prev.confirm) {
                std::string csv = readFile(path(std::string("attacks/") + kAttacks[sel] + ".csv"));
                battle = Battle();
                battle.heartVisible = true;
                battle.heartX = 320;
                battle.heartY = 321;
                battle.startAttack(csv);
                mode = FIGHT;
                hold = 0;
            }
        } else {
            battle.update(dt, in);
            for (const SoundEvent& s : battle.sounds) {
                if (s.name == "__stop_all") Mix_HaltChannel(-1);
                else if (!s.music) playSound(s.name);
            }
            battle.sounds.clear();
            drawBattle(battle, clock);

            if (battle.dead) {
                drawText("VOCE MORREU - APERTE A", 120, 200, 2, 255, 80, 80);
                if (in.confirm && !prev.confirm && battle.deathTimer > 0.5) mode = MENU;
            } else if (battle.attackFinished()) {
                hold += dt;
                if (hold > 0.8) mode = MENU;
            }
            if (start) {   // botão + sai da luta
                Mix_HaltChannel(-1);
                mode = MENU;
            }
        }
        ++fpsFrames;
        fpsClock += dt;
        if (fpsClock >= 1.0) {
            fpsShown = static_cast<int>(fpsFrames / fpsClock + 0.5);
            fpsFrames = 0;
            fpsClock = 0;
        }
        drawText("FPS " + std::to_string(fpsShown), 540, 8, 1, 120, 255, 120);
        drawFrameOutline();
        prev = in;
        SDL_RenderPresent(gR);
    }

    for (auto& kv : gSounds) Mix_FreeChunk(kv.second);
    Mix_CloseAudio();
    SDL_DestroyRenderer(gR);
    SDL_DestroyWindow(win);
    IMG_Quit();
    SDL_Quit();
    return 0;
}
