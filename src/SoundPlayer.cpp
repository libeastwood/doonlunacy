#include "Definitions.h"

#include <eastwood/VocFile.h>
#include <eastwood/AdlFile.h>

#include <SDL_mixer.h>
#include <stdlib.h>
#include <math.h>

#include "SoundPlayer.h"

#include "DataCache.h"
#include "DuneConstants.h"
#include "GameData.h"
#include "Log.h"
#include "mmath.h"
#include "Sfx.h"

SoundPlayer::SoundPlayer()
    : m_channelSounds(Mix_AllocateChannels(-1))
{
    Settings* settings = Settings::Instance();
    Mix_Volume(-1, settings->m_sfxVolume);

    const int reserved = Mix_ReserveChannels(1);
    Mix_Volume(reserved, settings->m_musicVolume);
}

SoundPlayer::~SoundPlayer()
{
    stopMusic();
    Mix_HaltChannel(-1);
}

void SoundPlayer::changeEmuOpl(EMUOPL oplType)
{
    stopMusic();
    m_player = std::make_unique<doonlunacy::sdl::mixer::Player>();
}

void SoundPlayer::VoiceChunkFinishedCallback(int channel)
{
}

int SoundPlayer::playChunk(SoundPtr sound, int channel)
{
    if (!Settings::Instance()->GetSound() || !sound)
        return -1;

    const int active = Mix_PlayChannel(channel, *sound, 0);
    if (active >= 0)
        m_channelSounds[active] = std::move(sound);

    return active;
}

void SoundPlayer::releaseFinishedSounds()
{
    for (std::size_t channel = 0; channel < m_channelSounds.size(); ++channel)
        if (m_channelSounds[channel] && !Mix_Playing(static_cast<int>(channel)))
            m_channelSounds[channel].reset();
}

void SoundPlayer::playSound(std::string soundID, int volume)
{
    Settings* settings = Settings::Instance();
    if (!settings->GetSound())
        return;

    const int channel = playChunk(DataCache::Instance()->getGameData(soundID)->getSound(), -1);
    if (channel >= 0)
        Mix_Volume(channel, (volume * settings->m_sfxVolume) / MIX_MAX_VOLUME);
}

void SoundPlayer::playMusic(MUSICTYPE musicType, uint16_t cacheTrackNum)
{
    if (Settings::Instance()->GetMusic())
    {
        const song next = DataCache::Instance()->getMusic(musicType, cacheTrackNum);
        playMusic(next.filename, next.track);
    }
}

void SoundPlayer::playMusic(std::string filename, uint16_t trackNum)
{
    if (Settings::Instance()->GetMusic())
    {
        changeEmuOpl(Settings::Instance()->GetEmuOpl());
        m_player->load(ResMan::Instance()->getFile(filename));
        m_player->rewind(trackNum);
        m_currentSong.filename = std::move(filename);
        m_currentSong.track = trackNum;

        Mix_HookMusic(m_player->callback, m_player.get());
    }
}

song* SoundPlayer::getCurrentSong()
{
    return Mix_GetMusicHookData() ? &m_currentSong : nullptr;
}

void SoundPlayer::stopMusic()
{
    Mix_HookMusic(nullptr, nullptr);
}

void SoundPlayer::playSound(std::string soundID)
{
    if (Settings::Instance()->GetSound())
        playChunk(DataCache::Instance()->getGameData(soundID)->getSound(), -1);
}

void SoundPlayer::playSound(SoundPtr sound, int channel)
{
    playChunk(std::move(sound), channel);
}

//FIXME:Remove this eventually and reuse all useful functions

#if 0
void SoundPlayer::playVoice(int id, int house)
{
    if (soundOn)
    {
        Mix_Chunk* tmp;

        if ((tmp = pDataManager->GetVoice(id, house)) == NULL)
        {
            fprintf(stderr, "There is no voice with id %d!\n", id);
            exit(EXIT_FAILURE);
        }

        int channel = Mix_PlayChannel(-1, tmp, 0);

        Mix_Volume(channel, sfxVolume);
    }
}

