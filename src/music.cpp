#include "music.h"

#include "opl.h"

std::unique_ptr<MusicSynth> makeFmSynth(const GameData& d) {
    Bytes bank;
    if (!d.load("FOREST/AUDIO/SAMPLE.OPL", bank)) return nullptr;
    auto synth = std::make_unique<OplSynth>(OplSynth::Chip::Opl3);
    synth->setBank(bank);
    return synth;
}

void Music::setSynth(std::unique_ptr<MusicSynth> synth, bool fm) {
    tune_.reset();
    synth_ = std::move(synth);
    fm_ = fm;
    if (synth_) openSynth(*synth_);
    if (synth_ && fm_ && !bank_.empty()) synth_->setBank(bank_);
}

void Music::setVolume(int v) {
    volume_ = v * 127 / 100;
    if (tune_) tune_->setMasterVolume(volume_);
}

void Music::play(const Bytes& file) {
    stop();
    if (!synth_) return;
    tune_ = std::make_unique<XmiSequencer>(*synth_);
    tune_->setMasterVolume(volume_);
    const int first = fm_ && XmiSequencer::sequenceCount(file) > 1;
    if (tune_->load(file, first)) tune_->start();
    else tune_.reset();
}

void Music::playParts(const Bytes& file, int part) {
    stop();
    part_ = part;
    wanted_ = 0;
    ending_ = No;
    if (!synth_) return;
    tune_ = std::make_unique<XmiSequencer>(*synth_);
    tune_->setMasterVolume(volume_);
    if (!tune_->load(file, 0)) {
        tune_.reset();
        return;
    }
    tune_->onTrigger = [this](int, int value) { atPlace(value); };
    tune_->start();
    tune_->branch(part);
}

void Music::endAfter(int partA, int partB) {
    last_[0] = partA;
    last_[1] = partB;
    if (ending_ == No) ending_ = Soon;
}

void Music::atPlace(int value) {
    if (wanted_ == 0) return;
    if (ending_ == Soon && (part_ == last_[0] || part_ == last_[1])) {
        tune_->end();
        ending_ = Ended;
    } else if (value != 0 || (wanted_ < 0 && -wanted_ != part_)) {
        part_ = wanted_ < 0 ? -wanted_ : wanted_;
        tune_->branch(part_);
    }
}

void Music::setBank(const Bytes& bank) {
    stop();
    tune_.reset();
    bank_ = bank;
    if (!synth_ || !fm_) return;
    openSynth(*synth_);  // forgets the instruments it has
    synth_->setBank(bank);
}

void Music::fade(int ms) {
    if (tune_) tune_->setVolume(0, ms);
}

void Music::stop() {
    if (tune_) tune_->end();
}

void Music::render(int16_t* stereo, int n) {
    if (tune_) tune_->render(stereo, n);
    else if (synth_) synth_->render(stereo, n);
}
