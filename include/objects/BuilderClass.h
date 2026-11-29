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
        static constexpr int refineryCost = 400;
        bool canBuildRefinery() const;
        bool placeRefinery(PlayerClass& player, SPoint tile) const;

    private:
        const UnitProduction* m_recipe;
        float m_trainingTime = 0;
        bool m_producing = false;
};

#endif // DUNE_BUILDERCLASS_H
// vim:ts=8:sw=4:et
