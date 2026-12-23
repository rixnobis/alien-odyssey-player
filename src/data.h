// Finds and reads the game's files: a disc image, a copy of the disc in a folder, or the folder the game was installed in.
#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

using Bytes = std::vector<uint8_t>;

// Little-endian numbers; past the end they are 0.
inline uint32_t u16at(const Bytes& b, size_t o) { return o + 2 <= b.size() ? (uint32_t)(b[o] | b[o + 1] << 8) : 0; }
inline uint32_t u32at(const Bytes& b, size_t o) { return u16at(b, o) | u16at(b, o + 2) << 16; }

class GameData {
  public:
    GameData();
    ~GameData();
    GameData(const GameData&) = delete;
    GameData& operator=(const GameData&) = delete;

    // `path` is a folder or a disc image (.iso, .bin, .cue); a folder may also hold the image. Can be called more than
    // once: an installed game has the programs, the disc has the videos.
    bool addRoot(const std::string& path);
    bool any() const { return !sources_.empty(); }

    // Names are relative to the root of the disc ("FOREST/VIDEO/FA01.BRP") and not case sensitive. Backslashes will do.
    bool load(const std::string& name, Bytes& out) const;
    bool exists(const std::string& name) const;
    std::vector<std::string> list(const std::string& prefix) const;

    std::string describe() const;

  private:
    struct Source;
    std::vector<std::unique_ptr<Source>> sources_;
    void addFolder(const std::string& path, int depth);
    bool addImage(const std::string& path);
};
