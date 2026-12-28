#include "MusicTrack.h"
#include "AdlInstruments.h"

#include <eastwood/AdlFile.h>
#include <eastwood/XmidiOpl.h>
#include <eastwood/adl/emuopl.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <fstream>
#include <future>
#include <iterator>
#include <span>
#include <sstream>
#include <stdexcept>
#include <string>
#include <thread>

namespace audio {
namespace {

constexpr int sampleRate = 22050;
constexpr int queueFrames = 4096;
constexpr int prefillFrames = 2048;

enum class Format { Adl, Mixer, Midi, Xmidi };

Format formatFor(std::string_view name)
{
    const auto dot = name.rfind('.');
    const std::string ext(dot == name.npos ? std::string_view{} : name.substr(dot));
    if (!SDL_strcasecmp(ext.c_str(), ".xmi") || !SDL_strcasecmp(ext.c_str(), ".xmidi"))
        return Format::Xmidi;
    if (SDL_strcasecmp(ext.c_str(), ".mid") && SDL_strcasecmp(ext.c_str(), ".midi"))
        return Format::Adl;
    const auto* driver = std::getenv("DOONLUNACY_MIDI");
    return driver && !SDL_strcasecmp(driver, "opl2") ? Format::Midi : Format::Mixer;
}

SDL::Audio loadMidi(SDL::MixerRef mixer, const std::string& bytes)
{
    auto stream = SDL::IOStream::FromConstMem(bytes);
    SDL::Properties options;
    options.Set(MIX_PROP_AUDIO_LOAD_IOSTREAM_POINTER, static_cast<void*>(stream.get()));
    options.Set(MIX_PROP_AUDIO_LOAD_PREFERRED_MIXER_POINTER, static_cast<void*>(mixer.get()));
    if (const auto* config = std::getenv("TIMIDITY_CFG"); config && *config)
        options.Set(MIX_PROP_AUDIO_DECODER_STRING, "TIMIDITY");
    return SDL::Audio(options);
}

void renderAdl(std::istream& data, uint16_t index, const eastwood::OplSampleSink& sink)
{
    eastwood::CEmuopl opl(sampleRate, true, true);
    eastwood::CadlPlayer player(&opl);
    if (index >= 120 || !player.load(data))
        throw std::runtime_error("Could not load the ADL track");
    player.rewind(index);

    // Carry the fractional 72 Hz phase across blocks, as in the original player.
    const int ticksPerSecond = static_cast<int>(player.getrefresh());
    int untilTick = sampleRate;
    std::array<int16_t, 512 * 2> buffer;
    do {
        auto* samples = buffer.data();
        int frames = 512;
        while (frames > 0) {
            if (untilTick <= 0) {
                player.update();
                untilTick += sampleRate;
            }
            const int count = std::min(frames, (untilTick + ticksPerSecond - 1) / ticksPerSecond);
            opl.update(samples, count);
            samples += count * 2;
            frames -= count;
            untilTick -= count * ticksPerSecond;
        }
    } while (sink(buffer));
}

void render(Format format, std::string bytes, uint16_t index, const eastwood::OplSampleSink& sink)
{
    if (format == Format::Adl) {
        silenceMissingAdlInstruments(bytes);
        std::istringstream data(std::move(bytes), std::ios::binary);
        renderAdl(data, index, sink);
        return;
    }

    eastwood::OplBank bank;
    eastwood::OplBankSettings settings;
    if (const auto* path = std::getenv("DOONLUNACY_OPL_IBK"); path && *path) {
        std::ifstream file(path, std::ios::binary);
        std::array<uint8_t, 3204> ibk;
        if (!file.read(reinterpret_cast<char*>(ibk.data()), ibk.size()) || file.peek() != EOF)
            throw std::runtime_error("Expected a 3204-byte DOONLUNACY_OPL_IBK bank");
        bank.programs = eastwood::readOplIbk(ibk, settings.programs);
    }
    if (format == Format::Xmidi) {
        std::istringstream data(std::move(bytes), std::ios::binary);
        (void)eastwood::streamXmidiOpl(data, bank, settings, sink, index, sampleRate);
    } else {
        const auto* first = reinterpret_cast<const uint8_t*>(bytes.data());
        (void)eastwood::streamMidiOpl({first, bytes.size()}, bank, settings, sink, sampleRate);
    }
}

} // namespace

class MusicTrack::Stream {
public:
    Stream(Format format, std::string bytes, uint16_t index)
        : channels_(format == Format::Adl ? 2 : 1),
          pcm_(SDL::AudioSpec{SDL_AUDIO_S16, channels_, sampleRate}, musicSpec)
    {
        std::promise<void> ready;
        auto started = ready.get_future();
        worker_ = std::jthread([this, format, index, bytes = std::move(bytes),
                                ready = std::move(ready)](std::stop_token stop) mutable {
            bool primed = false;
            try {
                render(format, std::move(bytes), index, [&](std::span<const int16_t> block) {
                    const int size = static_cast<int>(block.size_bytes());
                    const int frameBytes = channels_ * sizeof(int16_t);
                    // SDL counts queued input bytes. Only this thread can add data.
                    while (!stop.stop_requested()) {
                        const int queued = pcm_.GetQueued();
                        if (queued + size <= queueFrames * frameBytes) {
                            pcm_.PutData({block.data(), block.size_bytes()});
                            if (!primed && queued + size >= prefillFrames * frameBytes) {
                                ready.set_value();
                                primed = true;
                            }
                            return true;
                        }
                        std::this_thread::sleep_for(std::chrono::milliseconds(2));
                    }
                    return false;
                });
                if (!stop.stop_requested())
                    pcm_.Flush();
                if (!primed)
                    ready.set_value();
            } catch (...) {
                if (!primed)
                    ready.set_exception(std::current_exception());
                else
                    SDL_LogError(SDL_LOG_CATEGORY_AUDIO, "Music stream failed after playback started");
            }
            done_.store(true);
        });
        // A short piece or an early decoder error also resolves the promise.
        started.get();
    }

