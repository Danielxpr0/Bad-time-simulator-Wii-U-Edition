#include "battle.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace bts {

namespace {
const double kPi = 3.14159265358979323846;
const double kRad = kPi / 180.0;

// Vetor unitário exato para as 4 direções (0 = leste, 1 = sul, 2 = oeste, 3 = norte).
void dirVec(int dir, double& dx, double& dy) {
    switch (((dir % 4) + 4) % 4) {
        case 0: dx = 1; dy = 0; break;
        case 1: dx = 0; dy = 1; break;
        case 2: dx = -1; dy = 0; break;
        default: dx = 0; dy = -1; break;
    }
}

bool overlap(const Rect& a, const Rect& b) {
    return a.l < b.r && a.r > b.l && a.t < b.b && a.b > b.t;
}

bool pointIn(const Rect& r, double x, double y) {
    return x >= r.l && x <= r.r && y >= r.t && y <= r.b;
}

double angleTo(double x1, double y1, double x2, double y2) {
    double a = std::atan2(y2 - y1, x2 - x1) / kRad;
    if (a < 0) a += 360.0;
    return a;
}

bool withinAngle(double a1, double within, double a2) {
    double d = std::fmod(std::fabs(a1 - a2), 360.0);
    if (d > 180.0) d = 360.0 - d;
    return d <= within;
}

int dirIndexFromAngle(double angleDeg) {
    long v = std::lround(angleDeg / 90.0);
    return static_cast<int>(((v % 4) + 4) % 4);
}

Args makeArgs(std::initializer_list<double> values) {
    Args a;
    for (double v : values) a.push_back(numToString(v));
    return a;
}

std::string argAt(const Args& a, size_t i) { return i < a.size() ? a[i] : std::string(); }
double numAt(const Args& a, size_t i) { return toNumber(argAt(a, i)); }
int intAt(const Args& a, size_t i) { return toInt(argAt(a, i)); }

// Posição inicial/aproximada de onde o feixe do blaster sai, em relação ao centro do blaster.
const double kBeamOffset = 70.0;
}  // namespace

double Platform::dx() const {
    double vx, vy;
    dirVec(dir, vx, vy);
    return vx * speed;
}
double Platform::dy() const {
    double vx, vy;
    dirVec(dir, vx, vy);
    return vy * speed;
}

Battle::Battle() {}

void Battle::playSound(const std::string& name, double rate) {
    SoundEvent e;
    e.name = name;
    e.rate = rate;
    sounds.push_back(e);
}

void Battle::panic(const std::string& msg) {
    panicMessage = msg;
    panicTimeout = 3.0;
    fnEndAttack();
}

void Battle::shake(int intensity) {
    shakeIntensity_ = intensity;
    shakeTimer_ = 0;
}

// ---------------------------------------------------------------------------------------------
// Controle de ataque
// ---------------------------------------------------------------------------------------------

void Battle::resetVars() {
    resizeSpeed_ = 480;
    fnHeartMode(heartMode == HEART_BLUE ? HEART_BLUE : HEART_RED);
    maxFallSpeed_ = 750;
    slamDamage = false;
    sans.x = 320;
}

void Battle::startAttack(const std::string& csvText) {
    heartEnabled = true;
    heartVX = heartVY = 0;
    platforms.clear();
    resetVars();
    attackActive_ = true;
    attackFinished_ = false;
    timeline.play(csvText);
}

void Battle::fnEndAttack() {
    platforms.clear();   // plataformas somem na hora quando a rodada acaba
    bones.clear();
    stabs.clear();
    warns.clear();
    heartVisible = true;
    heartEnabled = false;
    resetVars();
    blackScreen = false;
    attackActive_ = false;
    attackFinished_ = true;
}

