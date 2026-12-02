#ifndef DUNE_STATES_SKIRMISHGAME_H
#define DUNE_STATES_SKIRMISHGAME_H

#include <map>

#include "states/GameMenu.h"

#include "gui2/MapWidget.h"

class BoringButton;

class SkirmishGameState : public GameMenuState {
    public:
        enum class Mode { Skirmish, Campaign, City, CityCampaign };
	SkirmishGameState(HOUSETYPE house, int level, Mode mode = Mode::Skirmish,
                          CityDifficulty difficulty = CityDifficulty::Easiest);
        SkirmishGameState();
        static bool hasDemoScenario();

	int Execute(float dt) override;
        void JustMadeInactive() override;
	virtual const char* GetName() { return "SkirmishGameState"; }

    protected:
	virtual void resize();
	virtual void draw();

    private:
        bool loadScenario();
        bool cityGame() const { return m_mode == Mode::City || m_mode == Mode::CityCampaign; }
        void updateHud();
        void updateProductionButton();
        void updateBuildingShortcuts();
        bool cycleBuildChoice(int64_t steps);
        std::size_t buildChoice(const BuilderClass& builder) const;

        std::string m_scenario;
        Mode m_mode = Mode::Skirmish;
        CityDifficulty m_cityDifficulty = CityDifficulty::Easiest;
        int m_scenarioNumber = 1;
        std::string m_cityCaption;
        BoringButton* m_overlayButton = nullptr;
        BoringButton* m_formationButton = nullptr;
        BoringButton* m_fundingButton = nullptr;
        int m_shownSpice = -1;
        bool m_briefingPending = false;
        bool m_trackOutcome = false;
        bool m_paused = false;
        bool m_restartRequested = false;
        SkirmishOutcome m_outcome = SkirmishOutcome::Ongoing;
        BoringButton* m_pauseButton = nullptr;
        std::map<uint32_t, std::size_t> m_buildChoices;
        BoringButton* m_previousBuildButton = nullptr;
        BoringButton* m_nextBuildButton = nullptr;
        BoringButton* m_productionButton = nullptr;
        BoringButton* m_cancelBuildButton = nullptr;
        BoringButton* m_holdTrainingButton = nullptr;
        enum BuildingShortcut { Yard, Factory, Airport, BuildingShortcutCount };
        std::array<BoringButton*, BuildingShortcutCount> m_buildingShortcuts{};
        std::array<std::optional<uint32_t>, BuildingShortcutCount> m_buildingTargets{};
        BoringButton* m_restartButton = nullptr;
        Widget* m_radar = nullptr;
};

#endif // DUNE_STATES_SKIRMISHGAME_H
