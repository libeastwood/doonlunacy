#include "SoundPlayer.h"
#include "GameData.h"

#include <SDL3pp/SDL3pp_mixer.h>
#include <eastwood/AdlFile.h>
#include <eastwood/adl/emuopl.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdlib>
#include <iterator>
#include <stdexcept>
#include <vector>

namespace {

constexpr int sampleRate = 22050;
constexpr int channelCount = 2;
constexpr int maxVolume = 128;
constexpr int bufferFrames = 512;
constexpr SDL::AudioSpec musicSpec{SDL::AUDIO_S16, channelCount, sampleRate};

float gain(int volume)
{
    return static_cast<float>(std::clamp(volume, 0, maxVolume)) / maxVolume;
}

SDL::Audio loadMidi(SDL::MixerRef mixer, std::istream& data)
{
    const std::string bytes(std::istreambuf_iterator<char>{data}, {});
    auto stream = SDL::IOStream::FromConstMem(bytes);
    SDL::Properties options;
    options.Set(MIX_PROP_AUDIO_LOAD_IOSTREAM_POINTER, static_cast<void*>(stream.get()));
    options.Set(MIX_PROP_AUDIO_LOAD_PREFERRED_MIXER_POINTER, static_cast<void*>(mixer.get()));
    if (const auto* config = std::getenv("TIMIDITY_CFG"); config && *config)
        options.Set(MIX_PROP_AUDIO_DECODER_STRING, "TIMIDITY");
    return SDL::Audio(options);
}

struct MixerSubsystem {
    MixerSubsystem() { SDL::MIX::Init(); }
    ~MixerSubsystem() { SDL::MIX::Quit(); }
};

class AdlStream {
public:
    AdlStream(std::istream& data, int track)
    {
        if (!player_.load(data))
            throw std::runtime_error("Could not load the ADL track");
        // Keep the emulator's scratch allocation off the mixer thread.
        std::array<int16_t, bufferFrames * channelCount> scratch;
        opl_.update(scratch.data(), bufferFrames);
        player_.rewind(track);
        stream_.SetGetCallback(fill, this);
    }

    SDL::AudioStreamRef stream() { return stream_; }

private:
    static void SDLCALL fill(void* userdata, SDL_AudioStream* stream,
                             int additional, int) noexcept
    {
        auto& self = *static_cast<AdlStream*>(userdata);
        constexpr int frameBytes = sizeof(int16_t) * channelCount;
        std::array<int16_t, bufferFrames * channelCount> buffer;
        while (additional > 0) {
            const int frames = std::min(bufferFrames, 1 + (additional - 1) / frameBytes);
            self.render(buffer.data(), frames);
            if (!SDL_PutAudioStreamData(stream, buffer.data(), frames * frameBytes))
                return;
            additional -= frames * frameBytes;
        }
    }

    void render(int16_t* samples, int frames)
    {
        // Keep the ADL clock in units of one sample times the 72 Hz tick rate.
        const int ticksPerSecond = static_cast<int>(player_.getrefresh());
        while (frames > 0) {
            if (untilTick_ <= 0) {
                player_.update();
                untilTick_ += sampleRate;
            }
            const int count = std::min(frames, (untilTick_ + ticksPerSecond - 1) / ticksPerSecond);
            opl_.update(samples, count);
            samples += count * channelCount;
            frames -= count;
            untilTick_ -= count * ticksPerSecond;
        }
    }

    eastwood::CEmuopl opl_{sampleRate, true, true};
    eastwood::CadlPlayer player_{&opl_};
    int untilTick_ = sampleRate;
    SDL::AudioStream stream_{musicSpec, musicSpec};
};

}

struct SoundPlayer::Backend {
    MixerSubsystem subsystem;
    SDL::Mixer mixer{SDL::AUDIO_DEVICE_DEFAULT_PLAYBACK, musicSpec};
    std::unique_ptr<AdlStream> adl;
    SDL::Track music{mixer};
    std::vector<SDL::Track> channels;