void Battle::callFunction(const std::string& name, const Args& a) {
    if (name == "TLPause") { timeline.pause(); return; }
    if (name == "TLResume") { timeline.resume(); return; }
    if (name == "TLStop") { timeline.stop(); return; }
    if (name == "EndAttack") { fnEndAttack(); return; }

    if (name == "BlackScreen") {
        if (intAt(a, 0) == 1) {
            blackScreen = true;
            zoneVisible = false;
            platforms.clear();   // o teletransporte do Sans reinicia a arena: plataformas antigas somem
            bones.clear();
            stabs.clear();
            warns.clear();
        } else {
            blackScreen = false;
            zoneVisible = true;
        }
        return;
    }
    if (name == "Sound") {
        std::string rate = argAt(a, 1);
        playSound(argAt(a, 0), rate.empty() ? 1.0 : toNumber(rate));
        return;
    }
    if (name == "Music") {
        SoundEvent e;
        e.name = argAt(a, 0);
        e.music = true;
        sounds.push_back(e);
        return;
    }

    // --- ossos ---
    if (name == "BoneH") { fnBoneH(a); return; }
    if (name == "BoneV") { fnBoneV(a); return; }
    if (name == "BoneHRepeat") { fnBoneRepeat(a, false); return; }
    if (name == "BoneVRepeat") { fnBoneRepeat(a, true); return; }
    if (name == "SineBones") { fnSineBones(a); return; }
    if (name == "BoneStab") { fnBoneStab(a); return; }

    // --- blasters e plataformas ---
    if (name == "GasterBlaster") { fnGasterBlaster(a); return; }
    if (name == "Platform") { fnPlatform(a); return; }
    if (name == "PlatformRepeat") { fnPlatformRepeat(a); return; }

    // --- coração ---
    if (name == "HeartMode") { fnHeartMode(intAt(a, 0)); return; }
    if (name == "HeartTeleport") {
        heartX = intAt(a, 0);
        heartY = intAt(a, 1);
        heartVisible = true;
        return;
    }
    if (name == "HeartMaxFallSpeed") { maxFallSpeed_ = intAt(a, 0); return; }
    if (name == "SansSlam") { fnSansSlam(a); return; }
    if (name == "SansSlamDamage") { slamDamage = intAt(a, 0) != 0; return; }
    if (name == "GetHeartPos") {
        timeline.setVar(argAt(a, 0), heartX);
        timeline.setVar(argAt(a, 1), heartY);
        return;
    }

    // --- zona de combate ---
    if (name == "CombatZoneSpeed") { resizeSpeed_ = intAt(a, 0); return; }
    if (name == "CombatZoneResize") { fnCombatZoneResize(a); return; }
    if (name == "CombatZoneResizeInstant" || name == "CombatZoneResizeAuto") {
        zoneTargetL_ = numAt(a, 0);
        zoneTargetT_ = numAt(a, 1);
        zoneTargetR_ = numAt(a, 2);
        zoneTargetB_ = numAt(a, 3);
        zone = Rect{zoneTargetL_, zoneTargetT_, zoneTargetR_, zoneTargetB_};
        zoneVisible = true;
        zoneTick(0);
        return;
    }

    // --- Sans (só estado de desenho) ---
    if (name == "SansAnimation") { sans.animation = argAt(a, 0); sans.body.clear(); return; }
    if (name == "SansBody") { sans.animation.clear(); sans.body = argAt(a, 0); return; }
    if (name == "SansTorso") { sans.torso = argAt(a, 0); sans.body.clear(); return; }
    if (name == "SansHead") { sans.head = argAt(a, 0); return; }
    if (name == "SansSweat") { sans.sweat = intAt(a, 0); return; }
    if (name == "SansX") { sans.x = numAt(a, 0); return; }
    if (name == "SansRepeat") { sans.repeat = true; return; }
    if (name == "SansEndRepeat") { sans.repeat = false; return; }
    if (name == "SansText") {
        speechText = argAt(a, 0);
        speechEnd = argAt(a, 1);
        speechActive = true;
        timeline.pause();
        return;
    }
    if (name == "SansShake") { shake(intAt(a, 0)); return; }

    // Função desconhecida: o Construct ignora em silêncio.
}

// ---------------------------------------------------------------------------------------------
// Criação de ataques
// ---------------------------------------------------------------------------------------------

void Battle::fnBoneH(const Args& a) {
    Bone b;
    b.vertical = false;
    b.x = intAt(a, 0);
    b.y = intAt(a, 1);
    b.w = intAt(a, 2);
    b.h = 10;
    b.dir = intAt(a, 3);
    b.speed = intAt(a, 4);
    b.color = intAt(a, 5);
    bones.push_back(b);
}

void Battle::fnBoneV(const Args& a) {
    Bone b;
    b.vertical = true;
    b.x = intAt(a, 0);
    b.y = intAt(a, 1);
    b.w = 10;
    b.h = intAt(a, 2);
    b.dir = intAt(a, 3);
    b.speed = intAt(a, 4);
    b.color = intAt(a, 5);
    bones.push_back(b);
}

