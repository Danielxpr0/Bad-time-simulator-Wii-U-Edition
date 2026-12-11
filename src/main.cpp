#include <SDL2/SDL.h>
#include <SDL2/SDL_image.h>
#include <SDL2/SDL_mixer.h>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>
#include "battle.hpp"

// Resolução lógica clássica do Undertale / Bad Time Simulator
constexpr int LOGICAL_W = 640;
constexpr int LOGICAL_H = 480;

// Mapeamento padrão de botões do Wii U via SDL2
enum WiiUButtons {
    WIIU_BTN_A = 0,
    WIIU_BTN_B = 1,
    WIIU_BTN_X = 2,
    WIIU_BTN_Y = 3,
    WIIU_BTN_L = 4,
    WIIU_BTN_R = 5,
    WIIU_BTN_ZL = 6,
    WIIU_BTN_ZR = 7,
    WIIU_BTN_PLUS = 8,
    WIIU_BTN_MINUS = 9,
    WIIU_BTN_LEFT = 10,
    WIIU_BTN_UP = 11,
    WIIU_BTN_RIGHT = 12,
    WIIU_BTN_DOWN = 13
};

struct AttackDirector {
    int wave = 0;
    float waveTimer = 0.0f;
    float spawnTimer = 0.0f;

    void reset() {
        wave = 0;
        waveTimer = 0.0f;
        spawnTimer = 0.0f;
    }

    void update(float dt, Battle& battle) {
        waveTimer += dt;
        spawnTimer += dt;

        // Alterna ondas de ataque a cada 8 segundos
        if (waveTimer >= 8.0f) {
            waveTimer = 0.0f;
            spawnTimer = 0.0f;
            wave = (wave + 1) % 4;

            if (wave == 0) {
                battle.setHeartMode(HeartMode::RED);
                battle.box.targetWidth = 170.0f;
                battle.box.targetHeight = 170.0f;
            } else if (wave == 1) {
                battle.slamHeart(GravityDir::DOWN, 420.0f);
                battle.box.targetWidth = 240.0f;
                battle.box.targetHeight = 140.0f;
            } else if (wave == 2) {
                battle.setHeartMode(HeartMode::RED);
                battle.box.targetWidth = 200.0f;
                battle.box.targetHeight = 200.0f;
            } else if (wave == 3) {
                battle.slamHeart(GravityDir::DOWN, 400.0f);
                battle.box.targetWidth = 260.0f;
                battle.box.targetHeight = 150.0f;
            }
        }

        // Padrão 0: Ossos cruzados + Gaster Blasters mirando no jogador
        if (wave == 0) {
            if (spawnTimer >= 0.85f) {
                spawnTimer = 0.0f;
                Bone b1{battle.box.x - 110.0f, battle.box.y - 45.0f, 10.0f, 70.0f, 150.0f, 0.0f, BoneColor::WHITE, 3.0f, true};
                Bone b2{battle.box.x + 110.0f, battle.box.y + 45.0f, 10.0f, 70.0f, -150.0f, 0.0f, BoneColor::WHITE, 3.0f, true};
                battle.bones.push_back(b1);
                battle.bones.push_back(b2);

                float angle = std::atan2(battle.heart.y - 140.0f, battle.heart.x - 320.0f) * 180.0f / 3.14159265f - 90.0f;
                GasterBlaster gb{320.0f, 40.0f, 320.0f, 140.0f, angle, 1.0f, 0.65f, 0.35f, false, true};
                battle.blasters.push_back(gb);
            }
        }
        // Padrão 1: Coração Azul - Salto sobre ossos rasteiros e ossos azuis
        else if (wave == 1) {
            if (spawnTimer >= 0.75f) {
                spawnTimer = 0.0f;
                bool isBlue = (std::rand() % 3 == 0);
                float h = isBlue ? 120.0f : 32.0f;
                float yPos = battle.box.y + (battle.box.height * 0.5f) - (h * 0.5f);
                Bone b{battle.box.x + 140.0f, yPos, 12.0f, h, -190.0f, 0.0f,
                       isBlue ? BoneColor::BLUE : BoneColor::WHITE, 3.0f, true};
                battle.bones.push_back(b);
            }
        }
        // Padrão 2: Cerco de Gaster Blasters em cruz
        else if (wave == 2) {
            if (spawnTimer >= 1.1f) {
                spawnTimer = 0.0f;
                float offset = ((std::rand() % 3) - 1) * 55.0f;
                battle.blasters.push_back({120.0f, battle.box.y + offset, 180.0f, battle.box.y + offset, -90.0f, 1.0f, 0.6f, 0.35f, false, true});
                battle.blasters.push_back({battle.box.x - offset, 120.0f, battle.box.x - offset, 180.0f, 0.0f, 1.0f, 0.6f, 0.35f, false, true});
            }
        }
        // Padrão 3: Plataformas móveis sobre mar de ossos
        else if (wave == 3) {
            if (spawnTimer >= 0.9f) {
                spawnTimer = 0.0f;
                float floorY = battle.box.y + (battle.box.height * 0.5f) - 12.0f;
                battle.bones.push_back({battle.box.x + 150.0f, floorY, 24.0f, 24.0f, -180.0f, 0.0f, BoneColor::WHITE, 3.0f, true});
                battle.platforms.push_back({battle.box.x + 150.0f, battle.box.y + 10.0f, 65.0f, 8.0f, -130.0f, 0.0f, true, 3.5f, true});
            }
        }
    }
};

