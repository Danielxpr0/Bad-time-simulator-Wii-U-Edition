// Teste sem tela: roda cada ataque do jogo original do começo ao fim e confere que
// o interpretador e a simulação chegam em EndAttack sem erros.
#include <dirent.h>

#include <algorithm>
#include <cstdio>
#include <vector>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

#include "../src/core/battle.hpp"
#include "../src/core/game.hpp"

using namespace bts;

static std::string readFile(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    std::stringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

static int failures = 0;
#define CHECK(cond, msg)                                              \
    do {                                                              \
        if (!(cond)) {                                                \
            std::printf("  FALHOU: %s\n", msg);                       \
            ++failures;                                               \
        }                                                             \
    } while (0)

// ---- Testes do interpretador (exemplos da documentação do jcw87) ----
static void testTimeline() {
    std::printf("[timeline]\n");
    std::vector<std::string> calls;
    Timeline tl;
    auto call = [&](const std::string& n, const Args& a) {
        std::string s = n;
        for (const auto& x : a)
            if (!x.empty()) s += " " + x;
        calls.push_back(s);
    };
    auto panic = [&](const std::string& m) { calls.push_back("PANIC " + m); };

    // Laço com contador, rótulo e variáveis
    tl.play(
        "0,SET,i,0\n"
        "0,:loop\n"
        "0,Ping,$i\n"
        "0.5,ADD,i,$i,1\n"
        "0,JMPL,loop,$i,3\n"
        "0,Done\n");
    for (int i = 0; i < 400 && tl.isRunning(); ++i) tl.update(1.0 / 60.0, call, panic);
    CHECK(calls.size() == 4, "laço deveria chamar Ping 3 vezes + Done");
    if (calls.size() == 4) {
        CHECK(calls[0] == "Ping 0" && calls[1] == "Ping 1" && calls[2] == "Ping 2", "valores de $i");
        CHECK(calls[3] == "Done", "Done no final");
    }

    // Tempo: duas linhas com atraso devem sair espaçadas
    calls.clear();
    tl.play("1,First\n1,Second\n");
    int frameFirst = -1, frameSecond = -1;
    for (int f = 0; f < 400; ++f) {
        size_t before = calls.size();
        tl.update(1.0 / 60.0, call, panic);
        if (calls.size() > before) {
            if (calls.back() == "First") frameFirst = f;
            if (calls.back() == "Second") frameSecond = f;
        }
    }
    CHECK(frameFirst >= 58 && frameFirst <= 62, "First em ~1 s");
    CHECK(frameSecond >= 118 && frameSecond <= 122, "Second em ~2 s");

    // Detecção de laço infinito
    calls.clear();
    tl.play("0,:a\n0,JMPABS,a\n");
    tl.update(1.0 / 60.0, call, panic);
    CHECK(!calls.empty() && calls.back().rfind("PANIC Infinite loop", 0) == 0, "laço infinito detectado");

    // Rótulo inexistente
    calls.clear();
    tl.play("0,JMPABS,nada\n");
    tl.update(1.0 / 60.0, call, panic);
    CHECK(!calls.empty() && calls.back().rfind("PANIC Label nada", 0) == 0, "rótulo inexistente detectado");
}

// ---- Roda um ataque inteiro ----
struct Result {
    bool finished = false;
    bool panicked = false;
    double seconds = 0;
    size_t maxBones = 0, maxBlasters = 0, maxPlatforms = 0;
    double hpLeft = 0, krLeft = 0;
    bool dead = false;
};

static Result runAttack(const std::string& csv, int heartModeHint) {
    Battle b;
    (void)heartModeHint;
    b.startAttack(csv);
    Result r;
    Input in;  // não faz nada: o teste só quer saber se o ataque roda
    const double dt = 1.0 / 60.0;
    for (int f = 0; f < 60 * 240; ++f) {
        b.update(dt, in);
        r.maxBones = std::max(r.maxBones, b.bones.size() + b.stabs.size());
        r.maxBlasters = std::max(r.maxBlasters, b.blasters.size());
        r.maxPlatforms = std::max(r.maxPlatforms, b.platforms.size());
        if (!b.panicMessage.empty()) {
            r.panicked = true;
            std::printf("  panic: %s\n", b.panicMessage.c_str());
            break;
        }
        if (b.attackFinished()) {
            r.finished = true;
            r.seconds = f * dt;
            break;
        }
        if (b.dead) {
            r.dead = true;
            r.seconds = f * dt;
            break;
        }
    }
    r.hpLeft = b.hp;
    r.krLeft = b.kr;
    return r;
}

int main(int argc, char** argv) {
    std::string dir = argc > 1 ? argv[1] : "romfs/attacks";
    if (argc > 2 && std::string(argv[2]) == "all") {  // valida todos os .csv de uma pasta (custom attacks)
        DIR* d = opendir(dir.c_str());
        if (!d) { std::printf("pasta nao encontrada: %s\n", dir.c_str()); return 1; }
        std::vector<std::string> files;
        while (dirent* e = readdir(d)) {
            std::string n = e->d_name;
            if (n.size() > 4 && n.substr(n.size() - 4) == ".csv") files.push_back(n);
        }
        closedir(d);
        std::sort(files.begin(), files.end());
        for (const std::string& n : files) {
            Result r = runAttack(readFile(dir + "/" + n), 0);
            std::printf("%-28s %s  %6.2fs  ossos<=%zu blasters<=%zu\n", n.c_str(),
                        r.finished ? "ok" : (r.dead ? "MORREU (parado)" : "NAO TERMINOU"), r.seconds, r.maxBones, r.maxBlasters);
            CHECK(!r.panicked, "ataque custom nao pode dar panic");
            CHECK(r.finished || r.dead, "ataque custom precisa terminar");
        }
        std::printf("\n%s (%d falhas)\n", failures == 0 ? "TUDO OK" : "FALHOU", failures);
        return failures == 0 ? 0 : 1;
    }
    testTimeline();

    std::printf("[ataques em %s]\n", dir.c_str());
    const char* names[] = {
        "sans_bluebone", "sans_bonegap1", "sans_bonegap1fast", "sans_bonegap2", "sans_boneslideh",
        "sans_boneslidev", "sans_bonestab1", "sans_bonestab2", "sans_bonestab3", "sans_final",
        "sans_multi1", "sans_multi2", "sans_multi3", "sans_platformblaster", "sans_platformblasterfast",
        "sans_platforms1", "sans_platforms2", "sans_platforms3", "sans_platforms4", "sans_platforms4hard",
        "sans_randomblaster1", "sans_randomblaster2", "sans_spare"};
    for (const char* n : names) {
        std::string csv = readFile(dir + "/" + n + ".csv");
        if (csv.empty()) {
            std::printf("%-26s ARQUIVO NÃO ENCONTRADO\n", n);
            ++failures;
            continue;
        }
        Result r = runAttack(csv, 0);
        std::printf("%-26s %s  %6.2fs  ossos<=%zu blasters<=%zu plataformas<=%zu  HP %.0f KR %.0f%s\n", n,
                    r.finished ? "ok " : (r.dead ? "MORREU" : "NAO TERMINOU"), r.seconds, r.maxBones,
                    r.maxBlasters, r.maxPlatforms, r.hpLeft, r.krLeft, r.dead ? " (parado: normal em ataque difícil)" : "");
        CHECK(!r.panicked, "não pode dar panic");
        CHECK(r.finished || r.dead, "ataque precisa terminar (EndAttack) ou matar o coração parado");
    }

    // Coração: a zona de combate segura o coração e o modo azul cai e pousa
    {
        std::printf("[coração]\n");
        Battle b;
        b.startAttack("0,CombatZoneResizeInstant,133,251,508,391\n0,HeartTeleport,320,300\n0,HeartMode,1\n9,EndAttack\n");
        Input in;
        for (int i = 0; i < 120; ++i) b.update(1.0 / 60.0, in);
        // chão da zona = 391 - 5 = 386; o coração tem 8 px de raio
        std::printf("  coração azul pousou em y=%.2f (esperado ~378)\n", b.heartY);
        CHECK(b.heartY > 376 && b.heartY < 379, "coração azul deve pousar no chão");
        in.up = true;  // segurar o pulo por ~0,5 s (soltar cedo corta o pulo em -30)
        double minY = b.heartY;
        for (int i = 0; i < 30; ++i) {
            b.update(1.0 / 60.0, in);
            minY = std::min(minY, b.heartY);
        }
        in.up = false;
        for (int i = 0; i < 90; ++i) {
            b.update(1.0 / 60.0, in);
            minY = std::min(minY, b.heartY);
        }
        std::printf("  pulo subiu até y=%.2f (altura %.1f px)\n", minY, 378 - minY);
        CHECK(378 - minY > 20 && 378 - minY < 80, "altura do pulo plausível");

        // modo vermelho: anda e é contido pelas bordas
        Battle r;
        r.startAttack("0,CombatZoneResizeInstant,133,251,508,391\n0,HeartTeleport,320,320\n0,HeartMode,0\n9,EndAttack\n");
        Input left;
        left.left = true;
        for (int i = 0; i < 300; ++i) r.update(1.0 / 60.0, left);
        std::printf("  coração vermelho parou em x=%.2f (parede em 146 = 133+5+8, passo de 1 px)\n", r.heartX);
        CHECK(r.heartX >= 145.9 && r.heartX <= 147.0, "borda esquerda segura o coração");
    }


    // Jogo completo: menu, ataques em sequência até a vitória
    {
        std::printf("[jogo completo]\n");
        Game g([&](const std::string& n) { return readFile(dir + "/" + n + ".csv"); });
        g.battle.maxHp = g.battle.hp = 100000;  // só testa o fluxo, não a esquiva
        Input in;
        int fights = 0, guard = 0;
        bool sawMenu = false;
        while (!g.finished && guard++ < 2000000) {
            Input k;
            if (g.state == Game::ST_ATTACK) {
                k.confirm = (guard / 7) % 2 == 0;  // avança as falas do Sans
            } else if (g.state == Game::ST_MENU) {
                sawMenu = true;
                k.confirm = (guard % 4) == 0;  // FIGHT
            } else if (g.state == Game::ST_LIST) {
                k.confirm = (guard % 4) == 0;
            } else if (g.state == Game::ST_INFO || g.state == Game::ST_WIN) {
                k.confirm = (guard % 6) == 0;
            } else if (g.state == Game::ST_TARGET) {
                k.confirm = (guard % 2) == 0;
            }
            int before = g.hitAttempts;
            g.update(1.0 / 60.0, k);
            if (g.hitAttempts != before) ++fights;
            g.sounds.clear();
        }
        std::printf("  terminou=%d  golpes=%d  hitAttempts=%d\n", g.finished, fights, g.hitAttempts);
        CHECK(sawMenu, "o menu de batalha precisa aparecer");
        CHECK(g.finished, "o jogo precisa chegar ao fim");
        CHECK(g.hitAttempts > 22, "precisa passar por 23 golpes ate o ataque final");
    }


    // Outros modos: Practice (24 ataques seguidos), Endless e Single
    {
        std::printf("[modos]\n");
        auto ld = [&](const std::string& n) { return readFile(dir + "/" + n + ".csv"); };
        Game p(ld, Game::MODE_PRACTICE);
        p.battle.maxHp = p.battle.hp = 100000;
        int guard = 0, ends = 0;
        size_t lastIdx = 0;
        while (!p.finished && guard++ < 3000000) {
            Input k;
            k.confirm = (guard / 7) % 2 == 0;
            p.update(1.0 / 60.0, k);
            p.sounds.clear();
            if (p.noticeT > 0.99) ++ends;
        }
        std::printf("  practice terminou=%d\n", p.finished);
        CHECK(p.finished, "practice precisa chegar ao fim");
        (void)lastIdx;
        Game e(ld, Game::MODE_ENDLESS, 1);
        e.battle.maxHp = e.battle.hp = 100000;
        for (int i = 0; i < 60 * 120; ++i) { Input k; k.confirm = (i / 7) % 2 == 0; e.update(1.0 / 60.0, k); e.sounds.clear(); }
        CHECK(!e.finished && e.state == Game::ST_ATTACK, "endless segue em ataques sem menu");
        Game sg(ld, Game::MODE_SINGLE, 0, "sans_bonegap1");
        sg.battle.maxHp = sg.battle.hp = 100000;
        Input none;
        for (int i = 0; i < 60 * 30; ++i) { sg.update(1.0 / 60.0, none); sg.sounds.clear(); }
        CHECK(!sg.finished, "single roda ate o jogador sair");
        Input x; x.cancel = true;
        sg.update(1.0 / 60.0, x);
        CHECK(sg.finished, "X sai do single attack");
    }

    std::printf("\n%s (%d falha%s)\n", failures ? "COM FALHAS" : "TUDO OK", failures, failures == 1 ? "" : "s");
    return failures ? 1 : 0;
}
