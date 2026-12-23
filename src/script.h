// The scripts of the forest and the mine, SCRIPTS/*.SCT: plain text that says in which order the videos of a section
// come, and sets its rules along the way. A line starting with * is a comment.
#pragma once
#include <string>
#include <vector>

#include "data.h"

class Script {
  public:
    enum Op {
        PlayerDamage, Limit, Damage, Shield, GunHeat, Sequence, ShotChance, ShotDamage, AddDamage, Random, Goto, Cut,
        Crash, Special, Rotate, Object, LifeSpan, MissileDamage, MineShips, ShipDef, RotateDamage, ResetFrame, WaveDef,
        TruckDamage, MineSpeed, End = -1
    };
    struct Command {
        Op op = End;
        std::vector<int> arg;
        int at(size_t i) const { return i < arg.size() ? arg[i] : 0; }
    };
    // The error, or nothing. Angles come as 1024ths of a turn.
    std::string load(const Bytes& text);
    std::vector<Command> commands;  // ends with End
};
