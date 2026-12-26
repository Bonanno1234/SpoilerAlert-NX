#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include "wad.h"

struct DecodedSound {
    std::vector<int16_t> pcm; // interleaved stereo 48kHz
    bool loaded = false;
};

struct ActiveVoice {
    int sound_id = -1;
    size_t pos = 0; // in stereo frames
    bool loop = false;
    float gain = 1.0f;
    bool is_music = false;
    bool active = false;
};

class AudioSystem {
public:
    bool init(const WadFile& wad, const std::string& data_root);
    void shutdown();
    void update(); // call once per frame on Switch to feed audout

    int play_sound(int sound_id, bool loop = false, float gain = 1.0f);
    void play_music(int sound_id, bool loop = true);
    void stop_sound(int sound_id);
    void stop_music();
    void stop_all();
    bool is_playing(int sound_id) const;
    bool is_music_playing() const;
    void set_master_gain(float gain);

private:
    const WadFile* wad_ptr = nullptr;
    std::string data_dir;
    std::vector<DecodedSound> cache;
    std::vector<ActiveVoice> voices;
    float master_gain = 1.0f;
    bool initialized = false;

    bool ensure_loaded(int sound_id);
    void mix_samples(int16_t* out_stereo, size_t frames);
};
