// Timeline: interpretador dos CSVs de ataque do Bad Time Simulator.
// Reproduz o evento "Timeline" do projeto original (Construct 2):
//   coluna 0 = atraso em segundos, coluna 1 = função (ou ":rotulo"), colunas 2..10 = argumentos.
#pragma once

#include <functional>
#include <map>
#include <string>
#include <vector>

namespace bts {

using Args = std::vector<std::string>;

double toNumber(const std::string& s);          // float("...") do Construct: texto inválido vira 0
int toInt(const std::string& s);                // int("...") do Construct: trunca
std::string numToString(double v);              // formata como o JavaScript (menor texto que volta igual)

class Timeline {
public:
    using CallFn = std::function<void(const std::string& name, const Args& args)>;
    using PanicFn = std::function<void(const std::string& message)>;

    // Carrega e começa a rodar um ataque (equivale a TLPlay).
    void play(const std::string& csvText);
    void stop();                                 // TLStop
    void pause() { running_ = false; }           // TLPause
    void resume() { running_ = true; }           // TLResume
    bool isRunning() const { return running_; }  // TLIsRunning
    int currentLine() const { return line_; }

    // Avança o relógio e executa as linhas vencidas.
    // `call` recebe toda função que não é do "processador" (CPU) da timeline.
    void update(double dt, const CallFn& call, const PanicFn& panic);

    // Variáveis da timeline (TLVars), usadas por SET/ADD/GetHeartPos...
    void setVar(const std::string& key, const std::string& value) { vars_[key] = value; }
    void setVar(const std::string& key, double value) { vars_[key] = numToString(value); }

private:
    void loadLine();
    // Retorna true se a função era uma instrução do CPU (SET, ADD, JMP...).
    bool execCpu(const std::string& name, const Args& a, const PanicFn& panic);
    void jumpAbs(const std::string& target, const PanicFn& panic);

    std::vector<std::string> actionList_;
    std::vector<std::string> cur_;               // tokens da linha atual (já com $variáveis trocadas)
    std::map<std::string, int> labels_;
    std::map<std::string, std::string> vars_;
    bool running_ = false;
    int line_ = 0;
    double t_ = 0;
};

}  // namespace bts
