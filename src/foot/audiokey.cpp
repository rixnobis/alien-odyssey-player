#include "audiokey.h"

#include <algorithm>

#include "panel.h"

namespace foot {

namespace {

constexpr int X = 112, Y = 56;  // of the key on the screen
// Sprites: the key, its notes, the frame around the selected one, three kinds of lamps, the notes of a tune
constexpr int KEY = 0x25c, OWNED = 0x25d, FRAME = 0x263, LAMP = 0x269, LAMP_LIT = 0x26d, LAMP_GREEN = 0x271, NOTE = 0x275;
// Where they are on the key: a pair of i16 for each.
constexpr uint32_t OWNED_AT = 0xc6658, FRAME_AT = 0xc6670, LAMP_AT = 0xc6688, TUNE_AT = 0xc6698, PLAYED_AT = 0xc66a8;
constexpr int SOUND = 0x6b;  // of the first note
constexpr int CLOSED = 0, LOCKED = 5;  // states of a door
constexpr int BEAT = 8, HUM_BEAT = 10;  // pictures

}  // namespace

AudioKey::AudioKey(World& w) : world_(w) {}

// ---- at the door ----

void AudioKey::hum() {
    if (!touched || touchedColour->state != LOCKED) {
        humming_ = pause_ = 0;
        hummer_ = touched;
    } else if (humming_ == 0) {
        if (touched == hummer_) return;
        humming_ = touchedColour->code;
        pause_ = HUM_BEAT;
        hummer_ = touched;
    } else if (pause_ > 0) {
        pause_--;
    } else {
        int unit = 1;
        while (humming_ > unit * 10 && unit < 1000) unit *= 10;
        world_.sound(SOUND - 1 + humming_ / unit);
        humming_ = unit == 1 ? 0 : humming_ % unit;
        pause_ = HUM_BEAT;
    }
}

// ---- on the screen ----

void AudioKey::open() {
    on = held = true;
    door_ = nullptr;
    if (!touched) return;
    door_ = touchedColour;
    code_ = door_->code;
}

void AudioKey::close() { on = started_ = false; }

void AudioKey::start() {
    started_ = true;
    length_ = 1;
    tune_.fill(-1);
    if (code_ > 0) {
        length_ = 0;
        int left = code_;
        for (int unit : {1000, 100, 10}) {
            if (left <= unit) continue;
            tune_[(size_t)length_++] = left / unit - 1;
            left %= unit;
        }
        tune_[(size_t)length_++] = left - 1;
        end_ = length_ * BEAT + BEAT;
        time_ = 0;
        heard_ = -1;
    } else {
        code_ = 0;
    }
    result_ = Open;
    notes_ = 0;
    world_.readPointer();
    world_.pointerX = 0xa0;
}

void AudioKey::part(Canvas& c, int sprite, uint32_t places, int i) {
    const Program& p = world_.program;
    c.draw(world_.panel->sprites.at(sprite + i), X + p.shortAt(places, i * 2), Y + p.shortAt(places, i * 2 + 1));
}

void AudioKey::drawKey(Canvas& c) {
    c.draw(world_.panel->sprites.at(KEY), X, Y);
    for (int i = 0; i < NOTES; i++)
        if (world_.player.items >> i & 1) part(c, OWNED, OWNED_AT, i);
    part(c, FRAME, FRAME_AT, selected_);
    const int done = result_ == Open ? notes_ : result_ == Right ? length_ : right_;
    for (int i = 0; i < length_; i++) {
        const bool judged = result_ != Open;
        part(c, i < done ? judged ? LAMP_GREEN : LAMP_LIT : judged ? LAMP_LIT : LAMP, LAMP_AT, i);
    }
    if (code_) drawTune(c);
    const Program& p = world_.program;
    for (int i = 0; i < notes_; i++)
        c.draw(world_.panel->sprites.at(NOTE + played_[(size_t)i]), X + p.shortAt(PLAYED_AT, i * 2),
               Y + p.shortAt(PLAYED_AT, i * 2 + 1));
}

// The door plays its tune once more.
void AudioKey::drawTune(Canvas& c) {
    const int now = time_ / BEAT - 1;
    if (now >= 0 && now < LONGEST && tune_[(size_t)now] >= 0) {
        const Program& p = world_.program;
        const int note = tune_[(size_t)now];
        c.draw(world_.panel->sprites.at(NOTE + note), X + p.shortAt(TUNE_AT, now * 2), Y + p.shortAt(TUNE_AT, now * 2 + 1));
        if (now > heard_) {
            world_.sound(SOUND + note);
            heard_ = now;
        }
    }
    if (time_ < end_) time_++;
}

void AudioKey::play() {
    if (result_ == Wrong) {
        result_ = Open;
        notes_ = 0;
    }
    if (!(world_.player.items >> selected_ & 1)) return;
    if (!code_) {
        notes_ = 1;
        played_[0] = selected_;
        world_.sound(SOUND + selected_);
        judge_ = 6;
    } else if (notes_ < length_) {
        played_[(size_t)notes_++] = selected_;
        world_.sound(SOUND + selected_);
        if (notes_ == length_) judge_ = 8;
    }
    heldKey_ = USE;
}

void AudioKey::judge() {
    if (!code_) {
        notes_ = 0;
        return;
    }
    right_ = 0;
    for (size_t i = 0; i < (size_t)length_; i++) right_ += played_[i] == tune_[i];
    result_ = right_ == length_ ? Right : Wrong;
    if (result_ == Wrong) return;
    leave_ = 8;
    if (door_) door_->state = CLOSED;
}

int AudioKey::stepsToNote() const {
    if (!on || !started_ || !code_ || time_ != end_ || heldKey_ || judge_ || leave_ > 0 || result_ == Right) return -1;
    const int next = result_ == Wrong ? 0 : notes_;
    return next < length_ ? (tune_[(size_t)next] - selected_ + NOTES) % NOTES : -1;
}

// What is drawn comes before what is pressed.
void AudioKey::draw(Canvas& c) {
    if (!on) return;
    if (!started_) start();
    drawKey(c);
    if (heldKey_ || heldButton_) {
        if (heldKey_ && !world_.key((Key)heldKey_)) heldKey_ = 0;
        if (heldButton_) heldButton_ = world_.readPointer();
        if (heldKey_ || heldButton_) return;
    }
    // The key that opened it closes it; what was pressed in this picture still counts.
    if (world_.key(KEY_AUDIO) && !held) {
        held = true;
        close();
    } else if (!world_.key(KEY_AUDIO)) {
        held = false;
    }
    bool pressed = heldButton_ = world_.readPointer();
    int& x = world_.pointerX;
    if (world_.key(LEFT)) {
        x = 0x96;
        heldKey_ = LEFT;
    }
    if (world_.key(RIGHT)) {
        x = 0xaa;
        heldKey_ = RIGHT;
    }
    if (world_.key(USE)) pressed = true;
    if (x < 0x98) selected_ = selected_ == 0 ? NOTES - 1 : selected_ - 1;
    else if (x > 0xa8) selected_ = selected_ == NOTES - 1 ? 0 : selected_ + 1;
    if (x < 0x98 || x > 0xa8) x = 0xa0;
    if ((time_ == end_ || code_ == 0) && pressed) play();
    if (judge_ && --judge_ == 0) judge();
    if (--leave_ == 0) {
        notes_ = 0;
        code_ = -1;
        close();
    }
}

}  // namespace foot