void Battle::fnBoneRepeat(const Args& a, bool vertical) {
    double startX = numAt(a, 0), startY = numAt(a, 1), size = numAt(a, 2);
    int dir = static_cast<int>(numAt(a, 3));
    double speed = numAt(a, 4);
    int count = intAt(a, 5);
    int spacing = intAt(a, 6);
    double dx, dy;
    dirVec(dir, dx, dy);
    for (int i = 0; i < count; ++i) {
        double x = startX - dx * spacing * i;
        double y = startY - dy * spacing * i;
        Args args = makeArgs({x, y, size, static_cast<double>(dir), speed});
        if (vertical) fnBoneV(args);
        else {
            fnBoneH(args);
            bones.back().noClip = true;  // BoneHRepeat = ossos do boneslidev
        }
    }
}

void Battle::fnSineBones(const Args& a) {
    int count = intAt(a, 0);
    int spacing = intAt(a, 1);
    int speed = intAt(a, 2);
    int height = intAt(a, 3);
    for (int i = 0; i < count; ++i) {
        double x = 0;
        int dir = 0;
        if (spacing > 0) { x = zone.r + spacing * i; dir = 2; }
        if (spacing < 0) { x = zone.l + spacing * i; dir = 0; }
        double sine = std::floor(std::sin(i / 3.0) * 28);
        double y = zone.t + 6;
        fnBoneV(makeArgs({x, y, height + sine, static_cast<double>(dir), static_cast<double>(speed)}));
        y = zone.t + 6 + height + sine + 39;
        fnBoneV(makeArgs({x, y, zone.b - 5 - y, static_cast<double>(dir), static_cast<double>(speed)}));
    }
}

void Battle::fnBoneStab(const Args& a) {
    double d = numAt(a, 0);
    if (!(d >= 0 && d <= 3)) return;
    StabWarn w;
    w.dir = intAt(a, 0);
    w.distance = intAt(a, 1);
    w.warnTime = numAt(a, 2);
    w.stayTime = numAt(a, 3);
    playSound("Warning");
    switch (w.dir) {
        case 0:
            w.area.l = zone.r - (w.distance - 3) - 8;
            w.area.t = zone.t + 8;
            w.area.r = w.area.l + (w.distance - 3);
            w.area.b = w.area.t + (zone.h() - 16);
            break;
        case 1:
            w.area.l = zone.l + 8;
            w.area.r = w.area.l + (zone.w() - 16);
            w.area.b = zone.b - 8;
            w.area.t = w.area.b - (w.distance - 3);
            break;
        case 2:
            w.area.l = zone.l + 8;
            w.area.t = zone.t + 8;
            w.area.r = w.area.l + (w.distance - 3);
            w.area.b = w.area.t + (zone.h() - 16);
            break;
        default:
            w.area.l = zone.l + 8;
            w.area.t = zone.t + 8;
            w.area.r = w.area.l + (zone.w() - 16);
            w.area.b = w.area.t + (w.distance - 3);
            break;
    }
    warns.push_back(w);
}

void Battle::fnGasterBlaster(const Args& a) {
    Blaster b;
    int size = intAt(a, 0);
    b.x = intAt(a, 1);
    b.y = intAt(a, 2);
    b.endX = intAt(a, 3);
    b.endY = intAt(a, 4);
    b.endAng = intAt(a, 5);
    b.timer = numAt(a, 6);
    b.blastTime = numAt(a, 7);
    b.ang = 90;
    b.state = Blaster::ENTER;
    if (b.x == b.endX && b.y == b.endY) b.ang = b.endAng;
    b.w = 57 * 2;
    b.h = 44;
    if (size == 1) { b.w = 57 * 2; b.h = 44 * 2; }
    if (size == 2) { b.w = 57 * 3; b.h = 44 * 3; }
    playSound("GasterBlaster", 1.2);
    blasters.push_back(b);
}

void Battle::fnPlatform(const Args& a) {
    Platform p;
    p.x = intAt(a, 0);
    p.y = intAt(a, 1);
    p.w = intAt(a, 2);
    p.dir = intAt(a, 3);
    p.speed = intAt(a, 4);
    p.reverse = intAt(a, 5) > 0;
    platforms.push_back(p);
}

void Battle::fnPlatformRepeat(const Args& a) {
    double startX = numAt(a, 0), startY = numAt(a, 1), width = numAt(a, 2);
    int dir = static_cast<int>(numAt(a, 3));
    double speed = numAt(a, 4);
    int count = intAt(a, 5);
    int spacing = intAt(a, 6);
    double dx, dy;
    dirVec(dir, dx, dy);
    for (int i = 0; i < count; ++i) {
        double x = startX - dx * spacing * i;
        double y = startY - dy * spacing * i;
        fnPlatform(makeArgs({x, y, width, static_cast<double>(dir), speed}));
    }
}

