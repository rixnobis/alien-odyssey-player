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
