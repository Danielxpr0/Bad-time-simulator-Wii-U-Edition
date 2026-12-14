#include "game.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace bts {

namespace {
const double kPi = 3.14159265358979323846;
double rad(double d) { return d * kPi / 180.0; }

struct ItemDef { const char* name; const char* shortName; int heal; };
const ItemDef kItems[] = {
    {"Butterscotch Pie", "Pie", 99},
    {"Instant Noodles", "I.Noodles", 90},
    {"Face Steak", "Steak", 60},
    {"Legendary Hero", "L. Hero", 40},
};

const char* kPhase1[] = {"sans_intro", "sans_bonegap1", "sans_bluebone", "sans_bonegap2", "sans_platforms1",
                         "sans_platforms2", "sans_platforms3", "sans_platforms4", "sans_platformblaster",
                         "sans_platforms4hard", "sans_bonegap1fast", "sans_boneslideh", "sans_bonegap2",
                         "sans_platformblasterfast"};
const char* kPhase1Loop[] = {"sans_bonegap1fast", "sans_bonegap2", "sans_boneslideh", "sans_platformblasterfast"};
const char* kPhase2[] = {"sans_multi1", "sans_randomblaster1", "sans_multi2", "sans_bonestab1", "sans_bonestab2",
                         "sans_randomblaster2", "sans_boneslidev", "sans_multi3", "sans_bonestab3"};
const char* kPhase2Loop[] = {"sans_bonestab3", "sans_multi3", "sans_randomblaster2"};
}  // namespace

const char* Game::itemName(int id) { return (id >= 0 && id < 4) ? kItems[id].name : "?"; }
const char* Game::itemShort(int id) { return (id >= 0 && id < 4) ? kItems[id].shortName : "?"; }
int Game::itemHeal(int id) { return (id >= 0 && id < 4) ? kItems[id].heal : 0; }

int menuNavigate(const std::vector<MenuItem>& items, int sel, int dx, int dy) {
    if (sel < 0 || sel >= (int)items.size() || (dx == 0 && dy == 0)) return sel;
    const MenuItem& cur = items[sel];
    int best = -1;
    double bestD = 1e9;
    for (int i = 0; i < (int)items.size(); ++i) {
        if (i == sel) continue;
        double vx = items[i].x - cur.x, vy = items[i].y - cur.y;
        double dot = vx * dx + vy * dy, cross = vx * dy - vy * dx;
        if (std::fabs(cross) < 1 && dot > 0 && dot < bestD) { bestD = dot; best = i; }
    }
    if (best >= 0) return best;
    double far = -1;
    for (int i = 0; i < (int)items.size(); ++i) {
        if (i == sel) continue;
        double vx = items[i].x - cur.x, vy = items[i].y - cur.y;
        double dot = -(vx * dx + vy * dy), cross = vx * dy - vy * dx;
        if (std::fabs(cross) < 1 && dot > far) { far = dot; best = i; }
    }
    return best >= 0 ? best : sel;
}

Game::Game(Loader loader, Mode m, int arg, const std::string& single) : mode(m), loader_(std::move(loader)) {
    playerItems = {0, 1, 2, 3, 3, 3, 3, 3};
    battle.heartVisible = false;
    singleName_ = single;
    if (mode == MODE_ENDLESS && arg == 1) hitAttempts = 15;
    if (mode == MODE_PRACTICE) {
        for (const char* n : kPhase1) practiceList_.push_back(n);
        for (const char* n : kPhase2) practiceList_.push_back(n);
        practiceList_.push_back("sans_final");
    }
    if (mode != MODE_NORMAL) {  // fora do modo normal a música já começa com a luta
        emit("mus_zz_megalovania", true);
        musicPlaying_ = true;
        battle.sans.animation = "Idle";
    }
    startAttackNow();
}

void Game::emit(const std::string& name, bool music) {
    SoundEvent e;
    e.name = name;
    e.music = music;
    sounds.push_back(e);
}

void Game::beginTyped(Typed& t, const std::string& text, const std::string& voice) {
    t.full = text;
    t.shown = 0;
    t.acc = 0;
    t.active = true;
    t.done = text.empty();
    t.voice = voice;
}

