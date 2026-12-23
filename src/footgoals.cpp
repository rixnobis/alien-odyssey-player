// What has to be done in the two parts on foot, in its order.
#include "footrobot.h"

namespace {

using Goal = FootGoal;
using foot::Actor;
using foot::Object;
using enum foot::TerminalAct;

Goal go(int room) { return {Goal::Go, room}; }
Goal run(int room) { return {Goal::Go, room, {}, true}; }
Goal kill(Actor::Type who) { return {Goal::Kill, who}; }
Goal take(unsigned item) {
    int n = 0;
    while (!(item >> n & 1)) n++;
    return {Goal::Take, n};
}
Goal heal(int room) { return {Goal::Heal, room}; }
Goal shoot(Object::Kind kind) { return {Goal::Shoot, kind}; }
Goal shootBeam(int colour) { return {Goal::ShootBeam, colour}; }
Goal use(std::vector<Goal::Press> presses, bool hurry = false) { return {Goal::Use, 0, std::move(presses), hurry}; }

const std::vector<Goal> BUNKER = {
    // Down the shaft, past the fan and the generator
    go(4), shoot(Object::FAN), go(8), go(10),
    use({{FAN_MAP}, {GATE_PAGE}, {GATE}}), shoot(Object::DESTRUCT_BOX), go(12), go(13), shootBeam(7),
    // The hand of a worker opens the terminals of the lower rooms
    go(14), go(15), go(17), kill(Actor::STAFF_WORKER), take(foot::STAFF_HAND),
    // The box of the alarm can only be shot when its security is off; it unlocks the way to the lift
    go(15), go(16), shootBeam(5), kill(Actor::STAFF_WORKER), use({{SECURITY_MAP}, {ALARM_PAGE}, {ALARM}}),
    go(15), go(14), go(13), go(19), use({{WEAPON_1}, {UPGRADE}}), heal(20), go(13), go(14), go(15),
    go(17), shoot(Object::DESTRUCT_BOX), go(18), go(21),
    // The big hall: its bridge, and the ball that has to fall
    use({{GANTRY_MAP}, {BRIDGE_PAGE}, {BRIDGE}, {BACK_PAGE}, {REPAIR_PAGE}, {REPAIR}}),
    go(27), go(28), take(foot::AUDIO_KEY), go(27), go(35),
    use({{SURVEILLANCE}, {PLANT_PAGE}, {PLANT}}), go(27), go(21),
    go(30), go(29), kill(Actor::STAFF_WORKER), take(foot::CARTRIDGE_2), go(30), go(21),
    // The plant with the crystal
    go(32), go(34), go(40), go(41), go(42), go(44), go(45), go(46),
    go(51), kill(Actor::SOLDIER), take(foot::SOLDIER_HAND), go(50), use({{WEAPON_2}, {UPGRADE}}), go(51),
    go(52), go(56), kill(Actor::CENTURIAN), take(foot::CARTRIDGE_3), go(52), go(51), go(46), go(48), kill(Actor::STAFF_WORKER),
    {Goal::Switches, 0, {}, true}, go(46), go(51), go(52), go(56), go(58), go(60),
    use({{DATA_CONTROL}, {BEAM_PAGE}, {BEAM}, {BACK_PAGE}, {COVER_PAGE}, {COVER}, {BACK_PAGE}, {SLAVE_PAGE}, {SLAVE}}),
    // Break the lens, then the crystal
    go(58), go(56), go(52), go(51), go(46), go(45), go(44), go(42), go(43), kill(Actor::SOLDIER), shoot(Object::CRYSTAL),
    go(42), go(41),
    use({{GROUND_MAP}, {COVER_PAGE}, {COVER}, {BACK_PAGE}, {BEAM_PAGE}, {BEAM}}),
    // Five minutes to the truck
    run(40), run(34), run(32), run(21), run(30), run(29),
    use({{GANTRY_MAP}, {EMERGENCY_PAGE}, {EMERGENCY}}, true), run(30), run(33), run(39), kill(Actor::BASE_LEADER), go(37), go(0),
};

const std::vector<Goal> ARMOURY = {
    // The hand of the centurian lies in the vat, until its bad mixture carries it up
    go(5), go(6), go(11), go(12), go(15), go(16), kill(Actor::CENTURIAN), go(15), go(12), go(13), go(14),
    use({{FUEL_PAGE}, {ELEMENT, 0}, {ELEMENT, 4}, {MIX}}),
    go(13), go(12), go(15), go(16), take(foot::CENTURIAN_HAND), go(15), go(12),
    // The third weapon, and a cartridge
    go(20), go(21), use({{MIDDLE_MAP}, {SWING_PAGE}, {SWING}}), go(27), go(26), go(22), use({{WEAPON_3}, {UPGRADE}}),
    go(26), go(25), go(24), kill(Actor::SOLDIER), take(foot::CARTRIDGE_4), go(25), go(26), go(22), go(23), go(20),
    // Through the rocks to the slime, and with it through the rays
    go(12), go(11), go(6), go(5), go(4), kill(Actor::SOLDIER), shoot(Object::ROCK_FALL), go(2), go(39), go(38), go(37),
    // Over the belts to the slime. Only with it he can stay in the hall with the rays, which has two halves
    go(36), go(35), go(34), go(30), {Goal::Slime}, go(33), go(40), go(41), go(42), go(43), run(41), kill(Actor::CENTURIAN),
    take(foot::CARTRIDGE_5), run(43), run(42), go(41), go(40), go(33), go(37), go(38), go(39), go(2), go(4), go(5), go(6),
    // Under the sea to the reactor
    go(7), go(3), go(9), go(10), go(45), go(46), shoot(Object::TEMP_REG), go(47), go(48), shoot(Object::TEMP_REG), go(47),
    go(46), go(50), shoot(Object::TEMP_REG), go(51), go(52), shoot(Object::TEMP_REG), go(51), go(50), go(54), go(53),
    shoot(Object::TEMP_REG), go(57), go(58), shoot(Object::TEMP_REG), go(57), go(53), go(54), go(50), go(51), go(55),
    shoot(Object::TEMP_REG), go(59), shoot(Object::TEMP_REG), go(55), go(56), go(60), kill(Actor::CENTURIAN), take(foot::CARTRIDGE_6),
    go(56), go(55), go(51), go(50), go(46), go(45), go(10), go(9), go(3), go(7), go(6), go(11), go(12), go(20),
    // Past the leader to the prison
    go(19), go(18), kill(Actor::BASE_LEADER), take(foot::LEADER_HAND), go(17), go(65),
    use({{CELLS_PAGE}, {CODE, 0, 2}, {CODE, 1, 4}, {CODE, 2, 7}, {TRY_CODE}}), go(62), go(61), kill(Actor::ESCORT),
    take(foot::ESCORT_HAND), go(62), go(65),
    use({{LIFT_PAGE}, {LIFT}, {BACK_PAGE}, {CELLS_PAGE}, {CODE, 0, 3}, {CODE, 1, 5}, {CODE, 5, 9}, {TRY_CODE}}),
    go(68), go(75), kill(Actor::SOLDIER), use({{WEAPON_4}, {UPGRADE}, {BACK_PAGE}, {CAGE_PAGE}, {CAGE}}), {Goal::Win},
};

}  // namespace

std::vector<FootGoal> footGoals(bool armoury) { return armoury ? ARMOURY : BUNKER; }