void Battle::fnHeartMode(int mode) {
    if (mode == HEART_RED || mode == HEART_BLUE) {
        heartMode = mode;
        heartAngle = 90;
    }
}

void Battle::fnSansSlam(const Args& a) {
    double d = numAt(a, 0);
    if (!(d >= 0 && d <= 3)) return;
    fnHeartMode(HEART_BLUE);
    slammed_ = true;
    heartAngle = std::floor(d) * 90;
    int di = dirIndexFromAngle(heartAngle);
    double dx, dy;
    dirVec(di, dx, dy);
    heartVX = dx * maxFallSpeed_;
    heartVY = dy * maxFallSpeed_;
}

void Battle::endSpeech() {
    speechActive = false;
    if (speechEnd.empty()) timeline.resume();
}

void Battle::setZoneTarget(double l, double t, double r, double b) {
    zoneTargetL_ = l;
    zoneTargetT_ = t;
    zoneTargetR_ = r;
    zoneTargetB_ = b;
    endResize_.clear();
    zoneVisible = true;
}

bool Battle::zoneAtTarget() const {
    return zone.l == zoneTargetL_ && zone.t == zoneTargetT_ && zone.r == zoneTargetR_ && zone.b == zoneTargetB_;
}

void Battle::fnCombatZoneResize(const Args& a) {
    zoneTargetL_ = numAt(a, 0);
    zoneTargetT_ = numAt(a, 1);
    zoneTargetR_ = numAt(a, 2);
    zoneTargetB_ = numAt(a, 3);
    endResize_ = argAt(a, 4);
    zoneVisible = true;
}

// ---------------------------------------------------------------------------------------------
// Simulação
// ---------------------------------------------------------------------------------------------

void Battle::update(double dt, const Input& in) {
    time_ += dt;
    last_ = cur_;
    cur_ = in;
    if (panicTimeout > 0) {
        panicTimeout -= dt;
        if (panicTimeout <= 0) panicMessage.clear();
    }

    if (!dead) {
        timeline.update(
            dt,
            [this](const std::string& n, const Args& a) { callFunction(n, a); },
            [this](const std::string& m) { panic(m); });
    }

    updatePlatforms(dt);
    updateBones(dt);
    updateStabs(dt);
    updateBlasters(dt);

    if (heartEnabled && !dead) updateHeart(dt, in);

    zoneTick(dt);
    if (!dead) {
        updateDamage(dt);
        updateKr(dt);
    } else {
        deathTimer += dt;
    }

    // tremor de tela (SansShake)
    if (shakeIntensity_ > 0) {
        shakeTimer_ += dt;
        if (shakeTimer_ >= 1.0 / 30.0) {
            shakeTimer_ -= 1.0 / 30.0;
            --shakeIntensity_;
            shakeX = shakeIntensity_ * ((std::rand() & 1) ? 1 : -1);
            shakeY = shakeIntensity_ * ((std::rand() & 1) ? 1 : -1);
        }
    } else {
        shakeX = shakeY = 0;
    }
}

void Battle::updatePlatforms(double dt) {
    for (Platform& p : platforms) {
        double dx, dy;
        dirVec(p.dir, dx, dy);
        p.x += dx * p.speed * dt;
        p.y += dy * p.speed * dt;
        if (!p.reverse) continue;
        // Ao chegar na borda da zona, inverte a direção.
        if (p.dir == 0 && p.x + p.w >= zone.r) p.dir = 2;
        else if (p.dir == 1 && p.y + p.h >= zone.b) p.dir = 3;
        else if (p.dir == 2 && p.x <= zone.l) p.dir = 0;
        else if (p.dir == 3 && p.y <= zone.t) p.dir = 1;
    }
    platforms.erase(std::remove_if(platforms.begin(), platforms.end(),
                                   [](const Platform& p) {
                                       return p.x < -3000 || p.x > 3000 || p.y < -3000 || p.y > 3000;
                                   }),
                    platforms.end());
}

void Battle::updateBones(double dt) {
    for (Bone& b : bones) {
        double dx, dy;
        dirVec(b.dir, dx, dy);
        b.x += dx * dt * b.speed;
        b.y += dy * dt * b.speed;
    }
    bones.erase(std::remove_if(bones.begin(), bones.end(),
                               [](const Bone& b) {
                                   if (b.dir == 0) return b.x > kLayoutW;
                                   if (b.dir == 1) return b.y > kLayoutH;
                                   if (b.dir == 2) return b.x < -b.w;
                                   return b.y < -b.h;
                               }),
                bones.end());
}

