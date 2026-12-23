#include "data.h"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <sstream>

namespace fs = std::filesystem;

namespace {

// A folder or an image is the game when it has this file.
constexpr const char* MARK = "FOREST.EXE";

std::string upper(std::string s) {
    for (char& c : s) c = c == '\\' ? '/' : (char)std::toupper((unsigned char)c);
    return s;
}

class DiskFile {
  public:
    explicit DiskFile(const fs::path& p) : f_(p, std::ios::binary) {
        if (!f_) return;
        f_.seekg(0, std::ios::end);
        size_ = (uint32_t)f_.tellg();
    }
    bool ok() const { return (bool)f_; }
    uint32_t size() const { return size_; }
    uint32_t read(uint64_t offset, void* out, uint32_t n) {
        f_.clear();
        f_.seekg((std::streamoff)offset);
        f_.read((char*)out, n);
        return (uint32_t)f_.gcount();
    }

  private:
    std::ifstream f_;
    uint32_t size_ = 0;
};

// ISO 9660 on a data track of 2048 or 2352 byte sectors.
class Image {
  public:
    struct Extent {
        uint32_t lba, size;
    };
    std::map<std::string, Extent> files;

    bool open(const fs::path& p) {
        f_ = std::make_unique<DiskFile>(p);
        if (!f_->ok()) return false;
        for (auto [size, offset] : {std::pair<uint32_t, uint32_t>{2048, 0}, {2352, 16}, {2352, 24}}) {
            sector_ = size;
            dataOffset_ = offset;
            uint8_t head[2048];
            if (!readSectors(16, 1, head) || head[0] != 1 || std::memcmp(head + 1, "CD001", 5) != 0) continue;
            walk(le32(head + 156 + 2), le32(head + 156 + 10), "", 0);
            return !files.empty();
        }
        return false;
    }

    bool readFile(const Extent& e, Bytes& out) {
        uint32_t sectors = (e.size + 2047) / 2048;
        out.resize((size_t)sectors * 2048);
        if (sectors && !readSectors(e.lba, sectors, out.data())) return false;
        out.resize(e.size);
        return true;
    }

  private:
    static uint32_t le32(const uint8_t* p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }
    bool readSectors(uint32_t lba, uint32_t n, uint8_t* out) {
        if (sector_ == 2048) return f_->read((uint64_t)lba * 2048, out, n * 2048) == n * 2048;
        for (uint32_t i = 0; i < n; i++)
            if (f_->read((uint64_t)(lba + i) * sector_ + dataOffset_, out + (size_t)i * 2048, 2048) != 2048) return false;
        return true;
    }
    void walk(uint32_t lba, uint32_t size, const std::string& prefix, int depth) {
        if (depth > 8) return;
        uint8_t s[2048];
        for (uint32_t done = 0; done < size; done += 2048, lba++) {
            if (!readSectors(lba, 1, s)) return;
            for (uint32_t o = 0; o + 33 < 2048 && s[o] != 0; o += s[o]) {
                uint32_t len = s[o + 32];
                if (o + 33 + len > 2048) break;
                if (len == 1 && s[o + 33] < 2) continue;  // "." and ".."
                std::string name((const char*)s + o + 33, len);
                if (size_t semi = name.find(';'); semi != std::string::npos) name.resize(semi);
                name = prefix + upper(name);
                Extent e{le32(s + o + 2), le32(s + o + 10)};
                if (s[o + 25] & 2)
                    walk(e.lba, e.size, name + "/", depth + 1);
                else
                    files[name] = e;
            }
        }
    }

    std::unique_ptr<DiskFile> f_;
    uint32_t sector_ = 2048, dataOffset_ = 0;
};

// The file with the data track.
bool readCue(const fs::path& path, fs::path& out) {
    std::ifstream f(path);
    std::string line;
    fs::path file;
    while (std::getline(f, line)) {
        std::istringstream is(line);
        std::string word;
        is >> word;
        word = upper(word);
        if (word == "FILE") {
            size_t a = line.find('"'), b = line.rfind('"');
            if (a != std::string::npos && b > a)
                word = line.substr(a + 1, b - a - 1);
            else
                is >> word;
            file = path.parent_path() / word;
        } else if (word == "TRACK") {
            std::string number, type;
            is >> number >> type;
            if (upper(type) != "AUDIO") {
                out = file;
                return !file.empty();
            }
        }
    }
    return false;
}

}  // namespace

