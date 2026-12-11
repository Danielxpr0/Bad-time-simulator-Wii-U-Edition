#include "timeline.hpp"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <random>

namespace bts {

namespace {
const double kPi = 3.14159265358979323846;
const double kDeg = 180.0 / kPi;

std::vector<std::string> splitChar(const std::string& text, char sep) {
    std::vector<std::string> out;
    std::string cur;
    for (char c : text) {
        if (c == sep) {
            out.push_back(cur);
            cur.clear();
        } else {
            cur.push_back(c);
        }
    }
    out.push_back(cur);
    return out;
}

std::mt19937& rng() {
    static std::mt19937 r(12345);
    return r;
}

// Ângulo em graus de (x1,y1) até (x2,y2), como o angle() do Construct.
double angleTo(double x1, double y1, double x2, double y2) {
    double a = std::atan2(y2 - y1, x2 - x1) * kDeg;
    if (a < 0) a += 360.0;
    return a;
}
}  // namespace

double toNumber(const std::string& s) {
    const char* b = s.c_str();
    char* end = nullptr;
    double v = std::strtod(b, &end);
    if (end == b) return 0.0;
    return v;
}

int toInt(const std::string& s) { return static_cast<int>(std::trunc(toNumber(s))); }

std::string numToString(double v) {
    if (std::isnan(v)) return "NaN";
    if (std::isinf(v)) return v > 0 ? "Infinity" : "-Infinity";
    char buf[64];
    for (int p = 15; p <= 17; ++p) {
        std::snprintf(buf, sizeof buf, "%.*g", p, v);
        if (std::strtod(buf, nullptr) == v) break;
    }
    return buf;
}

void Timeline::play(const std::string& csvText) {
    actionList_.clear();
    cur_.clear();
    labels_.clear();
    vars_.clear();
    vars_["pi"] = numToString(kPi);

    std::string text = csvText;
    // O Construct lê o arquivo com quebras de linha "\n"; tiramos o "\r" do Windows.
    std::string cleaned;
    cleaned.reserve(text.size());
    for (char c : text)
        if (c != '\r') cleaned.push_back(c);

    actionList_ = splitChar(cleaned, '\n');
    for (size_t i = 0; i < actionList_.size(); ++i) {
        std::vector<std::string> tokens = splitChar(actionList_[i], ',');
        if (tokens.size() > 1 && !tokens[1].empty() && tokens[1][0] == ':') {
            labels_[tokens[1].substr(1)] = static_cast<int>(i) + 1;
        }
    }
    t_ = 0;
    line_ = 1;
    loadLine();
    running_ = true;
}

void Timeline::stop() {
    actionList_.clear();
    cur_.clear();
    running_ = false;
}

void Timeline::loadLine() {
    cur_.clear();
    if (line_ < 1 || line_ > static_cast<int>(actionList_.size())) return;
    std::vector<std::string> tokens = splitChar(actionList_[line_ - 1], ',');
    for (const std::string& tok : tokens) {
        if (!tok.empty() && tok[0] == '$') {
            auto it = vars_.find(tok.substr(1));
            cur_.push_back(it == vars_.end() ? "0" : it->second);
        } else {
            cur_.push_back(tok);
        }
    }
}

void Timeline::jumpAbs(const std::string& target, const PanicFn& panic) {
    bool allDigits = !target.empty();
    for (char c : target)
        if (c < '0' || c > '9') allDigits = false;
    if (allDigits) {
        line_ = toInt(target) - 1;
        return;
    }
    auto it = labels_.find(target);
    if (it != labels_.end()) {
        line_ = it->second - 1;
    } else {
        running_ = false;
        panic("Label " + target + " does not exist line " + std::to_string(line_));
    }
}

bool Timeline::execCpu(const std::string& name, const Args& a, const PanicFn& panic) {
    auto n = [&](size_t i) { return i < a.size() ? toNumber(a[i]) : 0.0; };
    auto s = [&](size_t i) { return i < a.size() ? a[i] : std::string(); };
    auto store = [&](double v) { vars_[s(0)] = numToString(v); };

    if (name == "SET") { vars_[s(0)] = s(1); return true; }
    if (name == "ADD") { store(n(1) + n(2)); return true; }
    if (name == "SUB") { store(n(1) - n(2)); return true; }
    if (name == "MUL") { store(n(1) * n(2)); return true; }
    if (name == "DIV") { store(n(1) / n(2)); return true; }
    if (name == "MOD") { store(std::fmod(n(1), n(2))); return true; }
    if (name == "FLOOR") { store(std::floor(n(1))); return true; }
    if (name == "DEG") { store(n(1) * 180.0 / kPi); return true; }
    if (name == "RAD") { store(n(1) * kPi / 180.0); return true; }
    // O sin/cos do Construct trabalham em graus.
    if (name == "SIN") { store(std::sin(n(1) * kPi / 180.0)); return true; }
    if (name == "COS") { store(std::cos(n(1) * kPi / 180.0)); return true; }
    if (name == "ANGLE") { store(angleTo(n(1), n(2), n(3), n(4))); return true; }
    if (name == "RND") {
        int count = toInt(s(1));
        if (count < 1) count = 1;
        std::uniform_int_distribution<int> d(0, count - 1);
        store(d(rng()));
        return true;
    }
    if (name == "JMPABS") { jumpAbs(s(0), panic); return true; }
    if (name == "JMPREL") { line_ += toInt(s(0)) - 1; return true; }
    if (name == "JMPZ") { if (n(1) == 0) jumpAbs(s(0), panic); return true; }
    if (name == "JMPNZ") { if (n(1) != 0) jumpAbs(s(0), panic); return true; }
    if (name == "JMPE") { if (n(1) == n(2)) jumpAbs(s(0), panic); return true; }
    if (name == "JMPNE") { if (n(1) != n(2)) jumpAbs(s(0), panic); return true; }
    if (name == "JMPL") { if (n(1) < n(2)) jumpAbs(s(0), panic); return true; }
    if (name == "JMPNL") { if (n(1) >= n(2)) jumpAbs(s(0), panic); return true; }
    if (name == "JMPG") { if (n(1) > n(2)) jumpAbs(s(0), panic); return true; }
    if (name == "JMPNG") { if (n(1) <= n(2)) jumpAbs(s(0), panic); return true; }
    return false;
}

void Timeline::update(double dt, const CallFn& call, const PanicFn& panic) {
    int runCount = 0;
    while (running_ && line_ > 0 && line_ <= static_cast<int>(actionList_.size()) &&
           !cur_.empty() && t_ >= toNumber(cur_[0])) {
        const std::string name = cur_.size() > 1 ? cur_[1] : std::string();
        if (name.empty() || name[0] != ':') {
            Args args;
            for (size_t i = 2; i <= 10; ++i) args.push_back(i < cur_.size() ? cur_[i] : std::string());
            if (!execCpu(name, args, panic) && !name.empty()) call(name, args);
        }
        t_ -= toNumber(cur_.empty() ? "0" : cur_[0]);
        ++line_;
        loadLine();
        if (++runCount >= 1000) {
            running_ = false;
            panic("Infinite loop detected line " + std::to_string(line_));
        }
    }
    if (running_) t_ += dt;
}

}  // namespace bts
