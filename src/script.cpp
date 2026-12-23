#include "script.h"

#include <cstdlib>
#include <map>

std::string Script::load(const Bytes& text) {
    struct Form {
        Op op;
        const char* args;  // n a number, a an angle, l a kind of limit, d a kind of damage, * as many as the first says,
                           // w a word, t a label
    };
    static const std::map<std::string, Form> FORMS = {
        {"end", {End, ""}},           {"playerdam", {PlayerDamage, "n"}}, {"limit", {Limit, "ln"}},
        {"damage", {Damage, "dn"}},   {"shield", {Shield, "nnnn"}},       {"gunheat", {GunHeat, "nnnnn"}},
        {"sequence", {Sequence, "n"}},{"gfreq", {ShotChance, "n"}},       {"gdamage", {ShotDamage, "n"}},
        {"adddamage", {AddDamage, "n"}}, {"random", {Random, "*"}},       {"goto", {Goto, "t"}},
        {"cut", {Cut, "n"}},          {"crash", {Crash, "n"}},            {"special", {Special, "nnwt"}},
        {"rotate", {Rotate, "nna"}},  {"object", {Object, "nnnnannn"}},   {"lifespan", {LifeSpan, "n"}},
        {"missdam", {MissileDamage, "nnnn"}}, {"mineships", {MineShips, "n"}}, {"shipdef", {ShipDef, "nnnn"}},
        {"rotdamage", {RotateDamage, "aan"}}, {"resetframe", {ResetFrame, ""}}, {"wavedef", {WaveDef, "nnnnnnnnnn"}},
        {"truckdam", {TruckDamage, "nnn"}}, {"minespeed", {MineSpeed, "nn"}}};
    static const std::map<std::string, int> LIMITS = {{"enemy1", 0}, {"enemy2", 1}, {"ally", 2}};
    static const std::map<std::string, int> DAMAGES = {{"rider", 0}, {"bike", 1}};

    std::vector<std::string> words;
    std::string now;
    bool comment = false;
    for (uint8_t c : text) {
        if (c == 0x1a) break;
        if (c == '\n') comment = false;
        if (c > ' ' && !comment) {
            now += (char)c;
            if (now == "*") {
                comment = true;
                now.clear();
            }
        } else if (!now.empty()) {
            words.push_back(now);
            now.clear();
        }
    }
    if (!now.empty()) words.push_back(now);

    commands.clear();
    std::map<std::string, int> labels;
    std::vector<std::pair<size_t, std::string>> jumps;  // which command, to which label
    size_t i = 0;
    auto word = [&] { return i < words.size() ? words[i++] : std::string(); };
    while (i < words.size()) {
        std::string w = word();
        if (w == "label") {
            labels[word()] = (int)commands.size();
            continue;
        }
        auto f = FORMS.find(w);
        if (f == FORMS.end()) return "Unknown script command: " + w;
        Command c;
        c.op = f->second.op;
        for (const char* k = f->second.args; *k; k++) {
            std::string a = word();
            if (a.empty()) return "The script ends inside of a command: " + w;
            int n = std::atoi(a.c_str());
            if (*k == 'a') n = n * 1024 / 360;
            if (*k == 'l' || *k == 'd') {
                const auto& kinds = *k == 'l' ? LIMITS : DAMAGES;
                auto it = kinds.find(a);
                if (it == kinds.end()) return "Unknown kind in a script: " + a;
                n = it->second;
            }
            if (*k == 't') jumps.push_back({commands.size(), a});
            if (*k == '*') {
                for (; n > 0; n--) c.arg.push_back(std::atoi(word().c_str()));
                continue;
            }
            c.arg.push_back(n);
        }
        commands.push_back(std::move(c));
    }
    for (auto& [at, label] : jumps) {
        auto it = labels.find(label);
        if (it == labels.end()) return "Unknown label in a script: " + label;
        commands[at].arg.back() = it->second;
    }
    commands.push_back({});
    return {};
}
