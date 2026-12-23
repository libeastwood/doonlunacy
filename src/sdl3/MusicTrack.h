#pragma once

#include <SDL3pp/SDL3pp_mixer.h>
#include <cstdint>
#include <iosfwd>
#include <memory>
#include <string_view>

namespace audio {

inline constexpr SDL::AudioSpec musicSpec{SDL_AUDIO_S16, 2, 22050};

// Only the game thread manipulates the mixer track. The stream producer
// knows nothing about the track or the resource manager.
class MusicTrack {
public:
    explicit MusicTrack(SDL::MixerRef mixer);
    ~MusicTrack();

    void play(std::string_view filename, std::istream& data, uint16_t index, float volume);
    void stop();
    bool playing();
    void releaseFinished();

private:
    class Stream;
    SDL::MixerRef mixer_;
    std::unique_ptr<Stream> stream_;
    SDL::Track track_; // Detach the mixer before destroying its input.
};

} // namespace audio