struct GameData::Source {
    std::string name;
    std::unique_ptr<Image> image;
    std::map<std::string, fs::path> files;  // of a folder, with upper-case names
};

GameData::GameData() = default;
GameData::~GameData() = default;

void GameData::addFolder(const std::string& path, int depth) {
    std::error_code ec;
    fs::path dir(path);
    std::vector<fs::path> subdirs, images;
    bool isGame = false;
    for (auto& e : fs::directory_iterator(dir, ec)) {
        std::string ext = upper(e.path().extension().string());
        if (e.is_directory(ec)) subdirs.push_back(e.path());
        else if (upper(e.path().filename().string()) == MARK) isGame = true;
        else if (ext == ".CUE" || ext == ".ISO" || ext == ".BIN") images.push_back(e.path());
    }
    if (isGame) {
        auto s = std::make_unique<Source>();
        s->name = dir.string();
        for (auto it = fs::recursive_directory_iterator(dir, ec); !ec && it != fs::recursive_directory_iterator();
             it.increment(ec))
            if (it->is_regular_file(ec))
                s->files[upper(fs::relative(it->path(), dir, ec).generic_string())] = it->path();
        sources_.push_back(std::move(s));
        return;
    }
    std::sort(images.begin(), images.end());
    size_t before = sources_.size();
    for (auto& p : images)
        if (sources_.size() == before) addImage(p.string());
    if (depth < 2) {
        std::sort(subdirs.begin(), subdirs.end());
        for (auto& d : subdirs) addFolder(d.string(), depth + 1);
    }
}

bool GameData::addImage(const std::string& path) {
    fs::path file(path);
    if (upper(file.extension().string()) == ".CUE" && !readCue(fs::path(path), file)) return false;
    auto image = std::make_unique<Image>();
    if (!image->open(file) || !image->files.count(MARK)) return false;
    auto s = std::make_unique<Source>();
    s->name = path;
    s->image = std::move(image);
    sources_.push_back(std::move(s));
    return true;
}

bool GameData::addRoot(const std::string& path) {
    std::error_code ec;
    size_t before = sources_.size();
    if (fs::is_directory(path, ec))
        addFolder(path, 0);
    else
        addImage(path);
    return sources_.size() > before;
}

bool GameData::load(const std::string& name, Bytes& out) const {
    std::string key = upper(name);
    for (auto& s : sources_) {
        if (s->image) {
            auto it = s->image->files.find(key);
            if (it != s->image->files.end() && s->image->readFile(it->second, out)) return true;
        } else if (auto it = s->files.find(key); it != s->files.end()) {
            DiskFile f(it->second);
            if (!f.ok()) continue;
            out.resize(f.size());
            if (f.read(0, out.data(), f.size()) == f.size()) return true;
        }
    }
    out.clear();
    return false;
}

bool GameData::exists(const std::string& name) const {
    std::string key = upper(name);
    for (auto& s : sources_)
        if (s->image ? s->image->files.count(key) : s->files.count(key)) return true;
    return false;
}

std::vector<std::string> GameData::list(const std::string& prefix) const {
    std::string key = upper(prefix);
    std::set<std::string> found;
    auto add = [&](const auto& files) {
        for (auto it = files.lower_bound(key); it != files.end() && it->first.starts_with(key); ++it) found.insert(it->first);
    };
    for (auto& s : sources_) {
        if (s->image) add(s->image->files);
        else add(s->files);
    }
    return {found.begin(), found.end()};
}

std::string GameData::describe() const {
    std::string out;
    for (auto& s : sources_) out += s->name + "\n";
    return out;
}
