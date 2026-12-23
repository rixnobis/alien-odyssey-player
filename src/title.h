// The title of the 3D library between the logos and the opening film: a ball falls, circles the word while it pulls it
// up, and comes towards the viewer.
#pragma once
#include <vector>

#include "foot/mesh.h"
#include "foot/render.h"
#include "stage.h"

class Title : public Stage {
  public:
    static constexpr const char* PROGRAM = "INTRO.EXE";
    Title(Host& host, const Settings& settings);
    bool run();  // false when the player skipped it

  private:
    std::vector<foot::TextureMap> pictures_;
    foot::Material materials_[2];
    foot::Mesh wordMesh_, ballMesh_;
    foot::Renderer renderer_;
    std::vector<uint16_t> depth_;

    // Each hangs on the one before it: the place of it all, the circle around the word, the ball on the circle.
    foot::Instance all_, word_, circle_, ball_;

    // How far it is, in degrees. The original counts so, too, and cuts what does not fit an angle.
    float ballTurn_ = 0, wordRise_ = 0;
    foot::Vector ballPlace_;

    const foot::TextureMap& pictureOf(const std::string& name) const;
    void loadMaterial(foot::Material& m, uint32_t from);
    void loadMesh(foot::Mesh& to, const std::vector<foot::NamedMesh>& from, const std::string& name);
    void fall();
    void circle(float step);
    void grow();
    bool show();  // false when the player wants to go on
};
