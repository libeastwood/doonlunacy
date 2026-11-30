#include "states/SingleMenu.h"
#include "states/SkirmishGame.h"
#include "CampaignCheckpoint.h"

#include "gui2/Button.h"
#include "gui2/VBox.h"

#include "states/HouseChoiceMenu.h"
#include "states/SkirmishMenu.h"

#include <boost/bind.hpp>

namespace {
class CityCampaignMenu final : public MainMenuBaseState {
public:
    CityCampaignMenu()
    {
        start = new BoringButton("");
        start->setSize(SPoint(bw, bh));
        start->onClick.connect([this] {
            mp_parent->PushState(new SkirmishGameState(HOUSE_ATREIDES, progress.mission,
                SkirmishGameState::Mode::CityCampaign, progress.difficulty));
        });
        m_vbox->addChild(start);
        level = new BoringButton("");
        level->setSize(SPoint(bw, bh));
        level->onClick.connect([this] {
            const auto next = (static_cast<size_t>(progress.difficulty) + 1) % cityDifficultyNames.size();
            progress.difficulty = static_cast<CityDifficulty>(next);
            showDifficulty();
        });
        m_vbox->addChild(level);
        auto* back = new BoringButton("Back");
        back->setSize(SPoint(bw, bh));
        back->onClick.connect([this] { PopState(); });
        m_vbox->addChild(back);
    }

    const char* GetName() override { return "CityCampaignMenu"; }
    void JustMadeActive() override
    {
        MainMenuBaseState::JustMadeActive();
        progress = loadCityProgress();
        start->setCaption("Play city mission " + std::to_string(progress.mission));
        showDifficulty();
    }

private:
    void showDifficulty() { level->setCaption(std::string("Difficulty: ") + cityDifficultyName(progress.difficulty)); }
    CityCheckpoint progress;
    BoringButton* start;
    BoringButton* level;
};
}

SingleMenuState::SingleMenuState()
{
    m_butCampaign = new BoringButton("Campaign");
    m_butCampaign->setSize(SPoint(bw, bh));
    m_butCampaign->onClick.connect(
            boost::bind(&SingleMenuState::doCampaign, this) );
   
    m_vbox->addChild(m_butCampaign);

    m_butCustom = new BoringButton("Custom Game");
    m_butCustom->setSize(SPoint(bw,bh));
    m_butCustom->onClick.connect(
            boost::bind(&SingleMenuState::doSkirmish, this) );
   
    m_vbox->addChild(m_butCustom);

    m_butSkirmish = new BoringButton("Skirmish");
    m_butSkirmish->setSize(SPoint(bw, bh));
    m_butSkirmish->onClick.connect(
            boost::bind(&SingleMenuState::doSkirmish, this) );
   
    m_vbox->addChild(m_butSkirmish);

    m_butLoad = new BoringButton("Continue campaign");
    m_butLoad->setSize(SPoint(bw, bh));
    m_butLoad->onClick.connect([this] {
        if (auto checkpoint = loadCampaignCheckpoint())
            mp_parent->PushState(new SkirmishGameState(checkpoint->house, checkpoint->scenario,
                                                       SkirmishGameState::Mode::Campaign));
    });
   
    m_vbox->addChild(m_butLoad);

    auto* city = new BoringButton("City campaign");
    city->setSize(SPoint(bw, bh));
    city->onClick.connect([this] {
        mp_parent->PushState(new CityCampaignMenu());
    });
    m_vbox->addChild(city);

    m_butCancel = new BoringButton("Cancel");
    m_butCancel->setSize(SPoint(bw, bh));
    m_butCancel->onClick.connect(
            boost::bind(&SingleMenuState::doCancel, this) );
   
    m_vbox->addChild(m_butCancel);

}

void SingleMenuState::JustMadeActive()
{
    MainMenuBaseState::JustMadeActive();
    m_butLoad->setEnabled(loadCampaignCheckpoint().has_value());
}

void SingleMenuState::doCampaign()
{
	printf("Campaign\n");
    mp_parent->PushState( new HouseChoiceMenuState() );

}
void SingleMenuState::doSkirmish()
{
    printf("Skirmish\n");
    mp_parent->PushState( new SkirmishMenuState() );

}

void SingleMenuState::doCancel()
{
    assert(mp_parent != NULL);
    PopState();
}