void drawHeart(SDL_Renderer* renderer, const Heart& h) {
    if (h.mode == HeartMode::RED) {
        SDL_SetRenderDrawColor(renderer, 255, 0, 0, 255);
    } else {
        SDL_SetRenderDrawColor(renderer, 0, 60, 255, 255);
    }

    int cx = (int)h.x;
    int cy = (int)h.y;
    int half = (int)(h.size * 0.5f);

    // Desenho estilizado em pixel-art do coração
    SDL_Rect core = {cx - half + 2, cy - half + 3, (int)h.size - 4, (int)h.size - 6};
    SDL_Rect lobeL = {cx - half + 1, cy - half + 1, 6, 6};
    SDL_Rect lobeR = {cx + half - 7, cy - half + 1, 6, 6};
    SDL_Rect tip = {cx - 2, cy + half - 3, 4, 3};

    SDL_RenderFillRect(renderer, &core);
    SDL_RenderFillRect(renderer, &lobeL);
    SDL_RenderFillRect(renderer, &lobeR);
    SDL_RenderFillRect(renderer, &tip);
}

void drawBattle(SDL_Renderer* renderer, const Battle& battle) {
    // Fundo preto
    SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
    SDL_RenderClear(renderer);

    // Sans minimalista acima da caixa de batalha
    int sansX = 320;
    int sansY = 135;
    SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);
    SDL_Rect head = {sansX - 22, sansY - 35, 44, 38};
    SDL_RenderFillRect(renderer, &head);
    // Jaqueta azul
    SDL_SetRenderDrawColor(renderer, 40, 110, 230, 255);
    SDL_Rect jacket = {sansX - 30, sansY + 5, 60, 48};
    SDL_RenderFillRect(renderer, &jacket);
    // Camisa branca e olhos
    SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);
    SDL_Rect shirt = {sansX - 10, sansY + 5, 20, 48};
    SDL_RenderFillRect(renderer, &shirt);
    SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
    SDL_Rect eyeL = {sansX - 14, sansY - 22, 9, 9};
    SDL_Rect eyeR = {sansX + 5, sansY - 22, 9, 9};
    SDL_RenderFillRect(renderer, &eyeL);
    SDL_RenderFillRect(renderer, &eyeR);
    // Olho azul brilhante do Sans
    SDL_SetRenderDrawColor(renderer, 0, 220, 255, 255);
    SDL_Rect pupilL = {sansX - 11, sansY - 19, 4, 4};
    SDL_RenderFillRect(renderer, &pupilL);

    // Plataformas
    for (const auto& p : battle.platforms) {
        if (!p.active) continue;
        if (p.green) SDL_SetRenderDrawColor(renderer, 0, 220, 60, 255);
        else SDL_SetRenderDrawColor(renderer, 180, 60, 220, 255);
        SDL_Rect r = {(int)(p.x - p.width * 0.5f), (int)(p.y - p.height * 0.5f), (int)p.width, (int)p.height};
        SDL_RenderFillRect(renderer, &r);
    }

    // Ossos
    for (const auto& b : battle.bones) {
        if (!b.active) continue;
        if (b.color == BoneColor::WHITE) SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);
        else if (b.color == BoneColor::BLUE) SDL_SetRenderDrawColor(renderer, 0, 180, 255, 255);
        else SDL_SetRenderDrawColor(renderer, 255, 150, 0, 255);

        SDL_Rect r = {(int)(b.x - b.width * 0.5f), (int)(b.y - b.height * 0.5f), (int)b.width, (int)b.height};
        SDL_RenderFillRect(renderer, &r);
    }

    // Caixa de Batalha (borda branca grossa de 4px)
    SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);
    int bx = (int)(battle.box.x - battle.box.width * 0.5f);
    int by = (int)(battle.box.y - battle.box.height * 0.5f);
    int bw = (int)battle.box.width;
    int bh = (int)battle.box.height;
    for (int i = 0; i < 4; ++i) {
        SDL_Rect border = {bx - i, by - i, bw + i * 2, bh + i * 2};
        SDL_RenderDrawRect(renderer, &border);
    }

    // Coração
    if (!battle.gameOver) {
        drawHeart(renderer, battle.heart);
    }

    // Gaster Blasters e Feixes
    for (const auto& gb : battle.blasters) {
        if (!gb.active) continue;

        if (gb.firing) {
            float rad = (gb.angle + 90.0f) * 3.14159265f / 180.0f;
            float dx = std::cos(rad);
            float dy = std::sin(rad);

            SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);
            for (int step = 0; step < 750; step += 4) {
                int px = (int)(gb.x + dx * step);
                int py = (int)(gb.y + dy * step);
                int radius = (int)(18.0f * gb.scale);
                SDL_Rect seg = {px - radius, py - radius, radius * 2, radius * 2};
                SDL_RenderFillRect(renderer, &seg);
            }
        }

        // Cabeça do Blaster
        SDL_SetRenderDrawColor(renderer, 230, 230, 240, 255);
        SDL_Rect headRect = {(int)gb.x - 18, (int)gb.y - 18, 36, 36};
        SDL_RenderFillRect(renderer, &headRect);
        SDL_SetRenderDrawColor(renderer, 0, 200, 255, 255);
        SDL_Rect glow = {(int)gb.x - 8, (int)gb.y - 6, 16, 8};
        SDL_RenderFillRect(renderer, &glow);
    }

    // Barra de HP e KR (Karma)
    int barX = 240;
    int barY = 435;
    int barW = 110;
    int barH = 18;

    // Fundo vermelho da barra
    SDL_SetRenderDrawColor(renderer, 190, 0, 0, 255);
    SDL_Rect bgBar = {barX, barY, barW, barH};
    SDL_RenderFillRect(renderer, &bgBar);

    // HP atual (amarelo)
    int hpW = (int)((float)battle.hp / (float)battle.maxHp * barW);
    if (hpW > 0) {
        SDL_SetRenderDrawColor(renderer, 255, 255, 0, 255);
        SDL_Rect hpBar = {barX, barY, hpW, barH};
        SDL_RenderFillRect(renderer, &hpBar);
    }

    // KR (roxo sobre o final da barra amarela)
    int krW = (int)(battle.kr / (float)battle.maxHp * barW);
    if (krW > 0 && hpW > 0) {
        int actualKrW = std::min(krW, hpW);
        SDL_SetRenderDrawColor(renderer, 200, 0, 220, 255);
        SDL_Rect krBar = {barX + hpW - actualKrW, barY, actualKrW, barH};
        SDL_RenderFillRect(renderer, &krBar);
    }

    // Tela de Game Over simples (aperte A ou + para reiniciar)