// Avança o texto. Retorna true quando um texto interativo termina e o jogador confirma.
bool Game::tickTyped(Typed& t, double dt, bool confirmEdge, bool cancelEdge, bool interactive) {
    if (!t.active) return false;
    if (!t.done) {
        if (interactive && cancelEdge) {
            t.shown = t.full.size();
            t.done = true;
            return false;
        }
        t.acc += dt;
        while (t.acc >= 1.0 / 30.0 && !t.done) {
            t.acc -= 1.0 / 30.0;
            if (t.shown < t.full.size()) {
                char c = t.full[t.shown++];
                if (c != ' ' && c != '\n') emit(t.voice);
            }
            if (t.shown >= t.full.size()) t.done = true;
        }
        return false;
    }
    if (interactive && confirmEdge) return true;
    return false;
}

std::string Game::pickAttack() {
    auto choose = [](const char** a, int n) { return std::string(a[std::rand() % n]); };
    if (hitAttempts > 22) return "sans_final";
    if (hitAttempts == 13) {
        battle.sans.sweat = 2;
        nextAttack = 0;
        emit("__music_pause");
        return "sans_spare";
    }
    if (hitAttempts < 13) {
        if (nextAttack < 14) return kPhase1[nextAttack++];
        return choose(kPhase1Loop, 4);
    }
    if (nextAttack < 9) return kPhase2[nextAttack++];
    return choose(kPhase2Loop, 3);
}

void Game::startAttackNow() {
    state = ST_ATTACK;
    buttonsVisible = false;
    infoVisible = false;
    info.active = false;
    items.clear();
    barVisible = false;
    targetVisible = false;
    missVisible = false;
    strikeVisible = false;
    std::string name;
    if (mode == MODE_SINGLE) name = singleName_;
    else if (mode == MODE_PRACTICE) {
        name = practiceList_[std::min(practiceIdx_, practiceList_.size() - 1)];
        battle.hp = battle.maxHp;
        battle.kr = 0;
    } else name = pickAttack();
    currentAttack = name;
    if (mode == MODE_NORMAL) battle.sans.animation.clear();
    battle.heartVisible = true;
    battle.startAttack(loader_(name));
}

void Game::setInfoDefault() {
    std::string t = "* You felt your sins crawling\n  on your back.";
    if (battle.kr >= 20) t = "* KARMA coursing through your\n  veins.";
    else if (battle.kr >= 10) t = "* You felt your sins weighing\n  on your neck.";
    if (hitAttempts < 13 && nextAttack == 1) {
        t = "* You feel like you're going to\n  have a bad time.";
        if (!musicPlaying_) {
            emit("mus_zz_megalovania", true);
            musicPlaying_ = true;
        }
    } else if (hitAttempts == 13) t = "* Sans is taking a break.";
    else if (hitAttempts == 15) t = "* The REAL battle finally begins.";
    else if (hitAttempts == 19) t = "* Reading this doesn't seem\n  like the best use of time.";
    else if (hitAttempts == 20) t = "* Sans is starting to look\n  really tired.";
    else if (hitAttempts == 21) t = "* Sans is preparing something.";
    else if (hitAttempts == 22) t = "* Sans is getting ready to\n  use his special attack.";
    beginTyped(info, t, "BattleText");
}

void Game::say(const std::string& text) {
    beginTyped(speech, text, "SansSpeak");
    speechVisible = true;
}

void Game::onEndAttack() {
    battle.clearFinished();
    battle.sans.animation = "Idle";
    battle.sans.head = "Default";
    battle.sans.torso = "Default";
    battle.sans.body.clear();
    if (hitAttempts == 13 && mode == MODE_NORMAL) emit("__music_pause");
    else emit("__music_resume");
    prevBlack_ = false;

    if (mode != MODE_NORMAL) {
        // sem menu: o próximo ataque começa direto
        if (mode == MODE_PRACTICE) {
            ++practiceIdx_;
            noticeText = "SUCCESS";
            noticeT = 1;
            if (practiceIdx_ >= practiceList_.size()) {
                finished = true;
                return;
            }
        }
        startAttackNow();
        return;
    }

    if (hitAttempts > 22) {
        // Sans cansado: fala final e volta para o menu principal.
        state = ST_WIN;
        winStep_ = 0;
        battle.sans.animation = "Tired";
        battle.sans.head = "Tired2";
        emit("__stop_all");
        musicPlaying_ = false;
        say("huff... puff...");
        return;
    }
    battle.heartVisible = true;
    battle.heartEnabled = false;
    battle.setZoneTarget(33, 251, 608, 391);
    state = ST_ZONE;
}

