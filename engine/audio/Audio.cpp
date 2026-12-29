#include "engine/audio/Audio.hpp"

#include <AL/al.h>
#include <AL/alc.h>
#include <algorithm>
#include <cmath>
#include <map>
#include <sndfile.h>
#include <stdexcept>

namespace vaelith {
namespace {

float gain(float value) {
    return std::isfinite(value) ? std::clamp(value, 0.0f, 1.0f) : 0;
}

struct Device {
    ALCdevice* device = alcOpenDevice(nullptr);
    ALCcontext* context = device ? alcCreateContext(device, nullptr) : nullptr;

    bool activate() const {
        return context && (alcGetCurrentContext() == context || alcMakeContextCurrent(context));
    }

    ~Device() {
        if (context) {
            if (alcGetCurrentContext() == context)
                alcMakeContextCurrent(nullptr);
            alcDestroyContext(context);
        }
        if (device)
            alcCloseDevice(device);
    }
};

struct Buffer {
    ALuint handle = 0;
    ~Buffer() {
        if (handle)
            alDeleteBuffers(1, &handle);
    }
};

struct Voice {
    ALuint handle = 0;
    std::string clip;
    bool spatial = false;
    bool resume = false;
    ~Voice() {
        if (handle)
            alDeleteSources(1, &handle);
    }
};

void decode(Buffer& buffer, const fs::path& file, bool spatial) {
    SF_INFO format{};
    std::unique_ptr<SNDFILE, decltype(&sf_close)> input(sf_open(file.c_str(), SFM_READ, &format), sf_close);
    if (!input)
        throw std::runtime_error(sf_strerror(nullptr));
    if (format.channels != 1 && format.channels != 2)
        throw std::runtime_error("expected mono or stereo audio");
    constexpr sf_count_t maxSamples = 128 * 1024 * 1024;
    if (format.frames <= 0 || format.frames > maxSamples / format.channels || format.samplerate <= 0)
        throw std::runtime_error("empty, invalid or oversized clip");
    std::vector<short> samples(format.frames * format.channels);
    const auto frames = sf_readf_short(input.get(), samples.data(), format.frames);
    if (frames != format.frames)
        throw std::runtime_error("incomplete audio data");

    // OpenAL spatializes mono sources only. Keep stereo for non-spatial music.
    int channels = format.channels;
    if (spatial && channels == 2) {
        for (sf_count_t i = 0; i < frames; ++i)
            samples[i] = short((int(samples[2 * i]) + samples[2 * i + 1]) / 2);
        channels = 1;
    }
    alGenBuffers(1, &buffer.handle);
    alBufferData(buffer.handle, channels == 1 ? AL_FORMAT_MONO16 : AL_FORMAT_STEREO16, samples.data(),
                 ALsizei(frames * channels * sizeof(short)), format.samplerate);
    if (alGetError() != AL_NO_ERROR)
        throw std::runtime_error("OpenAL rejected audio buffer");
}

} // namespace

struct Audio::Impl {
    Scene& scene;
    fs::path assets;
    std::unique_ptr<Device> device;
    std::map<std::pair<fs::path, bool>, Buffer> buffers;
    std::map<Id, Voice> voices;
    float master = 1, music = 1, effects = 1;
    bool paused = false;

    Impl(Scene& scene, const fs::path& assets) : scene(scene), assets(assets) {}
    ~Impl() {
        if (device)
            device->activate();
    }

    bool activate() {
        if (!device) {
            device = std::make_unique<Device>();
            if (!device->activate()) {
                warn("Audio unavailable. Check the OpenAL output device.");
                return false;
            }
            alDistanceModel(AL_INVERSE_DISTANCE_CLAMPED);
        }
        return device->activate();
    }

    ALuint load(const AudioSource& source) {
        auto file = assetPath(assets, source.clip);
        if (file.empty())
            throw std::runtime_error("invalid asset path");
        auto key = std::pair{file, source.spatial};
        auto [it, inserted] = buffers.try_emplace(key);
        if (inserted) {
            try {
                decode(it->second, file, source.spatial);
            } catch (...) {
                buffers.erase(it);
                throw;
            }
        }
        return it->second.handle;
    }

    void updateVoice(Voice& voice, const Entity& entity) {
        if (!voice.handle)
            return;
        const auto& source = *entity.audio;
        alSourcef(voice.handle, AL_GAIN, gain(source.volume) * (source.music ? music : effects));
        alSourcei(voice.handle, AL_LOOPING, source.loop ? AL_TRUE : AL_FALSE);
        alSourcei(voice.handle, AL_SOURCE_RELATIVE, source.spatial ? AL_FALSE : AL_TRUE);
        const glm::vec3 position = source.spatial ? glm::vec3(scene.world(entity.id)[3]) : glm::vec3(0);
        alSource3f(voice.handle, AL_POSITION, position.x, position.y, position.z);
    }

