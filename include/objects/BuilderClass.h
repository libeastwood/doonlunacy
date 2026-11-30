#ifndef DUNE_BUILDERCLASS_H
#define DUNE_BUILDERCLASS_H

#include <string>

#include "objects/StructureClass.h"

struct UnitProduction
{
    const char* unit;
    int cost;
    float seconds;
};

struct ConstructionOption {
    std::string structure;
    int cost;
    SPoint footprint;
};

class BuilderClass : public StructureClass
{
    public:
        BuilderClass(const PlayerClass& newOwner, const std::string&, uint32_t attribute = 0);
        void update(float dt) override;

        const UnitProduction* getUnitProduction() const { return m_recipe; }
        bool canProduceUnit() const;
        bool queueUnit(PlayerClass& player);
        bool isProducingUnit() const { return m_producing; }
        bool isExitBlocked() const { return m_producing && m_trainingTime == 0; }
        const std::vector<ConstructionOption>& constructionOptions() const { return m_options; }
        bool canBuild(std::size_t option) const;
        bool placeBuilding(PlayerClass& player, SPoint tile, std::size_t option) const;

    private:
        std::vector<ConstructionOption> m_options;
        const UnitProduction* m_recipe;
        float m_trainingTime = 0;
        bool m_producing = false;
};

#endif // DUNE_BUILDERCLASS_H
// vim:ts=8:sw=4:et
