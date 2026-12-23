// Finds the way over the floor of a room for the robot that plays the parts on foot.
#pragma once
#include <functional>
#include <vector>

#include "foot/world.h"

struct Spot {
    double x = 0, z = 0;  // units of the room
};
double apart(Spot a, Spot b);

class FloorPath {
  public:
    // Looks at the floor again. `into`: these colours may be stepped on, though they lead away, or are doors still shut.
    // `radius`: how far from walls to stay.
    void look(foot::World& w, uint32_t into, double radius);

    using Wanted = std::function<bool(Spot at, int colour)>;
    // The cheapest way to the nearest place that is wanted, from the next step on. False when there is none.
    bool find(Spot from, const Wanted& wanted, std::vector<Spot>& way) const;
    bool straight(Spot from, Spot to) const;  // nothing is between them
    bool low(Spot at) const;  // has to crouch here

    // Dearer places: around bodies, mines, and spots where something did not work.
    void avoid(Spot at, double radius, int cost);

  private:
    struct Cell {
        bool stands = false, walks = false, low = false;  // stands: with room for his body
        uint8_t colour = 0;
        int height = 0, top = 0;  // of the place itself, and of the highest around it
        int cost = 0;
    };
    int w_ = 0, h_ = 0;
    double x0_ = 0, z0_ = 0, cellX_ = 1, cellZ_ = 1;  // the size of a cell
    std::vector<Cell> cells_;

    int at(Spot s) const;  // -1: outside
    Spot middle(int cell) const;
};