void SoundPlayer::changeMusic(MUSICTYPE musicType)
{
    int musicNum = -1;
    string filename = "";

    if (currentMusicType == musicType)
    {
        return;
    }

    switch (musicType)
    {

        case MUSIC_ATTACK:

            if (currentMusicType != MUSIC_ATTACK)
            {
                if (AttackMusic.size() > 0)
                {
                    musicNum = getRandomInt(0, AttackMusic.size() - 1);
                    filename = AttackMusic[musicNum];
                }
            }

            break;

        case MUSIC_INTRO:

            if (currentMusicType != MUSIC_INTRO)
            {
                if (IntroMusic.size() > 0)
                {
                    musicNum = getRandomInt(0, IntroMusic.size() - 1);
                    filename = IntroMusic[musicNum];
                }
            }

            break;

        case MUSIC_LOSE:

            if (currentMusicType != MUSIC_LOSE)
            {
                if (LoseMusic.size() > 0)
                {
                    musicNum = getRandomInt(0, LoseMusic.size() - 1);
                    filename = LoseMusic[musicNum];
                }
            }

            break;

        case MUSIC_PEACE:

            if (currentMusicType != MUSIC_PEACE)
            {
                if (PeaceMusic.size() > 0)
                {
                    musicNum = getRandomInt(0, PeaceMusic.size() - 1);
                    filename = PeaceMusic[musicNum];
                }
            }

            break;

        case MUSIC_WIN:

            if (currentMusicType != MUSIC_WIN)
            {
                if (WinMusic.size() > 0)
                {
                    musicNum = getRandomInt(0, WinMusic.size() - 1);
                    filename = WinMusic[musicNum];
                }
            }

            break;

        case MUSIC_RANDOM:

        default:
            int maxnum = AttackMusic.size() + IntroMusic.size() + LoseMusic.size() + PeaceMusic.size() + WinMusic.size();

            if (maxnum > 0)
            {
                unsigned int randnum = getRandomInt(0, maxnum - 1);

                if (randnum < AttackMusic.size())
                {
                    musicNum = randnum;
                    filename = AttackMusic[musicNum];
                }

                else if (randnum < IntroMusic.size())
                {
                    musicNum = randnum - AttackMusic.size();
                    filename = IntroMusic[musicNum];
                }

                else if (randnum < LoseMusic.size())
                {
                    musicNum = randnum - AttackMusic.size() - IntroMusic.size();
                    filename = LoseMusic[musicNum];
                }

                else if (randnum < PeaceMusic.size())
                {
                    musicNum = randnum - AttackMusic.size() - IntroMusic.size() - LoseMusic.size();
                    filename = PeaceMusic[musicNum];
                }

                else
                {
                    musicNum = randnum - AttackMusic.size() - IntroMusic.size() - LoseMusic.size() - PeaceMusic.size();
                    filename = WinMusic[musicNum];
                }
            }

            break;
    }

    currentMusicType = musicType;

    if ((musicOn == true) && (filename != ""))
    {

        Mix_HaltMusic();

        if (music != NULL)
        {
            Mix_FreeMusic(music);
            music = NULL;
        }

        music = Mix_LoadMUS(filename.c_str());

        if (music != NULL)
        {
            printf("Now playing %s!\n", filename.c_str());
            Mix_PlayMusic(music, -1);
        }

        else
        {
            printf("Unable to play %s!\n", filename.c_str());
        }

        /*
        Mix_Chunk *sample;
        sample=Mix_LoadWAV(filename.c_str());
        Mix_PlayChannel(-1, sample, 0);*/
    }
}

void SoundPlayer::musicCheck()
{
    if (musicOn)
    {
        if ( ! Mix_PlayingMusic() )
            changeMusic(MUSIC_PEACE);
    }
}

void SoundPlayer::playSoundAt(int soundID, COORDTYPE* location)
{
    if (soundOn)
    {
        int volume = sfxVolume,
                     panning = 128,
                               xOffset = 0,
                                         yOffset = 0;

        if (location->x > dborder->maxX / BLOCKSIZE)
        {
            xOffset = location->x - dborder->maxX / BLOCKSIZE;
            panning += xOffset;
        }

        else if (location->x < dborder->minX / BLOCKSIZE)
        {
            xOffset = dborder->minX / BLOCKSIZE - location->x;
            panning -= xOffset;
        }

        if (location->y > dborder->maxY / BLOCKSIZE)
            yOffset = location->y - dborder->maxY / BLOCKSIZE;
        else if (location->y < dborder->minY / BLOCKSIZE)
            yOffset = dborder->minY / BLOCKSIZE - location->y;

        volume -= (int)(10 * (sqrt((float)(xOffset * xOffset + yOffset * yOffset))));

        if (volume < 15) volume = 15;

        playSound(soundID, volume);
    }
}

void SoundPlayer::setMusic(bool value)
{
    musicOn = value;

    if (musicOn)
        changeMusic(MUSIC_RANDOM);
    else if (music != NULL)
        Mix_HaltMusic();
}

vector<string> SoundPlayer::getMusicFileNames(string dir)
{
    vector<string> Files;
    std::list<std::string> tmp;
    std::list<std::string>::const_iterator iter;

    tmp = GetFileNames(dir, "mp3", true);

    for (iter = tmp.begin(); iter != tmp.end(); iter++)
    {
        Files.push_back(dir + *iter);
    }

    tmp = GetFileNames(dir, "ogg", true);

    for (iter = tmp.begin(); iter != tmp.end(); iter++)
    {
        Files.push_back(dir + *iter);
    }

    tmp = GetFileNames(dir, "wav", true);

    for (iter = tmp.begin(); iter != tmp.end(); iter++)
    {
        Files.push_back(dir + *iter);
    }

    tmp = GetFileNames(dir, "mid", true);

    for (iter = tmp.begin(); iter != tmp.end(); iter++)
    {
        Files.push_back(dir + *iter);
    }

    return Files;
}

#endif
