#ifndef DUNE_HARVESTER_H
#define DUNE_HARVESTER_H

#include <optional>
#include "objects/GroundUnit.h"

class Harvester : public GroundUnit
{
public:
    explicit Harvester(const PlayerClass& owner);
    void update(float dt) override;
    bool setDestination(ConstSPoint point, uint32_t status = 0) override;
    void stop() override;
    void beginPilot() override;
    void endPilot() override;

private:
    std::optional<SPoint> findWorkTile(bool deliver);
    bool besideRefinery(SPoint tile) const;

    bool m_resumeWork = false;
    bool m_working = true;
    bool m_returning = false;
    int m_cargo = 0;
    float m_workDelay = 0;
};

#endif