void Game::openMenu() {
    state = ST_MENU;
    buttonsVisible = true;
    items.clear();
    infoVisible = true;
    showPageLabel = false;
    setInfoDefault();
}

void Game::layoutItems() {
    for (auto& it : items) {
        if (listKind_ == A_ITEM) {
            int local = it.arg % 4;
            it.x = 64 + (local % 2) * 256;
            it.y = 272 + (local / 2) * 32;
        }
    }
}

void Game::buildList(int action) {
    listKind_ = action;
    items.clear();
    itemSel = 0;
    itemPage = 0;
    showPageLabel = false;
    infoVisible = false;
    info.active = false;
    state = ST_LIST;
    auto one = [&](const char* text, int act, int arg = 0) {
        MenuItem m;
        m.text = text;
        m.x = 64;
        m.y = 272;
        m.action = act;
        m.arg = arg;
        items.push_back(m);
    };
    switch (action) {
        case A_FIGHT: one("* Sans", A_FIGHT_ENEMY); break;
        case A_ACT: one("* Sans", A_ACT_ENEMY); break;
        case A_ACT_ENEMY: one("* Check", A_CHECK); break;
        case A_MERCY: one("* Spare", A_SPARE); break;
        case A_ITEM:
            for (size_t i = 0; i < playerItems.size(); ++i) {
                MenuItem m;
                m.text = std::string("* ") + itemShort(playerItems[i]);
                m.action = A_USE_ITEM;
                m.arg = (int)i;
                items.push_back(m);
            }
            layoutItems();
            showPageLabel = playerItems.size() > 4;
            break;
    }
    if (items.empty()) openMenu();
}

void Game::startTarget() {
    state = ST_TARGET;
    items.clear();
    targetVisible = true;
    targetOpacity = 100;
    targetW = 548;
    barVisible = true;
    battle.heartVisible = false;
    if (std::rand() & 1) {
        barX = 33;
        barDir_ = 0;
    } else {
        barX = 608;
        barDir_ = 2;
    }
    missVisible = false;
}

void Game::startDodge() {
    state = ST_DODGE;
    dodgeT_ = 0;
    dodgeState_ = 1;
    strikeVisible = true;
    strikeTime = 0;
    emit("PlayerFight");
    missVisible = false;
    battle.sans.animation.clear();
}

void Game::select(const MenuItem& it) {
    emit("MenuSelect");
    switch (it.action) {
        case A_FIGHT_ENEMY: startTarget(); break;
        case A_ACT_ENEMY: buildList(A_ACT_ENEMY); break;
        case A_CHECK:
            items.clear();
            state = ST_INFO;
            infoVisible = true;
            infoAction_ = 1;
            infoStep_ = 0;
            beginTyped(info, "* SANS 1 ATK 1 DEF\n* The easiest enemy.\n* Can only deal 1 damage.", "BattleText");
            break;
        case A_USE_ITEM: {
            int idx = it.arg;
            if (idx < 0 || idx >= (int)playerItems.size()) break;
            int id = playerItems[idx];
            battle.hp = std::min(battle.maxHp, battle.hp + itemHeal(id));
            emit("PlayerHeal");
            playerItems.erase(playerItems.begin() + idx);
            items.clear();
            showPageLabel = false;
            state = ST_INFO;
            infoVisible = true;
            infoAction_ = 2;
            beginTyped(info, std::string("* You eat the ") + itemName(id) + ".\n* You recovered " +
                                 std::to_string(itemHeal(id)) + " HP!",
                       "BattleText");
            break;
        }
        case A_SPARE: startAttackNow(); break;
    }
}

void Game::updateSans(double dt) { sansT += dt; }

void Game::updateDeath(double dt) {
    (void)dt;
    double t = battle.deathTimer;
    if (deathStage == 0 && t >= 20.0 / 30.0) {
        deathStage = 1;
        emit("HeartSplit");
    }
    if (deathStage == 1 && t >= 20.0 / 30.0 + 40.0 / 30.0) {
        deathStage = 2;
        emit("HeartShatter");
        shards.clear();
        for (int i = 0; i < 6; ++i) {
            double a = rad(std::rand() % 360);
            shards.push_back({battle.heartX, battle.heartY, std::cos(a) * 180, std::sin(a) * 180});
        }
    }
    if (deathStage == 2) {
        for (auto& s : shards) {
            s.vy += 300 * dt;
            s.x += s.vx * dt;
            s.y += s.vy * dt;
        }
        if (t >= 20.0 / 30.0 + 40.0 / 30.0 + 2.0) finished = true;
    }
}

