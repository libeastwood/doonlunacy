#include "Sfx.h"

SoundPtr concatSound(const SoundPtr sound1, const SoundPtr sound2) {
    if (!sound1->size())
        return sound2;
    if (!sound2->size())
        return sound1;

    uint32_t newSize = sound1->size() + sound2->size();
    uint8_t *buffer = new uint8_t[newSize];
    memcpy(buffer, *sound1, sound1->size());
    memcpy(buffer+sound1->size(), *sound2, sound2->size());
#ifdef DOONLUNACY_USE_SDL3PP
    return SoundPtr(new GameSound(newSize, buffer, sound1->channels(), sound1->frequency(), sound1->format()));
#else
    return SoundPtr(new GameSound(newSize, buffer, sound1->frequency(), sound1->channels(), sound1->format()));
#endif
}

