#include "audio.h"
#include <cstdio>
#include <cstring>
#include <cmath>
#include <algorithm>

#ifdef __SWITCH__
#include <switch.h>
#endif

// Include stb_vorbis implementation directly here (single TU)
#define STB_VORBIS_NO_PUSHDATA_API
#include "../third_party/stb_vorbis.c"

static constexpr int OUT_RATE = 48000;
static constexpr size_t MIX_FRAMES = 1600; // ~33.3ms (matches 30 FPS)

#ifdef __SWITCH__
static constexpr int NUM_AUDOUT_BUFS = 2;
static AudioOutBuffer g_aud_bufs[NUM_AUDOUT_BUFS];
static int16_t* g_aud_mem[NUM_AUDOUT_BUFS] = {nullptr, nullptr};
static bool g_aud_queued[NUM_AUDOUT_BUFS] = {false, false};
static bool g_audout_ok = false;
#endif

static void resample_to_48k_stereo(const int16_t* src, size_t src_frames, int src_ch, int src_rate, std::vector<int16_t>& dst) {
    if (src_frames == 0 || src_rate <= 0 || src_ch <= 0) return;
    double ratio = (double)src_rate / (double)OUT_RATE;
    size_t dst_frames = (size_t)std::ceil((double)src_frames / ratio);
    dst.resize(dst_frames * 2);
    for (size_t i = 0; i < dst_frames; i++) {
        double spos = i * ratio;
        size_t idx = (size_t)spos;
        if (idx >= src_frames) idx = src_frames - 1;
        int16_t l = src[idx * src_ch];
        int16_t r = (src_ch >= 2) ? src[idx * src_ch + 1] : l;
        dst[i * 2 + 0] = l;
        dst[i * 2 + 1] = r;
    }
}

static bool decode_wav(const uint8_t* buf, size_t len, std::vector<int16_t>& out) {
    if (len < 44 || std::memcmp(buf, "RIFF", 4) != 0 || std::memcmp(buf + 8, "WAVE", 4) != 0) return false;
    uint16_t fmt = 0, ch = 1, bits = 16;
    uint32_t rate = 44100;
    const uint8_t* pcm_ptr = nullptr;
    uint32_t pcm_len = 0;

    size_t pos = 12;
    while (pos + 8 <= len) {
        uint32_t csz;
        std::memcpy(&csz, buf + pos + 4, 4);
        if (std::memcmp(buf + pos, "fmt ", 4) == 0 && pos + 8 + 16 <= len) {
            std::memcpy(&fmt,  buf + pos + 8,  2);
            std::memcpy(&ch,   buf + pos + 10, 2);
            std::memcpy(&rate, buf + pos + 12, 4);
            std::memcpy(&bits, buf + pos + 22, 2);
        } else if (std::memcmp(buf + pos, "data", 4) == 0) {
            pcm_ptr = buf + pos + 8;
            pcm_len = std::min<uint32_t>(csz, (uint32_t)(len - (pos + 8)));
        }
        pos += 8 + csz + (csz & 1);
    }
    if (fmt != 1 || !pcm_ptr || pcm_len == 0) return false;

    std::vector<int16_t> tmp;
    size_t frames = 0;
    if (bits == 16) {
        frames = pcm_len / (2 * ch);
        tmp.resize(frames * ch);
        std::memcpy(tmp.data(), pcm_ptr, frames * ch * 2);
    } else if (bits == 8) {
        frames = pcm_len / ch;
        tmp.resize(frames * ch);
        for (size_t i = 0; i < frames * ch; i++) {
            tmp[i] = (int16_t)(((int)pcm_ptr[i] - 128) << 8);
        }
    } else {
        return false;
    }
    resample_to_48k_stereo(tmp.data(), frames, ch, (int)rate, out);
    return !out.empty();
}

static bool decode_ogg(const uint8_t* buf, size_t len, std::vector<int16_t>& out) {
    int ch = 0, rate = 0;
    short* decoded = nullptr;
    int samples = stb_vorbis_decode_memory(buf, (int)len, &ch, &rate, &decoded);
    if (samples <= 0 || !decoded) return false;
    resample_to_48k_stereo(decoded, (size_t)samples, ch, rate, out);
    std::free(decoded);
    return !out.empty();
}

bool AudioSystem::init(const WadFile& wad, const std::string& data_root) {
    wad_ptr = &wad;
    data_dir = data_root;
    cache.assign(wad.sounds.size(), {});
    voices.clear();
    initialized = true;

#ifdef __SWITCH__
    if (R_SUCCEEDED(audoutInitialize()) && R_SUCCEEDED(audoutStartAudioOut())) {
        g_audout_ok = true;
        size_t bytes = MIX_FRAMES * 2 * sizeof(int16_t);
        size_t aligned = (bytes + 0xFFF) & ~0xFFF;
        for (int i = 0; i < NUM_AUDOUT_BUFS; i++) {
            g_aud_mem[i] = (int16_t*)aligned_alloc(0x1000, aligned);
            std::memset(g_aud_mem[i], 0, aligned);
            g_aud_bufs[i].next = nullptr;
            g_aud_bufs[i].buffer = g_aud_mem[i];
            g_aud_bufs[i].buffer_size = aligned;
            g_aud_bufs[i].data_size = bytes;
            g_aud_bufs[i].data_offset = 0;
            audoutAppendAudioOutBuffer(&g_aud_bufs[i]);
            g_aud_queued[i] = true;
        }
    }
#endif
    return true;
}

