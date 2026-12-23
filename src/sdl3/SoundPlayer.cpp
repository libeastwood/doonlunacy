#include "SoundPlayer.h"
#include "GameData.h"

#include "MusicTrack.h"

#include <algorithm>
#include <vector>

namespace {

constexpr int maxVolume = 128;

float gain(int volume)
{
    return static_cast<float>(std::clamp(volume, 0, maxVolume)) / maxVolume;
}

struct MixerSubsystem {
    MixerSubsystem() { SDL::MIX::Init(); }
    ~MixerSubsystem() { SDL::MIX::Quit(); }
};

}

struct SoundPlayer::Backend {
    MixerSubsystem subsystem;
    SDL::Mixer mixer{SDL::AUDIO_DEVICE_DEFAULT_PLAYBACK, audio::musicSpec};
    audio::MusicTrack music{mixer};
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
    audio_->music.releaseFinished();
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
    audio_->music.play(filename, file, track, gain(settings->m_musicVolume));
    m_currentSong = {std::move(filename), track};
}

song* SoundPlayer::getCurrentSong()
{
    return audio_->music.playing() ? &m_currentSong : nullptr;
}

void SoundPlayer::stopMusic()
{
    audio_->music.stop();
}
