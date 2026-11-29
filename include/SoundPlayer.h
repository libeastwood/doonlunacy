#ifndef SOUNDPLAYER_H_INCLUDED
#define SOUNDPLAYER_H_INCLUDED

#include <memory>
#include <string>
#include <vector>

#include "DataCache.h"
#include "Definitions.h"
#include <eastwood/SDL/Mixer/Player.h>
#include "houses.h"
#include "ResMan.h"
#include "singleton.h"
#include "Settings.h"

/*!
	Class that handles sounds and music.
*/

class AdlFile;
class Mix_Chunk;

class SoundPlayer : public Singleton<SoundPlayer>
{
    friend class Singleton<SoundPlayer>;
  
  public:  
    //! @name Constructor & Destructor
	//@{    
    SoundPlayer();
    ~SoundPlayer();
    //@}
	void changeEmuOpl(EMUOPL oplType);
  
	void playVoice(std::string soundID, HOUSETYPE house);

	void playSound(std::string soundID);

	void playSound(SoundPtr sound, int channel = -1);
    

    /*! play music of certain type
     *
     * @param musicType type of music to be played e.g. MUSIC_PEACE
     * @param cacheTrackNum number of track as stored in cache m_playlists[musicType][cacheTrackNum]
     */

    void playMusic(MUSICTYPE musicType, uint16_t cacheTrackNum);
    song *getCurrentSong();
    
    /*! change type of current music
     *
     * @param filename name of file in ResMan format e.g. SOUND:DUNE0.ADL
     * @param trackNum number of track in adl file to be played usually 2,4,6
     */
    
    void playMusic(std::string filename, uint16_t trackNum);
    
    
    
    void stopMusic();
    void releaseFinishedSounds();
    
    void VoiceChunkFinishedCallback(int channel);
    
  private:
    int playChunk(SoundPtr sound, int channel);
    void playSound(std::string soundID, int volume);

    song m_currentSong;
    std::unique_ptr<eastwood::SDL::Mixer::Player> m_player;
    std::vector<SoundPtr> m_channelSounds;
};

#endif //SOUNDPLAYER_H_INCLUDED