void AudioSystem::shutdown() {
#ifdef __SWITCH__
    if (g_audout_ok) {
        audoutStopAudioOut();
        audoutExit();
        for (int i = 0; i < NUM_AUDOUT_BUFS; i++) {
            if (g_aud_mem[i]) { std::free(g_aud_mem[i]); g_aud_mem[i] = nullptr; }
        }
        g_audout_ok = false;
    }
#endif
    cache.clear();
    voices.clear();
    initialized = false;
}

bool AudioSystem::ensure_loaded(int sound_id) {
    if (!wad_ptr || sound_id < 0 || sound_id >= (int)wad_ptr->sounds.size()) return false;
    if (cache[sound_id].loaded) return !cache[sound_id].pcm.empty();
    cache[sound_id].loaded = true;

    const WadSound& s = wad_ptr->sounds[sound_id];
    if (s.audio_id >= 0 && s.audio_id < (int)wad_ptr->audo.size()) {
        const WadAudioData& ad = wad_ptr->audo[s.audio_id];
        if (ad.offset + ad.length <= wad_ptr->raw.size()) {
            const uint8_t* ptr = wad_ptr->raw.data() + ad.offset;
            if (ad.length >= 4 && std::memcmp(ptr, "RIFF", 4) == 0) {
                decode_wav(ptr, ad.length, cache[sound_id].pcm);
            } else if (ad.length >= 4 && std::memcmp(ptr, "OggS", 4) == 0) {
                decode_ogg(ptr, ad.length, cache[sound_id].pcm);
            }
        }
    } else if (!s.filename.empty()) {
        std::string fpath = data_dir + "/" + s.filename;
        FILE* f = std::fopen(fpath.c_str(), "rb");
        if (f) {
            std::fseek(f, 0, SEEK_END);
            long sz = std::ftell(f);
            std::fseek(f, 0, SEEK_SET);
            if (sz > 0) {
                std::vector<uint8_t> buf((size_t)sz);
                if (std::fread(buf.data(), 1, buf.size(), f) == buf.size()) {
                    if (buf.size() >= 4 && std::memcmp(buf.data(), "OggS", 4) == 0) {
                        decode_ogg(buf.data(), buf.size(), cache[sound_id].pcm);
                    } else if (buf.size() >= 4 && std::memcmp(buf.data(), "RIFF", 4) == 0) {
                        decode_wav(buf.data(), buf.size(), cache[sound_id].pcm);
                    }
                }
            }
            std::fclose(f);
        }
    }
    return !cache[sound_id].pcm.empty();
}

int AudioSystem::play_sound(int sound_id, bool loop, float gain) {
    if (!initialized || !ensure_loaded(sound_id)) return -1;
    // Limit simultaneous voices
    if (voices.size() > 32) {
        voices.erase(std::remove_if(voices.begin(), voices.end(),
            [](const ActiveVoice& v){ return !v.active; }), voices.end());
    }
    ActiveVoice v;
    v.sound_id = sound_id;
    v.pos = 0;
    v.loop = loop;
    v.gain = gain * wad_ptr->sounds[sound_id].volume;
    v.is_music = false;
    v.active = true;
    voices.push_back(v);
    return sound_id;
}

void AudioSystem::play_music(int sound_id, bool loop) {
    stop_music();
    if (!initialized || !ensure_loaded(sound_id)) return;
    ActiveVoice v;
    v.sound_id = sound_id;
    v.pos = 0;
    v.loop = loop;
    v.gain = wad_ptr->sounds[sound_id].volume;
    v.is_music = true;
    v.active = true;
    voices.push_back(v);
}

void AudioSystem::stop_sound(int sound_id) {
    for (auto& v : voices) {
        if (v.sound_id == sound_id) v.active = false;
    }
}

void AudioSystem::stop_music() {
    for (auto& v : voices) {
        if (v.is_music) v.active = false;
    }
}

void AudioSystem::stop_all() {
    voices.clear();
}

bool AudioSystem::is_playing(int sound_id) const {
    for (const auto& v : voices) {
        if (v.active && v.sound_id == sound_id) return true;
    }
    return false;
}

bool AudioSystem::is_music_playing() const {
    for (const auto& v : voices) {
        if (v.active && v.is_music) return true;
    }
    return false;
}

void AudioSystem::set_master_gain(float gain) {
    master_gain = std::clamp(gain, 0.0f, 2.0f);
}

void AudioSystem::mix_samples(int16_t* out_stereo, size_t frames) {
    std::vector<int32_t> acc(frames * 2, 0);
    for (auto& v : voices) {
        if (!v.active || v.sound_id < 0 || v.sound_id >= (int)cache.size()) continue;
        const auto& pcm = cache[v.sound_id].pcm;
        size_t total_frames = pcm.size() / 2;
        if (total_frames == 0) { v.active = false; continue; }
        float g = v.gain * master_gain;
        for (size_t i = 0; i < frames; i++) {
            if (v.pos >= total_frames) {
                if (v.loop) v.pos = 0;
                else { v.active = false; break; }
            }
            acc[i * 2 + 0] += (int32_t)(pcm[v.pos * 2 + 0] * g);
            acc[i * 2 + 1] += (int32_t)(pcm[v.pos * 2 + 1] * g);
            v.pos++;
        }
    }
    for (size_t i = 0; i < frames * 2; i++) {
        out_stereo[i] = (int16_t)std::clamp(acc[i], -32768, 32767);
    }
}

void AudioSystem::update() {
#ifdef __SWITCH__
    if (!g_audout_ok) return;
    AudioOutBuffer* released = nullptr;
    u32 count = 0;
    while (R_SUCCEEDED(audoutGetReleasedAudioOutBuffer(&released, &count)) && released && count > 0) {
        mix_samples((int16_t*)released->buffer, MIX_FRAMES);
        audoutAppendAudioOutBuffer(released);
    }
#endif
}
