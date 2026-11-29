#ifndef DUNE_REFINERYCLASS_H
#define DUNE_REFINERYCLASS_H

#include "objects/StructureClass.h"

class RefineryClass : public StructureClass
{
public:
    explicit RefineryClass(const PlayerClass& owner);
    void update(float dt) override;
    void requestHarvester() { m_harvesterPending = true; }

private:
    bool m_harvesterPending = false;
};

#endif
