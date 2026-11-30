#include "states/SingleMenu.h"
#include "states/SkirmishGame.h"
#include "CampaignCheckpoint.h"

#include "gui2/Button.h"
#include "gui2/VBox.h"

#include "states/HouseChoiceMenu.h"
#include "states/SkirmishMenu.h"

#include <boost/bind.hpp>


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
        mp_parent->PushState(new SkirmishGameState(HOUSE_ATREIDES, loadCityCheckpoint(),
                                                   SkirmishGameState::Mode::CityCampaign));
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