    SDL::AudioStreamRef input() { return pcm_; }
    bool drained() { return done_.load() && pcm_.GetAvailable() == 0; }

private:
    int channels_;
    SDL::AudioStream pcm_;
    std::atomic<bool> done_{false};
    std::jthread worker_; // Request stop and join before releasing PCM storage.
};

MusicTrack::MusicTrack(SDL::MixerRef mixer) : mixer_(mixer), track_(mixer) {}
MusicTrack::~MusicTrack() = default;

void MusicTrack::play(std::string_view filename, std::istream& data, uint16_t index, float volume)
{
    const auto format = formatFor(filename);
    // ResMan reuses streams when another file from the same archive is opened.
    std::string bytes(std::istreambuf_iterator<char>{data}, {});
    if (format == Format::Mixer) {
        const auto midi = loadMidi(mixer_, bytes);
        stop();
        track_.SetAudio(midi);
        track_.SetGain(volume);
        track_.Play();
        return;
    }

    // Never overlap two OPL emulators, even when switching ADL to XMIDI.
    stop();
    auto next = std::make_unique<Stream>(format, std::move(bytes), index);
    SDL::Properties options;
    options.SetBooleanProperty(MIX_PROP_PLAY_HALT_WHEN_EXHAUSTED_BOOLEAN, false);
    track_.SetGain(volume);
    track_.SetAudioStream(next->input());
    stream_ = std::move(next);
    try {
        track_.Play(options);
    } catch (...) {
        stop();
        throw;
    }
}

void MusicTrack::stop()
{
    track_.Stop(0);
    track_.SetAudioStream(nullptr);
    stream_.reset();
}

void MusicTrack::releaseFinished()
{
    // A temporary underrun must not be mistaken for end of track.
    if (stream_ && (stream_->drained() || !track_.Playing()))
        stop();
}

bool MusicTrack::playing()
{
    releaseFinished();
    return track_.Playing();
}

} // namespace audio
