#ifndef DUNE_BUILDERCLASS_H
#define DUNE_BUILDERCLASS_H

#include <optional>
#include <string>

#include "objects/StructureClass.h"

struct UnitProduction
{
    std::string unit;
    int cost;
    float seconds;
    std::string prerequisite;
};

struct ConstructionOption {
    std::string structure;
    int cost;
    SPoint footprint;
    bool hasConstructionSize = false;
};

class BuilderClass : public StructureClass
{
    public:
        BuilderClass(const PlayerClass& newOwner, const std::string&, uint32_t attribute = 0);
        void update(float dt) override;

        const std::vector<UnitProduction>& unitOptions() const { return m_units; }
        const UnitProduction* getUnitProduction(std::size_t option = 0) const {
            return option < m_units.size() ? &m_units[option] : nullptr;
        }
        const UnitProduction* queuedUnit() const { return m_producing ? &m_units[m_queuedOption] : nullptr; }
        bool hasPrerequisite(const UnitProduction& recipe) const;
        const char* airportOrderBlock() const;
        bool canProduceUnit(std::size_t option = 0) const;
        bool queueUnit(PlayerClass& player, std::size_t option = 0);
        bool cancelUnitProduction(PlayerClass& player);
        bool canHoldTraining() const;
        bool trainingHeld() const { return m_trainingHeld; }
        bool setTrainingHeld(PlayerClass& player, bool held);
        bool isProducingUnit() const { return m_producing; }
        bool setRallyPoint(const PlayerClass& player, SPoint tile);
        std::optional<SPoint> rallyPoint() const { return m_rallyPoint; }
        int productionPercent() const;
        bool isExitBlocked() const { return m_producing && m_trainingTime == 0; }
        const std::vector<ConstructionOption>& constructionOptions() const { return m_options; }
        bool canBuild(std::size_t option) const;
        bool canPlaceBuilding(SPoint tile, std::size_t option) const;
        bool placeBuilding(PlayerClass& player, SPoint tile, std::size_t option) const;

    private:
        std::optional<SPoint> m_rallyPoint;
        bool deployTrainedUnit(const std::string& unit);
        SPoint airportRunway() const;
        bool launchCityAirplane(bool freePlane = false);
        void updateFreeCityPlane(float dt);
        float m_freePlaneInterval = 0;
        float m_freePlaneWait = 0;
        std::vector<ConstructionOption> m_options;
        std::vector<UnitProduction> m_units;
        std::size_t m_queuedOption = 0;
        float m_trainingTime = 0;
        int m_reservedSpice = 0;
        bool m_producing = false;
        bool m_trainingHeld = false;
};

#endif // DUNE_BUILDERCLASS_H
// vim:ts=8:sw=4:et