void Game::update(double dt, const Input& in) {
    confirmEdge_ = in.confirm && !prev_.confirm;
    cancelEdge_ = in.cancel && !prev_.cancel;
    Input pressed;
    pressed.up = in.up && !prev_.up;
    pressed.down = in.down && !prev_.down;
    pressed.left = in.left && !prev_.left;
    pressed.right = in.right && !prev_.right;
    prev_ = in;
    stateT_ += dt;
    updateSans(dt);
    if (noticeT > 0) noticeT -= dt;
    if (mode == MODE_SINGLE && cancelEdge_ && !battle.dead) {  // PRESS 'X' TO QUIT
        emit("__stop_all");
        finished = true;
        return;
    }

    bool inAttack = state == ST_ATTACK;
    battle.update(dt, inAttack ? in : Input());

    // sons e músicas da luta
    for (auto& s : battle.sounds) sounds.push_back(s);
    battle.sounds.clear();

    if (battle.dead) {
        if (state != ST_DEAD) {
            state = ST_DEAD;
            deathStage = 0;
            shards.clear();
            buttonsVisible = infoVisible = speechVisible = false;
            targetVisible = barVisible = strikeVisible = missVisible = false;
            items.clear();
            musicPlaying_ = false;
        }
        updateDeath(dt);
        return;
    }

    // música pausa durante a tela preta
    if (battle.blackScreen != prevBlack_) {
        prevBlack_ = battle.blackScreen;
        if (battle.blackScreen) emit("__music_pause");
        else if (hitAttempts != 13) emit("__music_resume");
    }

    // fala do Sans (SansText)
    if (battle.speechActive) {
        if (!speechVisible) say(battle.speechText);
        if (tickTyped(speech, dt, confirmEdge_, cancelEdge_, true)) {
            speechVisible = false;
            speech.active = false;
            battle.endSpeech();
        }
    }

    switch (state) {
        case ST_ATTACK:
            if (battle.attackFinished()) onEndAttack();
            break;

        case ST_ZONE:
            if (battle.zoneAtTarget()) openMenu();
            break;

        case ST_MENU: {
            tickTyped(info, dt, false, false, false);
            battle.heartVisible = true;
            int old = buttonSel;
            if (pressed.right) buttonSel = (buttonSel + 1) % 4;
            if (pressed.left) buttonSel = (buttonSel + 3) % 4;
            if (old != buttonSel) emit("MenuCursor");
            static const double bx[4] = {32, 184, 344, 496};
            battle.heartX = bx[buttonSel] + 16;
            battle.heartY = 432 + 21;
            if (confirmEdge_) {
                emit("MenuSelect");
                static const int acts[4] = {A_FIGHT, A_ACT, A_ITEM, A_MERCY};
                buildList(acts[buttonSel]);
            }
            break;
        }

        case ST_LIST: {
            // visíveis (na página atual)
            std::vector<int> vis;
            for (size_t i = 0; i < items.size(); ++i)
                if (listKind_ != A_ITEM || items[i].arg / 4 == itemPage) vis.push_back((int)i);
            if (vis.empty()) { openMenu(); break; }
            if (std::find(vis.begin(), vis.end(), itemSel) == vis.end()) itemSel = vis[0];

            int dx = (pressed.right ? 1 : 0) - (pressed.left ? 1 : 0);
            int dy = (pressed.down ? 1 : 0) - (pressed.up ? 1 : 0);
            if (dx != 0 || dy != 0) {
                const MenuItem& cur = items[itemSel];
                int best = -1;
                double bestD = 1e9;
                for (int i : vis) {
                    if (i == itemSel) continue;
                    double vx = items[i].x - cur.x, vy = items[i].y - cur.y;
                    double dot = vx * dx + vy * dy;
                    double cross = vx * dy - vy * dx;
                    if (std::fabs(cross) < 1 && dot > 0 && dot < bestD) { bestD = dot; best = i; }
                }
                bool moved = false;
                int pages = ((int)playerItems.size() + 3) / 4;
                if (best >= 0) { itemSel = best; moved = true; }
                else if (listKind_ == A_ITEM && dx > 0 && itemPage + 1 < pages) {
                    itemPage++;
                    for (size_t i = 0; i < items.size(); ++i)
                        if (items[i].arg / 4 == itemPage) { itemSel = (int)i; break; }
                    moved = true;
                } else if (listKind_ == A_ITEM && dx < 0 && itemPage > 0) {
                    itemPage--;
                    for (size_t i = 0; i < items.size(); ++i)
                        if (items[i].arg / 4 == itemPage) itemSel = (int)i;
                    moved = true;
                } else {
                    // volta pela ponta oposta
                    double far = -1;
                    int fi = -1;
                    for (int i : vis) {
                        if (i == itemSel) continue;
                        double vx = items[i].x - cur.x, vy = items[i].y - cur.y;
                        double dot = -(vx * dx + vy * dy);
                        double cross = vx * dy - vy * dx;
                        if (std::fabs(cross) < 1 && dot > far) { far = dot; fi = i; }
                    }
                    if (fi >= 0) { itemSel = fi; moved = true; }
                }
                if (moved) emit("MenuCursor");
            }
            const MenuItem& cur = items[itemSel];
            battle.heartX = cur.x + 16;
            battle.heartY = cur.y + 16;
            if (confirmEdge_) select(cur);
            else if (cancelEdge_) {
                emit("MenuSelect");
                if (listKind_ == A_ACT_ENEMY) buildList(A_ACT);
                else openMenu();
            }
            break;
        }

        case ST_INFO:
            battle.heartVisible = false;
            if (tickTyped(info, dt, confirmEdge_, cancelEdge_, true)) {
                if (infoAction_ == 1 && infoStep_ == 0 && hitAttempts > 0) {
                    infoStep_ = 1;
                    beginTyped(info, "* Can't keep dodging forever.\n* Keep attacking.", "BattleText");
                } else {
                    infoVisible = false;
                    info.active = false;
                    startAttackNow();
                }
            }
            break;

        case ST_TARGET: {
            battle.heartVisible = false;
            double v = 360 * dt;
            barX += (barDir_ == 0 ? v : -v);
            bool miss = barDir_ == 0 ? barX > 608 : barX < 33;
            if (miss) {
                barVisible = false;
                missText = "MISS";
                missX = 272;
                missY = 76;
                missGray = true;
                missVisible = true;
                state = ST_DODGE;
                dodgeState_ = 10;  // erro: só mostra MISS por 1 s
                dodgeT_ = 0;
            } else if (confirmEdge_) {
                startDodge();
            }
            break;
        }

        case ST_DODGE: {
            dodgeT_ += dt;
            if (targetVisible) {
                targetW -= dt * 960;
                targetOpacity -= dt * 240;
                if (targetW <= 0 || targetOpacity <= 0) targetVisible = false;
            }
            if (strikeVisible) {
                strikeTime += dt;
                if (strikeTime > 0.6) strikeVisible = false;
            }
            if (dodgeState_ == 10) {
                if (dodgeT_ >= 1.0) {
                    missVisible = false;
                    targetVisible = false;
                    startAttackNow();
                }
                break;
            }
            if (dodgeState_ == 1) {
                battle.sans.x = 320 - std::sin(rad(dodgeT_ * 225)) * 100;
                if (dodgeT_ >= 0.4) {
                    battle.sans.x = 220;
                    dodgeState_ = 2;
                }
            }
            if (dodgeState_ == 2) {
                if (dodgeT_ >= 0.6 && !missVisible && dodgeT_ < 1.1 + 1.0) {
                    missText = "MISS";
                    missX = 272;
                    missY = 50;
                    missGray = false;
                    missVisible = true;
                }
                if (dodgeT_ >= 1.1) {
                    dodgeState_ = 3;
                }
            }
            if (dodgeState_ == 3) {
                double t = dodgeT_ - 1.1;
                battle.sans.x = 320 - std::cos(rad(t * 225)) * 100;
                if (t >= 0.4) {
                    battle.sans.x = 320;
                    hitAttempts++;
                    missVisible = false;
                    targetVisible = false;
                    startAttackNow();
                }
            }
            if (missVisible && dodgeT_ >= 0.6 + 1.5) missVisible = false;
            break;
        }

        case ST_WIN:
            if (!battle.speechActive && !speechVisible) {
                // fala própria (não vem do CSV)
            }
            if (tickTyped(speech, dt, confirmEdge_, cancelEdge_, true)) {
                if (winStep_ == 0) {
                    winStep_ = 1;
                    say("alright, i guess\nyou win.");
                } else {
                    speechVisible = false;
                    finished = true;
                }
            }
            break;

        case ST_DEAD: break;
    }
}

}  // namespace bts