    Backend()
    {
        constexpr int trackCount = 16;
        channels.reserve(trackCount);
        for (int i = 0; i < trackCount; ++i)
            channels.emplace_back(mixer);
    }
};

SoundPlayer::SoundPlayer() : audio_(std::make_unique<Backend>()) {}
SoundPlayer::~SoundPlayer() = default;

void SoundPlayer::changeEmuOpl(EMUOPL)
{
    stopMusic();
}

void SoundPlayer::playChunk(SoundPtr sound, int channel)
{
    auto* settings = Settings::Instance();
    if (!settings->GetSound() || !sound || !sound->size())
        return;

    auto& channels = audio_->channels;
    if (channel == -1) {
        const auto free = std::find_if(channels.begin() + 1, channels.end(),
                                       [](auto& track) { return !track.Playing(); });
        if (free == channels.end())
            return;
        channel = static_cast<int>(free - channels.begin());
    }
    if (channel < 0 || static_cast<std::size_t>(channel) >= channels.size())
        return;

    auto& track = channels[channel];
    const SDL::AudioSpec spec{SDL::AUDIO_S16LE, sound->channels(),
                             static_cast<int>(sound->frequency())};
    const SDL::Audio samples(audio_->mixer,
                            {static_cast<const void*>(*sound), sound->size()}, spec);
    track.Stop(0);
    track.SetAudio(samples);
    track.SetGain(gain(settings->m_sfxVolume));
    track.Play();
}

void SoundPlayer::playSound(std::string id)
{
    if (Settings::Instance()->GetSound())
        playChunk(DataCache::Instance()->getGameData(id)->getSound(), -1);
}

void SoundPlayer::playSound(SoundPtr sound, int channel)
{
    playChunk(std::move(sound), channel);
}

void SoundPlayer::stopSound(int channel)
{
    if (channel >= 0 && static_cast<std::size_t>(channel) < audio_->channels.size()) {
        auto& track = audio_->channels[channel];
        track.Stop(0);
        track.SetAudio(nullptr);
    }
}

void SoundPlayer::releaseFinishedSounds()
{
    for (auto& track : audio_->channels)
        if (track.GetAudio() && !track.Playing())
            track.SetAudio(nullptr);
}

void SoundPlayer::playMusic(MUSICTYPE type, uint16_t index)
{
    if (Settings::Instance()->GetMusic()) {
        const auto next = DataCache::Instance()->getMusic(type, index);
        playMusic(next.filename, next.track);
    }
}

void SoundPlayer::playMusic(std::string filename, uint16_t track)
{
    auto* settings = Settings::Instance();
    if (!settings->GetMusic())
        return;

    auto& file = ResMan::Instance()->getFile(filename);
    const auto dot = filename.rfind('.');
    auto extension = dot == std::string::npos ? std::string{} : filename.substr(dot);
    std::transform(extension.begin(), extension.end(), extension.begin(),
                   [](unsigned char c) { return std::tolower(c); });
    if (extension == ".mid" || extension == ".midi") {
        const auto midi = loadMidi(audio_->mixer, file);
        stopMusic();
        audio_->music.SetAudio(midi);
    } else {
        // The OPL emulator shares global state with the current track.
        stopMusic();
        audio_->adl = std::make_unique<AdlStream>(file, track);
        audio_->music.SetAudioStream(audio_->adl->stream());
    }
    audio_->music.SetGain(gain(settings->m_musicVolume));
    audio_->music.Play();
    m_currentSong = {std::move(filename), track};
}

song* SoundPlayer::getCurrentSong()
{
    return audio_->music.Playing() ? &m_currentSong : nullptr;
}

void SoundPlayer::stopMusic()
{
    audio_->music.Stop(0);
    audio_->music.SetAudioStream(nullptr);
    audio_->adl.reset();
}
