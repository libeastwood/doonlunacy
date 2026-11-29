#ifndef SOUNDPLAYER_H_INCLUDED
#define SOUNDPLAYER_H_INCLUDED

#include <memory>
#include <string>

#include "DataCache.h"
#include "Definitions.h"
#include "houses.h"
#include "ResMan.h"
#include "singleton.h"
#include "Settings.h"

/*!
	Class that handles sounds and music.
*/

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
    
    
    
    void stopSound(int channel);
    void stopMusic();
    void releaseFinishedSounds();

  private:
    struct Backend;
    std::unique_ptr<Backend> audio_;
    song m_currentSong;
    void playChunk(SoundPtr sound, int channel);
};

#endif //SOUNDPLAYER_H_INCLUDED
