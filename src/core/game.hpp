// Game: fluxo completo do modo normal (menu FIGHT/ACT/ITEM/MERCY, ataques em sequência, vitória/derrota).
// Porta da event sheet "Battle" do projeto original de jcw87. Não depende de plataforma.
#pragma once

#include <functional>
#include <string>
#include <vector>

#include "battle.hpp"

namespace bts {

// Texto que aparece letra por letra (1 letra a cada 1/30 s) com som de "voz".
struct Typed {
    std::string full;
    size_t shown = 0;
    double acc = 0;
    bool active = false;
    bool done = false;
    std::string voice;
};

struct MenuItem {
    std::string text;
    double x = 0, y = 0;  // posição do texto
    int action = 0;
    int arg = 0;
    bool gray = false;   // item sem ação (cinza)
};

// Navegação dos menus do original: acha o item mais próximo exatamente na direção (dx,dy);
// se não houver, volta pelo item mais distante no sentido oposto.
int menuNavigate(const std::vector<MenuItem>& items, int sel, int dx, int dy);

class Game {
public:
    using Loader = std::function<std::string(const std::string& attackName)>;

    enum State {
        ST_ATTACK,   // um ataque está rodando
        ST_ZONE,     // caixa encolhendo/crescendo para o menu
        ST_MENU,     // FIGHT / ACT / ITEM / MERCY
        ST_LIST,     // lista de opções (* Sans, * Check, itens, * Spare)
        ST_INFO,     // texto interativo ("* SANS 1 ATK ...", "* Você comeu...")
        ST_TARGET,   // barra de acerto
        ST_DODGE,    // Sans desviando
        ST_WIN,      // fala final
        ST_DEAD      // alma partindo
    };

    enum Action {
        A_NONE, A_FIGHT, A_ACT, A_ITEM, A_MERCY, A_FIGHT_ENEMY, A_ACT_ENEMY, A_CHECK, A_USE_ITEM, A_SPARE
    };

    enum Mode { MODE_NORMAL = 0, MODE_ENDLESS = 1, MODE_SINGLE = 2, MODE_PRACTICE = 3 };

    // mode/arg: ENDLESS -> arg = fase (0 ou 1); SINGLE -> single = nome do ataque ("custom" = ataque do usuário)
    explicit Game(Loader loader, Mode mode = MODE_NORMAL, int arg = 0, const std::string& single = "");

    void update(double dt, const Input& in);

    Battle battle;
    State state = ST_ATTACK;
    bool finished = false;       // venceu ou perdeu: o front-end reinicia o jogo

    // --- estado do menu, para o desenho ---
    int buttonSel = 0;           // 0 FIGHT, 1 ACT, 2 ITEM, 3 MERCY
    bool buttonsVisible = false;
    std::vector<MenuItem> items; // itens da lista atual
    int itemSel = 0;
    int itemPage = 0;
    bool showPageLabel = false;
    Typed info;                  // texto do quadro (InfoText ou texto interativo)
    bool infoVisible = false;
    Typed speech;                // fala do Sans (balão)
    bool speechVisible = false;

    // --- alvo / golpe / desvio ---
    bool targetVisible = false;
    double targetOpacity = 100, targetW = 548;
    double barX = 33;            // TargetChoice
    bool barVisible = false;
    bool strikeVisible = false;
    double strikeTime = 0;       // segundos desde o início do golpe
    std::string missText;        // "MISS"
    double missX = 272, missY = 76;
    bool missVisible = false;
    bool missGray = false;

    // --- Sans (só desenho) ---
    double sansT = 0;            // relógio das animações
    double sansLegsY = 235;      // Y dos pés
    Mode mode = MODE_NORMAL;
    // aviso curto na tela (ex.: SUCCESS no Practice)
    std::string noticeText;
    double noticeT = 0;
    std::string currentAttack;   // nome do ataque em andamento
    int hitAttempts = 0;
    int nextAttack = 0;

    // --- morte ---
    int deathStage = 0;          // 0 coração, 1 partido, 2 cacos
    struct Shard { double x, y, vx, vy; };
    std::vector<Shard> shards;

    std::vector<int> playerItems;
    std::vector<SoundEvent> sounds;  // tudo que o front-end deve tocar (inclui os da Battle)

    static const char* itemName(int id);
    static const char* itemShort(int id);
    static int itemHeal(int id);

private:
    void startAttackNow();
    std::string pickAttack();
    void onEndAttack();
    void setInfoDefault();
    void beginTyped(Typed& t, const std::string& text, const std::string& voice);
    bool tickTyped(Typed& t, double dt, bool confirmEdge, bool cancelEdge, bool interactive);
    void emit(const std::string& name, bool music = false);
    void openMenu();
    void buildList(int action);
    void select(const MenuItem& it);
    void startTarget();
    void startDodge();
    void say(const std::string& text);
    void updateDeath(double dt);
    void updateSans(double dt);
    void layoutItems();

    Loader loader_;
    std::string singleName_;
    std::vector<std::string> practiceList_;
    size_t practiceIdx_ = 0;
    Input prev_;
    bool confirmEdge_ = false, cancelEdge_ = false;
    int listKind_ = 0;           // ação que abriu a lista
    int infoAction_ = 0;         // o que fazer quando o texto interativo termina
    int infoStep_ = 0;
    double stateT_ = 0;
    bool targetMoving_ = false;
    int barDir_ = 0;
    double dodgeT_ = 0;
    int dodgeState_ = 0;
    bool musicPlaying_ = false;
    bool prevBlack_ = false;
    bool deathStarted_ = false;
    bool winSpeech_ = false;
    int winStep_ = 0;
    double fadeT_ = 0;
};

}  // namespace bts