void Battle::updateStabs(double dt) {
    // Avisos
    for (size_t i = 0; i < warns.size();) {
        StabWarn& w = warns[i];
        if (w.warnTime > 0) w.warnTime -= std::min(dt, w.warnTime);
        if (w.warnTime == 0) {
            playSound("BoneStab");
            Stab s;
            s.dir = w.dir;
            s.distance = w.distance;
            s.stayTime = w.stayTime;
            if (w.dir == 1 || w.dir == 3) {
                s.vertical = true;
                s.x = zone.l;
                s.w = zone.w();
                s.h = w.distance + 8;
                s.destX = s.x;
                if (w.dir == 1) {
                    s.y = zone.b - 5;
                    s.destY = zone.b - 5 - w.distance;
                } else {
                    s.y = zone.t + 5 - s.h;
                    s.destY = s.y + w.distance;
                }
            } else {
                s.vertical = false;
                s.y = zone.t;
                s.h = zone.h();
                s.w = w.distance + 8;
                s.destY = s.y;
                if (w.dir == 0) {
                    s.x = zone.r - 5;
                    s.destX = zone.r - 5 - w.distance;
                } else {
                    s.x = zone.l + 5 - s.w;
                    s.destX = s.x + w.distance;
                }
            }
            stabs.push_back(s);
            warns.erase(warns.begin() + static_cast<long>(i));
        } else {
            ++i;
        }
    }

    // Movimento
    for (Stab& s : stabs) {
        double speed = s.distance * 10;
        double dx, dy;
        dirVec(s.dir, dx, dy);
        if (s.reverse) {
            s.x += dx * dt * speed;
            s.y += dy * dt * speed;
        } else {
            s.x -= dx * dt * speed;
            s.y -= dy * dt * speed;
            if (withinAngle(s.dir * 90.0, 0.5, angleTo(s.x, s.y, s.destX, s.destY))) {
                s.x = s.destX;
                s.y = s.destY;
            }
            if (s.x == s.destX && s.y == s.destY) {
                s.stayTime -= std::min(dt, s.stayTime);
                if (s.stayTime == 0) s.reverse = true;
            }
        }
    }
    stabs.erase(std::remove_if(stabs.begin(), stabs.end(),
                               [](const Stab& s) {
                                   return s.x + s.w < 0 || s.x > kLayoutW || s.y + s.h < 0 || s.y > kLayoutH;
                               }),
                stabs.end());
}

void Battle::updateBlasters(double dt) {
    for (Blaster& b : blasters) {
        if (b.dead) continue;
        const double imageH = 44.0;

        if (b.timer > 0 && (b.state == Blaster::WAIT || b.state == Blaster::FIRE))
            b.timer -= std::min(dt, b.timer);

        if (b.state == Blaster::ENTER) {
            if (std::fabs(b.x - b.endX) >= 3) b.x += (b.endX - b.x) * dt * 10;
            if (std::fabs(b.x - b.endX) < 3) b.x = b.endX;
            if (std::fabs(b.y - b.endY) >= 3) b.y += (b.endY - b.y) * dt * 10;
            if (std::fabs(b.y - b.endY) < 3) b.y = b.endY;
            if (std::fabs(b.ang - b.endAng) >= 3) b.ang += (b.endAng - b.ang) * dt * 10;
            if (std::fabs(b.ang - b.endAng) < 3) b.ang = b.endAng;
            if (b.x == b.endX && b.y == b.endY && b.ang == b.endAng) b.state = Blaster::WAIT;
        }
        if (b.state == Blaster::WAIT && b.timer == 0) {
            b.fireAnim = true;
            b.state = Blaster::FIRE;
            b.timer = 0.1;
        }
        if (b.state == Blaster::FIRE && b.timer == 0) {
            b.state = Blaster::LEAVE;
            b.beamVisible = true;
            b.hitVisible = true;
            b.hitDamage = 1;
            b.hitKarma = 10;
            b.opacity = 100;
            playSound("GasterBlast", 1.2);
            playSound("GasterBlast2", 1.2);
            if (b.h > imageH) shake(5);
        }
        if (b.state == Blaster::LEAVE) {
            b.leaveSpeed += 30;
            double bx = b.x, by = b.y;
            if (bx < -b.w || bx > kLayoutW + b.w || by < -b.h || by > kLayoutH + b.h) b.leaveSpeed = 0;
            b.x -= std::cos(b.ang * kRad) * dt * b.leaveSpeed;
            b.y -= std::sin(b.ang * kRad) * dt * b.leaveSpeed;
        }

        if (b.beamVisible) {
            const double heightRatio = b.h / imageH;
            b.beamTimer += dt;
            if (b.beamTimer < 4.0 / 30.0)
                b.baseSize += std::floor(35 * heightRatio / 4) * dt * 30;
            if (b.beamTimer >= 4.0 / 30.0 && b.beamTimer < 4.0 / 30.0 + dt)
                b.baseSize = 35 * heightRatio;
            if (b.beamTimer > 5.0 / 30.0 + b.blastTime) {
                b.baseSize *= std::pow(0.8, dt * 30);
                b.opacity = 100 - ((b.beamTimer - b.blastTime) * 30 - 5) * 10;
                if (b.baseSize <= 2) b.dead = true;
            }
            if (b.opacity <= 80) {
                b.hitDamage = 0;
                b.hitVisible = false;
            }
            b.sineSize = std::sin(b.beamTimer * 30 / 1.5) * b.baseSize / 4;
        }
    }
    blasters.erase(std::remove_if(blasters.begin(), blasters.end(), [](const Blaster& b) { return b.dead; }),
                   blasters.end());
}

