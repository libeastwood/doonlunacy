#include "MusicTrack.h"
#include "AdlInstruments.h"
#include <eastwood/XmidiOpl.h>
#include <eastwood/PakFile.h>
#include <fstream>

#include <algorithm>
#include <array>
#include <chrono>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <thread>

namespace {
using namespace std::chrono;
using Clock = steady_clock;

void check(bool ok, const char* reason)
{
    if (!ok)
        throw std::runtime_error(reason);
}

const std::string midi{
    "MThd\0\0\0\6\0\0\0\1\0\x3c"
    "MTrk\0\0\0\x0c"
    "\0\x90\x3c\x64\x3c\x80\x3c\0\0\xff\x2f\0", 34};

const std::string xmi{
    "FORM\0\0\0\x14" "XMID" "EVNT\0\0\0\x08"
    "\x90\x40\x64\x18\x30\xff\x2f\0", 28};

std::string adl(unsigned track)
{
    // Dune II V1 layout. Only the requested subsong points to program 0.
    std::string bytes(120, char(0xff));
    bytes.at(track) = 0;
    std::string sound(502, '\0');
    sound[0] = char(246);
    sound[1] = 1;
    sound[500] = 0;
    sound[501] = 2;
    sound.append("\0\x64\xab\0\x90\0\x40\x18\x88\0", 10);
    sound.append("\1\1\6\0\0\x20\0\xf2\xf2\x77\x77", 11);
    return bytes + sound;
}

void play(audio::MusicTrack& player, const char* name, const std::string& bytes, uint16_t track = 0)
{
    std::istringstream input(bytes, std::ios::binary);
    player.play(name, input, track, 1.0f);
    check(player.playing(), "track did not start");
}

auto mix(SDL::Mixer& mixer)
{
    std::array<int16_t, 1024> pcm{};
    const int count = MIX_Generate(mixer.get(), pcm.data(), sizeof(pcm));
    check(count >= 0, SDL_GetError());
    return pcm;
}

bool audible(SDL::Mixer& mixer)
{
    const auto pcm = mix(mixer);
    return std::any_of(pcm.begin(), pcm.end(), [](int16_t s) { return s != 0; });
}

void benchmark()
{
    const auto* bytes = reinterpret_cast<const uint8_t*>(midi.data());
    std::size_t frames = 0, blocks = 0;
    const auto start = Clock::now();
    for (int i = 0; i < 40; ++i) {
        check(eastwood::streamMidiOpl({bytes, midi.size()}, {}, [&](auto block) {
            check(!block.empty() && block.size() <= 1024, "unexpected OPL block size");
            frames += block.size();
            ++blocks;
            return true;
        }, 22050), "unexpected cancellation");
    }
    const auto elapsed = duration<double>(Clock::now() - start).count();
    std::cout << frames << " frames, " << blocks << " blocks in " << elapsed
              << " s, " << frames / 22050.0 / elapsed << "x realtime (synthesis only)\n";
}

void deviceSwitches()
{
    // Also exercise SDL's asynchronous device path, including teardown.
    SDL::Mixer mixer(SDL::AUDIO_DEVICE_DEFAULT_PLAYBACK, audio::musicSpec);
    audio::MusicTrack player(mixer);
    for (int i = 0; i < 4; ++i) {
        play(player, "SOUND:INTRO.XMI", xmi);
        std::this_thread::sleep_for(milliseconds(32));
        play(player, "SOUND:PEACE.ADL", adl(6), 6);
        std::this_thread::sleep_for(milliseconds(32));
        play(player, "SOUND:ATTACK.MID", midi);
        std::this_thread::sleep_for(milliseconds(32));
        check(player.playing(), "unexpected device stop");
        player.stop();
    }
    play(player, "SOUND:END.MID", midi);
    std::cout << "12 device switches and active teardown on "
              << SDL_GetCurrentAudioDriver() << "\n";
}

void campaign(int argc, char** argv)
{
    std::fstream archive(argv[2], std::ios::binary | std::ios::in);
    check(archive.is_open(), "cannot read SOUND.PAK");
    eastwood::PakFile pak(archive);
    SDL::Mixer mixer(audio::musicSpec);
    audio::MusicTrack player(mixer);
    int adlCount = 0, xmiCount = 0;
    for (int i = 3; i + 1 < argc; i += 2) {
        const std::string name = argv[i];
        const auto index = static_cast<uint16_t>(std::stoi(argv[i + 1]));
        pak.open(name.substr(name.find(':') + 1));
        player.play(name, pak, index, 1.0f);
        pak.close(); // The producer must no longer access the archive.
        bool heard = false;
        for (int block = 0; block < 90 && player.playing(); ++block) {
            if (audible(mixer)) {
                heard = true;
                break;
            }
            // Pace the dummy consumer at the device rate. Polling every 2 ms
            // drains 512 stereo frames over ten times faster than playback.
            std::this_thread::sleep_for(duration<double>(512.0 / audio::musicSpec.freq));
        }
        if (!heard)
            throw std::runtime_error("Silent campaign music " + name + " #" + argv[i + 1]);
        if (name.ends_with(".XMI"))
            ++xmiCount;
        else
            ++adlCount;
    }
    check(adlCount && xmiCount, "missing ADL or XMIDI campaign coverage");
    std::cout << adlCount << " ADL and " << xmiCount << " XMIDI starts from SOUND.PAK\n";
}

void checkMissingInstruments()
{
    std::string bank(120 + 1024, 0);
    bank[120] = char(0xe8);
    bank[121] = 3; // program zero starts at offset 1000
    const auto mark = [&](int id) { bank.replace(620 + id * 2, 2, 2, char(0xff)); };
    mark(181);
    mark(249);
    const auto original = bank;
    audio::silenceMissingAdlInstruments(bank);
    check(bank.size() == original.size() + 11, "missing ADL instruments must share one record");
    for (int id : {181, 249})
        check(bank[620 + id * 2] == 0 && bank[621 + id * 2] == 4, "wrong ADL offset");
    check(bank[original.size() + 5] == 63 && bank[original.size() + 6] == 63,
          "missing ADL instrument was not muted");
    const auto normalized = bank;
    audio::silenceMissingAdlInstruments(bank);
    check(bank == normalized, "ADL normalization not idempotent");
    auto compact = original;
    compact[120] = 0;
    const auto unchanged = compact;
    audio::silenceMissingAdlInstruments(compact);
    check(compact == unchanged, "compact ADL bank modified");
}

void exercise(int argc, char** argv)
{
    checkMissingInstruments();
    SDL::Mixer mixer(audio::musicSpec);
    audio::MusicTrack player(mixer);
    SDL_setenv_unsafe("DOONLUNACY_MIDI", "opl2", 1);
    SDL_unsetenv_unsafe("DOONLUNACY_OPL_IBK");
    SDL_unsetenv_unsafe("TIMIDITY_CFG");
    play(player, "SOUND:A.MiD", midi);
    const auto generic = mix(mixer);
    check(audible(mixer), "silent MIDI");
    if (argc > 1) {
        player.stop();
        SDL_setenv_unsafe("DOONLUNACY_OPL_IBK", argv[1], 1);
        play(player, "bank.mid", midi);
        check(mix(mixer) != generic && audible(mixer), "IBK transpose ignored");
        player.stop();
        SDL_unsetenv_unsafe("DOONLUNACY_OPL_IBK");
    }
    // A missing optional TiMidity decoder must not silently select OPL2.
    bool timidity = false;
    for (int i = 0; i < MIX_GetNumAudioDecoders(); ++i)
        timidity |= SDL_strcasecmp(MIX_GetAudioDecoder(i), "TIMIDITY") == 0;
    if (!timidity) {
        SDL_unsetenv_unsafe("DOONLUNACY_MIDI");
        SDL_setenv_unsafe("TIMIDITY_CFG", "missing.cfg", 1);
        bool failed = false;
        try {
            std::istringstream input(midi, std::ios::binary);
            player.play("gus.mid", input, 0, 1.0f);
        } catch (const std::exception&) {
            failed = true;
        }
        check(failed, "TiMidity request bypassed");
        SDL_setenv_unsafe("DOONLUNACY_MIDI", "opl2", 1);
        SDL_unsetenv_unsafe("TIMIDITY_CFG");
        std::cout << "TiMidity unavailable, checked decoder failure\n";
    }
    play(player, "SOUND:B.XMI", xmi);
    check(audible(mixer), "silent XMI");

    // Consume faster than real time and check natural completion.
    const auto deadline = Clock::now() + seconds(3);
    while (player.playing() && Clock::now() < deadline) {
        audible(mixer);
        std::this_thread::sleep_for(milliseconds(1));
    }
    check(!player.playing(), "XMIDI did not drain");
    play(player, "underrun.midi", midi);
    std::array<int16_t, 16384> burst{};
    check(MIX_Generate(mixer.get(), burst.data(), sizeof(burst)) >= 0, "burst failed");
    check(player.playing(), "temporary starvation stopped playback");
    std::this_thread::sleep_for(milliseconds(25));
    check(audible(mixer), "no recovery from starvation");
    play(player, "music.midi", midi);
    std::this_thread::sleep_for(milliseconds(30)); // no consumer, full queue
    const auto start = Clock::now();
    player.stop();
    std::cout << "Full queue stop " << duration<double, std::milli>(Clock::now() - start).count()
              << " ms\n";
    check(!player.playing() && !audible(mixer), "stale PCM after stop");
    player.stop();

    for (int i = 0; i < 12; ++i) {
        play(player, "peace.midi", midi);
        play(player, "attack.xmidi", xmi);
        play(player, "win.adl", adl(3), 3);
        check(audible(mixer), "silent ADL after switch");
    }
    for (int i = 2; i + 1 < argc; i += 2) {
        const auto index = static_cast<uint16_t>(std::stoi(argv[i + 1]));
        play(player, argv[i], adl(index), index);
        check(audible(mixer), "silent campaign fixture");
    }
    std::cout << "36 rapid starts and " << (argc - 2) / 2 << " campaign entries\n";

    bool rejected = false;
    try {
        play(player, "bad.xmi", xmi, 1);
    } catch (const std::out_of_range&) {
        rejected = true;
    }
    check(rejected && !player.playing(), "invalid XMIDI index was not rejected");
    rejected = false;
    try {
        play(player, "bad.mid", "not a MIDI file");
    } catch (const std::invalid_argument&) {
        rejected = true;
    }
    check(rejected && !player.playing(), "corrupt MIDI was not rejected");
    play(player, "restart.mid", midi);
    check(audible(mixer), "restart failed");
    // Destroy while still playing.
}

} // namespace

int main(int argc, char** argv) try
{
    if (!SDL_Init(SDL_INIT_AUDIO))
        throw std::runtime_error(SDL_GetError());
    SDL::MIX::Init();
    if (argc >= 3 && std::string_view(argv[1]) == "--pak") {
        SDL_unsetenv_unsafe("DOONLUNACY_OPL_IBK");
        campaign(argc, argv);
    } else {
        exercise(argc, argv);
        deviceSwitches();
    }
    SDL::MIX::Quit();
    SDL_Quit();
    benchmark();
    return 0;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
