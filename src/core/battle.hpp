// Battle: simulação da luta (coração, ossos, blasters, plataformas, zona de combate, HP/KR).
// Porta da lógica das event sheets "Battle" e "Timeline" do projeto original (Construct 2) de jcw87.
// Não depende de plataforma: o jogo (SDL2/Wii U) só desenha o estado e toca os sons da fila.
#pragma once

#include <functional>
#include <string>
#include <vector>

#include "timeline.hpp"

namespace bts {

constexpr double kLayoutW = 640.0;
constexpr double kLayoutH = 480.0;

struct Input {
    bool up = false, down = false, left = false, right = false;
    bool confirm = false;  // Z / Enter
    bool cancel = false;   // X / Shift: segurar deixa o coração mais lento
};

struct Rect {
    double l = 0, t = 0, r = 0, b = 0;
    double w() const { return r - l; }
    double h() const { return b - t; }
};

enum HeartMode { HEART_RED = 0, HEART_BLUE = 1, HEART_DEAD = -1 };

struct Bone {            // BoneH / BoneV (9-patch, origem no canto superior esquerdo)
    bool vertical = false;
    double x = 0, y = 0, w = 0, h = 0;
    int dir = 0;         // 0 = leste, cada +1 gira 90° no sentido horário
    double speed = 0;
    int color = 0;       // 0 branco, 1 azul (só machuca se mover), 2 laranja (só machuca se parar)
    int damage = 1, karma = 6;
    bool noClip = false;  // ossos do "boneslidev" (BoneHRepeat): passam por fora da caixa sem corte
};

struct Stab {            // BoneStabH / BoneStabV
    bool vertical = false;
    double x = 0, y = 0, w = 0, h = 0, destX = 0, destY = 0;
    int dir = 0;
    double distance = 0, stayTime = 0;
    bool reverse = false;
    int damage = 1, karma = 6;
};

struct StabWarn {
    int dir = 0;
    double distance = 0, warnTime = 0, stayTime = 0;
    Rect area;
};

struct Platform {
    double x = 0, y = 0, w = 0, h = 7;  // origem no canto superior esquerdo
    int dir = 0;
    double speed = 0;
    bool reverse = false;
    double dx() const;
    double dy() const;
};

struct Blaster {
    enum State { ENTER = 0, WAIT = 1, FIRE = 2, LEAVE = 3 };
    double x = 0, y = 0, w = 57, h = 44;
    double endX = 0, endY = 0, endAng = 0, ang = 90;
    double timer = 0;                // contagem usada em WAIT/FIRE
    int state = ENTER;
    double leaveSpeed = 0;
    // Feixe (GasterBlast1/2/3/Hit)
    bool beamVisible = false;
    double blastTime = 0, beamTimer = 0, baseSize = 0, sineSize = 0, opacity = 100;
    int hitDamage = 0, hitKarma = 0;
    bool hitVisible = false;
    bool fireAnim = false;
    bool dead = false;
    double scale() const { return h / 44.0 / 2.0; }
    double angle() const { return ang; }
};

struct SansState {       // só para o desenho; a luta não depende disso
    std::string animation, body, torso = "Default", head = "Default";
    int sweat = 0;
    double x = 320;
    bool repeat = false;
    std::string text;
};

struct SoundEvent {
    std::string name;
    double rate = 1.0;
    bool music = false;
};

class Battle {
public:
    Battle();

    // --- controle da luta ---
    void startAttack(const std::string& csvText);  // roda um ataque do começo (RunAttack/TLPlay)
    void update(double dt, const Input& in);
    bool attackRunning() const { return attackActive_; }
    bool attackFinished() const { return attackFinished_; }   // EndAttack foi chamado
    void clearFinished() { attackFinished_ = false; }

    // --- estado lido pelo desenho ---
    double hp = 92, maxHp = 92, kr = 0;
    double heartX = 320, heartY = 321;
    int heartMode = HEART_RED;
    double heartAngle = 90;
    bool heartVisible = false;
    bool heartEnabled = false;
    bool slamDamage = false;
    bool blackScreen = false;
    bool dead = false;
    double deathTimer = 0;
    double shakeX = 0, shakeY = 0;
    bool zoneVisible = true;
    Rect zone{33, 251, 608, 391};
    std::vector<Bone> bones;
    std::vector<Stab> stabs;
    std::vector<StabWarn> warns;
    std::vector<Platform> platforms;
    std::vector<Blaster> blasters;
    SansState sans;
    // Fala do Sans (função SansText): pausa a timeline até o jogador confirmar.
    bool speechActive = false;
    std::string speechText, speechEnd;
    void endSpeech();
    void setZoneTarget(double l, double t, double r, double b);
    bool zoneAtTarget() const;
    std::string panicMessage;
    double panicTimeout = 0;

    // Sons e músicas pedidos neste quadro (o jogo esvazia depois de tocar).
    std::vector<SoundEvent> sounds;

    Timeline timeline;
    double heartVX = 0, heartVY = 0;

private:
    void callFunction(const std::string& name, const Args& a);
    void panic(const std::string& msg);

    // funções de ataque
    void fnBoneH(const Args& a);
    void fnBoneV(const Args& a);
    void fnBoneRepeat(const Args& a, bool vertical);
    void fnSineBones(const Args& a);
    void fnBoneStab(const Args& a);
    void fnGasterBlaster(const Args& a);
    void fnPlatform(const Args& a);
    void fnPlatformRepeat(const Args& a);
    void fnHeartMode(int mode);
    void fnSansSlam(const Args& a);
    void fnCombatZoneResize(const Args& a);
    void fnEndAttack();
    void resetVars();

    // simulação
    void updatePlatforms(double dt);
    void updateBones(double dt);
    void updateStabs(double dt);
    void updateBlasters(double dt);
    void updateZone(double dt);
    void updateHeart(double dt, const Input& in);
    void updateDamage(double dt);
    void updateKr(double dt);
    void tryStepHeart(double dt);
    bool heartCheckSolid(double ox, double oy) const;
    void damagePlayer(double dmg, double karma);
    void shake(int intensity);
    void playSound(const std::string& name, double rate = 1.0);
    void killHeart();
    void zoneTick(double dt);

    bool attackActive_ = false;
    bool attackFinished_ = false;
    double heartSpeed_ = 150;
    double maxFallSpeed_ = 750;
    double resizeSpeed_ = 480;
    std::string endResize_;
    double zoneTargetL_ = 33, zoneTargetT_ = 251, zoneTargetR_ = 608, zoneTargetB_ = 391;
    double time_ = 0;
    double lastDamageTime_ = -1000;
    double krT_ = 0;
    bool slammed_ = false;
    Input last_, cur_;
    double shakeTimer_ = 0;
    int shakeIntensity_ = 0;
    bool heartMovingFlag_ = false;
};

}  // namespace bts