    void play(const Entity& entity, Voice& voice) {
        const auto& source = *entity.audio;
        if (source.clip.empty() || !activate())
            return;
        if (!voice.handle) {
            try {
                const ALuint buffer = load(source);
                alGenSources(1, &voice.handle);
                alSourcei(voice.handle, AL_BUFFER, ALint(buffer));
                if (alGetError() != AL_NO_ERROR) {
                    if (voice.handle)
                        alDeleteSources(1, &voice.handle);
                    voice.handle = 0;
                    throw std::runtime_error("OpenAL could not allocate a source");
                }
            } catch (const std::exception& e) {
                error("Audio " + source.clip + ": " + e.what());
                return;
            }
        }
        updateVoice(voice, entity);
        alSourceRewind(voice.handle);
        voice.resume = paused;
        if (!paused)
            alSourcePlay(voice.handle);
    }

    void listener() {
        Id id = scene.cameraId();
        for (const auto& [key, entity] : scene.entities) {
            if (entity.listener) {
                id = key;
                break;
            }
        }
        const auto transform = id ? scene.world(id) : glm::mat4(1);
        glm::vec3 position = transform[3];
        glm::vec3 front = -glm::vec3(transform[2]);
        glm::vec3 up = transform[1];
        if (glm::length(front) > 0 && glm::length(up) > 0) {
            front = glm::normalize(front);
            up = glm::normalize(up);
            const ALfloat orientation[] = {front.x, front.y, front.z, up.x, up.y, up.z};
            alListenerfv(AL_ORIENTATION, orientation);
        }
        alListener3f(AL_POSITION, position.x, position.y, position.z);
        alListenerf(AL_GAIN, master);
    }

    void sync() {
        if (device)
            device->activate();
        std::erase_if(voices, [&](const auto& entry) {
            const auto* entity = scene.find(entry.first);
            return !entity || !entity->audio || entity->audio->clip != entry.second.clip ||
                   entity->audio->spatial != entry.second.spatial;
        });
        for (const auto& entity : scene.with(&Entity::audio)) {
            const auto& source = *entity.audio;
            auto [it, inserted] = voices.try_emplace(entity.id);
            Voice& voice = it->second;
            if (inserted) {
                voice.clip = source.clip;
                voice.spatial = source.spatial;
                if (source.playOnStart)
                    play(entity, voice);
            } else {
                updateVoice(voice, entity);
            }
        }
        if (device && device->activate())
            listener();
    }
};

Audio::Audio(Scene& scene, const fs::path& assets) : impl(std::make_unique<Impl>(scene, assets)) {}
Audio::~Audio() = default;
void Audio::sync() {
    impl->sync();
}

void Audio::play(Id id) {
    auto* entity = impl->scene.find(id);
    if (!entity || !entity->audio)
        return;
    auto& source = *entity->audio;
    auto it = impl->voices.find(id);
    if (it != impl->voices.end() &&
        (it->second.clip != source.clip || it->second.spatial != source.spatial)) {
        if (impl->device)
            impl->device->activate();
        impl->voices.erase(it);
    }
    auto& voice = impl->voices[id];
    voice.clip = source.clip;
    voice.spatial = source.spatial;
    impl->play(*entity, voice);
    if (impl->device && impl->device->activate())
        impl->listener();
}

void Audio::stop(Id id) {
    auto it = impl->voices.find(id);
    if (it == impl->voices.end() || !it->second.handle || !impl->activate())
        return;
    it->second.resume = false;
    alSourceStop(it->second.handle);
}

void Audio::pause(bool paused) {
    if (impl->paused == paused)
        return;
    impl->paused = paused;
    if (!impl->device || !impl->device->activate())
        return;
    for (auto& [id, voice] : impl->voices) {
        if (!voice.handle)
            continue;
        if (paused) {
            ALint state = AL_STOPPED;
            alGetSourcei(voice.handle, AL_SOURCE_STATE, &state);
            voice.resume = state == AL_PLAYING;
            if (voice.resume)
                alSourcePause(voice.handle);
        } else if (voice.resume) {
            alSourcePlay(voice.handle);
            voice.resume = false;
        }
    }
}

void Audio::volumes(float master, float music, float effects) {
    impl->master = gain(master);
    impl->music = gain(music);
    impl->effects = gain(effects);
    if (impl->device)
        impl->sync();
}

} // namespace vaelith