// ---------------------------------------------------------------------------------------------
// Coração
// ---------------------------------------------------------------------------------------------

bool Battle::heartCheckSolid(double ox, double oy) const {
    Rect h{heartX - 8 + ox, heartY - 8 + oy, heartX + 8 + ox, heartY + 8 + oy};

    // Borda da zona de combate (4 faixas de 5 px).
    Rect top{zone.l, zone.t, zone.r, zone.t + 5};
    Rect left{zone.l, zone.t, zone.l + 5, zone.b};
    Rect bottom{zone.l, zone.b - 5, zone.r, zone.b};
    Rect right{zone.r - 5, zone.t, zone.r, zone.b};
    if (overlap(h, top) || overlap(h, left) || overlap(h, bottom) || overlap(h, right)) return true;

    const int d = dirIndexFromAngle(heartAngle);
    for (const Platform& p : platforms) {
        Rect pr{p.x, p.y, p.x + p.w, p.y + p.h};
        if (!overlap(h, pr)) continue;
        switch (d) {
            case 0:
                if (p.x > heartX && heartVX >= p.dx() && h.r - ox <= pr.l + 2) return true;
                break;
            case 1:
                if (p.y > heartY && heartVY >= p.dy() && (heartY + 8) <= pr.t + 2) return true;
                break;
            case 2:
                if (p.x < heartX && heartVX <= p.dx() && (heartX - 8) >= pr.r - 2) return true;
                break;
            default:
                if (p.y < heartY && heartVY <= p.dy() && (heartY - 8) >= pr.b - 2) return true;
                break;
        }
    }
    return false;
}

