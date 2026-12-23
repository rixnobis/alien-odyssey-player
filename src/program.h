// One of the user's own .EXE files, laid out in memory as DOS/4GW loads it. The names of the videos, which part of a
// picture counts as what, and other tables are only in there.
#pragma once
#include <string>

#include "data.h"

class Program {
  public:
    bool load(const GameData& d, const std::string& name);  // false when it is missing or not such a program
    const Bytes& image() const { return mem_; }              // from address 0
    uint8_t byteAt(uint32_t a) const { return a < mem_.size() ? mem_[a] : 0; }
    int16_t shortAt(uint32_t a, int index = 0) const { return (int16_t)u16at(mem_, a + (size_t)index * 2); }
    int32_t at(uint32_t a, int index = 0) const { return (int32_t)u32at(mem_, a + (size_t)index * 4); }
    std::string text(uint32_t a) const;

  private:
    Bytes mem_;
};
