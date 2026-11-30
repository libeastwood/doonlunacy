#ifndef DOONLUNACY_CITYSANDWORM_H
#define DOONLUNACY_CITYSANDWORM_H

#include "objects/GroundUnit.h"

class CitySandworm : public GroundUnit {
public:
    explicit CitySandworm(const PlayerClass& owner);
    bool canPass(UPoint tile) override;
    void update(float dt) override;
private:
    void hunt();
    float m_huntDelay = 0;
    int m_meals = 0;
};

#endif