void Battle::updateHeart(double dt, const Input& in) {
    heartSpeed_ = in.cancel ? 75 : 150;

    if (heartMode == HEART_RED) {
        if (in.up == in.down) heartVY = 0;
        else heartVY = in.up ? -heartSpeed_ : heartSpeed_;
        if (in.left == in.right) heartVX = 0;
        else heartVX = in.left ? -heartSpeed_ : heartSpeed_;
    } else if (heartMode == HEART_BLUE) {
        const int d = dirIndexFromAngle(heartAngle);
        double gx, gy;
        dirVec(d, gx, gy);

        auto jump = [&]() {
            if (heartCheckSolid(gx, gy)) {
                heartVX -= gx * 180;
                heartVY -= gy * 180;
            }
        };

        double downSpeed = 0;
        const double cutoff = 30;
        if (d == 0) {
            if (in.left && !last_.left) jump();
            if (!in.left && last_.left && heartVX < -cutoff) heartVX = -cutoff;
            downSpeed = heartVX;
        } else if (d == 1) {
            if (in.up && !last_.up) jump();
            if (!in.up && last_.up && heartVY < -cutoff) heartVY = -cutoff;
            downSpeed = heartVY;
        } else if (d == 2) {
            if (in.right && !last_.right) jump();
            if (!in.right && last_.right && heartVX > cutoff) heartVX = cutoff;
            downSpeed = -heartVX;
        } else {
            if (in.down && !last_.down) jump();
            if (!in.down && last_.down && heartVY > cutoff) heartVY = cutoff;
            downSpeed = -heartVY;
        }

        // Gravidade em tabela (valor 0 acima de 240).
        double gravity = 0;
        if (downSpeed < 240 && downSpeed > 15) gravity = 540;
        if (downSpeed <= 15 && downSpeed > -30) gravity = 180;
        if (downSpeed <= -30 && downSpeed > -120) gravity = 450;
        if (downSpeed <= -120) gravity = 180;

        if (!heartCheckSolid(gx * 0.2, gy * 0.2)) {
            heartVX += gx * gravity * dt;
            heartVY += gy * gravity * dt;
            if (d == 0 && heartVX > maxFallSpeed_) heartVX = maxFallSpeed_;
            if (d == 1 && heartVY > maxFallSpeed_) heartVY = maxFallSpeed_;
            if (d == 2 && heartVX < -maxFallSpeed_) heartVX = -maxFallSpeed_;
            if (d == 3 && heartVY < -maxFallSpeed_) heartVY = -maxFallSpeed_;
        }

        Rect hb{heartX - 8 + gx * 0.5, heartY - 8 + gy * 0.5, heartX + 8 + gx * 0.5, heartY + 8 + gy * 0.5};
        if (d == 0 || d == 2) {
            heartVY = 0;
            Rect ho{heartX - 8 + gx * 0.2, heartY - 8 + gy * 0.2, heartX + 8 + gx * 0.2, heartY + 8 + gy * 0.2};
            for (const Platform& p : platforms) {
                if (overlap(ho, Rect{p.x, p.y, p.x + p.w, p.y + p.h})) {
                    heartVX = p.dx();
                    heartVY = p.dy();
                    break;
                }
            }
            if (in.up != in.down) heartVY += in.up ? -heartSpeed_ : heartSpeed_;
        } else {
            heartVX = 0;
            for (const Platform& p : platforms) {
                Rect pr{p.x, p.y, p.x + p.w, p.y + p.h};
                if (!overlap(hb, pr)) continue;
                if (d == 1 && p.y > heartY && heartVY >= p.dy() && heartY + 8 <= pr.t + 2) {
                    heartVX = p.dx();
                    heartVY = p.dy();
                    heartY = pr.t - 8.05;
                    break;
                }
                if (d == 3 && p.y < heartY && heartVY <= p.dy() && heartY - 8 >= pr.b - 2) {
                    heartVX = p.dx();
                    heartVY = p.dy();
                    heartY = pr.b + 8.05;
                    break;
                }
            }
            if (in.left != in.right) heartVX += in.left ? -heartSpeed_ : heartSpeed_;
        }
    }

    tryStepHeart(dt);
}

void Battle::tryStepHeart(double dt) {
    auto slamCheck = [&](double speedAlongAxis) {
        if (!slammed_) return;
        slammed_ = false;
        if (std::fabs(speedAlongAxis) >= 330) {
            playSound("PlayerDamaged");
            playSound("Slam");
            shake(static_cast<int>(std::floor(std::fabs(speedAlongAxis) / 30 / 3)));
            if (slamDamage && hp > 1) hp -= 1;
        }
    };

    // eixo horizontal, em passos de no máximo 1 px
    double rem = heartVX * dt;
    while (rem != 0) {
        double s = std::max(-1.0, std::min(1.0, rem));
        rem -= s;
        heartX += s;
        if (heartCheckSolid(0, 0)) {
            heartX -= s;
            slamCheck(heartVX);
            heartVX = 0;
            break;
        }
    }
    // eixo vertical
    rem = heartVY * dt;
    while (rem != 0) {
        double s = std::max(-1.0, std::min(1.0, rem));
        rem -= s;
        heartY += s;
        if (heartCheckSolid(0, 0)) {
            heartY -= s;
            slamCheck(heartVY);
            heartVY = 0;
            break;
        }
    }
}

// ---------------------------------------------------------------------------------------------
// Zona de combate
// ---------------------------------------------------------------------------------------------

void Battle::zoneTick(double dt) {
    auto approach = [&](double& edge, double target) {
        double step = std::min(resizeSpeed_ * dt, std::fabs(edge - target));
        if (edge > target) edge -= step;
        else if (edge < target) edge += step;
    };
    approach(zone.l, zoneTargetL_);
    approach(zone.t, zoneTargetT_);
    approach(zone.r, zoneTargetR_);
    approach(zone.b, zoneTargetB_);

    if (!endResize_.empty() && zone.l == zoneTargetL_ && zone.t == zoneTargetT_ &&
        zone.r == zoneTargetR_ && zone.b == zoneTargetB_) {
        std::string fn = endResize_;
        endResize_.clear();
        callFunction(fn, Args());
    }

    // Se a zona encostar no coração, empurra o coração para dentro.
    Rect hr{heartX - 8, heartY - 8, heartX + 8, heartY + 8};
    if (overlap(hr, zone)) {
        if (zone.l + 5 > hr.l) heartX = zone.l + 5 + 8;
        if (zone.t + 5 > hr.t) heartY = zone.t + 5 + 8;
        if (zone.r - 5 < hr.r) heartX = zone.r - 5 - 8;
        if (zone.b - 5 < hr.b) heartY = zone.b - 5 - 8;
    }
}

