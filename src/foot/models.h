// The 3D models of the parts on foot, BRENDER/NAME.PIX, .MAT, .DAT and .AN2, and their animations. A body is a number of
// stiff parts; every picture of an animation says for each part where it is, without anything in between.
#pragma once
#include <memory>
#include <string>
#include <vector>

#include "../data.h"
#include "fixed.h"

namespace foot {

struct TextureMap;
struct Mesh;      // points and triangles of one part
struct Material;  // how a surface takes the light, and its picture

enum class Models : uint8_t {  // as in the program's list
    Effects, Explode, ExplodeTop, Sparks, Psaph, StaffWorker, Incapacitator, Lizard, Soldier, Weapons,
    Weapons2, Spit, Pod, GoldGlobe, PurpleGlobe, GoldHeal, PurpleHeal, AudioKey, Centurian, BaseLeader, Blood,
    Rocket, Cartridges, Hands, Blue, Escort, DakMaster, Shield, Mines, IncapGunner, Boss, Arrow, COUNT
};

struct Node {
    Matrix matrix;
    const Mesh* mesh = nullptr;
    const Material* material = nullptr;  // for faces that have none of their own
    bool shown = true;
    int style = 0;  // 0 filled, 3 only the edges
    const Node* parent = nullptr;  // of a part: the root of its body
};

// What the bits of a picture of an animation mean.
enum Event : uint8_t {
    LEFT_FOOT = 1, RIGHT_FOOT = 2, SHOOT = 4, IN_THE_AIR = 8, SHOOT_2 = 0x10, TAKE = 0x20, SOUND_A = 0x40, SOUND_B = 0x80
};

struct Step {
    Fix x = 0, z = 0;              // how far the body moves in this picture, in its own directions
    Fix aroundX = 0, aroundZ = 0;  // the foot it stands on
    uint8_t events = 0;
};

struct ModelSet;

// One body, or a shot, or an effect.
struct Instance {
    const ModelSet* set = nullptr;
    int animation = 0;
    int frame = -1;  // the next one to show
    Node root;       // draws nothing itself as a rule; the parts hang on it
    std::vector<Node> parts;
    std::vector<size_t> order;       // in which the parts are drawn, those that are not shown too
    std::vector<Instance*> carried;  // what hangs on the root of this one, drawn before the parts
    bool taken = false;

    void start(int number, int from = 0);
    bool atEnd() const;  // all pictures of the animation were shown
    int length() const;  // how many pictures it has
    // Shows the next picture; starts again after the last one.
    Step step();
    Node* part(const char* name);  // or null
    void showPart(size_t part);    // one that was hidden is drawn before all others from now on
    void showOnly(int part);
};

class ModelStore {
  public:
    ModelStore();
    ~ModelStore();
    // Throws std::runtime_error with the name of a file that is missing. The palette and the shade table come with it.
    void load(const GameData& d);

    // A body to use; it is not in the picture before show(). The place in the picture's order is that of show().
    Instance* take(Models kind);
    // What was shown last is drawn first, and in front where two things are equally far away the later one wins. All
    // shots and explosions are drawn before the bodies.
    void show(Instance& i);
    void showEffect(Instance& i);
    void showOn(Instance& i, Instance& body);  // it goes where the body goes; its matrix is seen from there
    void hide(Instance& i);      // out of the picture for now
    void release(Instance*& i);  // out of the picture, to be used again; sets the pointer to null
    void releaseAll();

    const std::vector<Instance*>& shown() const { return shown_; }  // in the order they are drawn
    const Material* material(Models kind, int number) const;
    // Gives a material, by its name, another picture, by its name.
    void setTexture(const char* material, const char* map);

    const uint8_t* palette() const { return palette_.data(); }  // 128 colours, 8 bits each of red, green, blue
    const uint8_t* shades() const { return shades_.data(); }    // 64 rows of 256
    static Matrix toWorld(const Node& n);  // of a part with its body, or of a root

  private:
    std::vector<std::unique_ptr<ModelSet>> sets_;
    std::vector<std::unique_ptr<Instance>> all_;
    std::vector<Instance*> effects_, bodies_, shown_;
    Bytes palette_, shades_;
    int age_ = 0, rank_ = 0;  // of the set and the material that was loaded last

    std::vector<ModelSet*> loaded() const;
    const TextureMap* findMap(const std::string& name) const;  // names in capital letters
    Material* findMaterial(const std::string& name) const;
    void open(ModelSet& s);
    void closeUnused();
    Instance& make(ModelSet& s);
    void remove(Instance& i);
    void collect();
};

}  // namespace foot