// ---------------------------------------------------------------------------------------------
// Dano, KR e morte
// ---------------------------------------------------------------------------------------------

void Battle::damagePlayer(double dmg, double karma) {
    lastDamageTime_ = time_;
    hp -= dmg;
    kr += karma;
    playSound("PlayerDamaged");
}

void Battle::updateDamage(double /*dt*/) {
    const bool moving = (heartVX != 0 || heartVY != 0);
    auto colorHurts = [&](int color) {
        if (color == 1) return moving;    // azul: só machuca se estiver se movendo
        if (color == 2) return !moving;   // laranja: só machuca se estiver parado
        return true;
    };

    if (lastDamageTime_ < time_ - 0.033 && heartVisible) {
        // Blasters (feixe)
        for (const Blaster& b : blasters) {
            if (!b.hitVisible || b.hitDamage <= 0) continue;
            double sc = b.scale();
            double ox = b.x + std::cos(b.ang * kRad) * kBeamOffset * sc;
            double oy = b.y + std::sin(b.ang * kRad) * kBeamOffset * sc;
            double dx = heartX - ox, dy = heartY - oy;
            double lx = dx * std::cos(b.ang * kRad) + dy * std::sin(b.ang * kRad);
            double ly = -dx * std::sin(b.ang * kRad) + dy * std::cos(b.ang * kRad);
            // hitbox do coração = caixa 4x4 (PlayerHitbox do original), então o feixe engorda 2 px de cada lado
            const double ca = std::fabs(std::cos(b.ang * kRad)), sa = std::fabs(std::sin(b.ang * kRad));
            double halfThickness = (b.baseSize * 3 / 4) / 2 + 2 * (ca + sa);
            if (lx >= 0 && lx <= 1000 && std::fabs(ly) <= halfThickness) {
                damagePlayer(b.hitDamage, b.hitKarma);
                break;
            }
        }
        // Ossos e "stabs": o dano usa a caixa 4x4 do PlayerHitbox, não o coração inteiro
        const Rect hitbox{heartX - 2, heartY - 2, heartX + 2, heartY + 2};
        for (Bone& b : bones) {
            Rect r{b.x, b.y, b.x + b.w, b.y + b.h};
            if (b.damage > 0 && overlap(hitbox, r) && colorHurts(b.color)) {
                damagePlayer(b.damage, b.karma);
                if (b.karma >= 3) b.karma = 2;
                break;
            }
        }
        for (Stab& s : stabs) {
            Rect r{s.x, s.y, s.x + s.w, s.y + s.h};
            if (s.damage > 0 && overlap(hitbox, r)) {
                damagePlayer(s.damage, s.karma);
                if (s.karma >= 3) s.karma = 2;
                break;
            }
        }
    }

    if (kr > 40) kr = 40;
    if (kr >= hp) kr = hp - 1;
    if (hp > maxHp) hp = maxHp;
    if (hp <= 0 && heartMode != HEART_DEAD) killHeart();
}

void Battle::updateKr(double dt) {
    if (kr > 0 && hp > 1) {
        krT_ += dt;
        auto tick = [&]() {
            kr -= 1;
            hp -= 1;
            krT_ = 0;
        };
        if (kr >= 40 && krT_ >= 0.033) tick();
        else if (kr >= 30 && krT_ >= 0.066) tick();
        else if (kr >= 20 && krT_ >= 0.166) tick();
        else if (kr >= 10 && krT_ >= 0.5) tick();
        else if (krT_ >= 1) tick();
    }
}

void Battle::killHeart() {
    heartMode = HEART_DEAD;
    heartEnabled = false;
    heartAngle = 90;
    dead = true;
    deathTimer = 0;
    timeline.stop();
    bones.clear();
    stabs.clear();
    warns.clear();
    blasters.clear();
    blackScreen = true;
    zoneVisible = false;
    sounds.push_back(SoundEvent{"__stop_all", 1.0, false});
    attackActive_ = false;
}

}  // namespace bts
