#include "states/State.h"

#include "Log.h"
#include "Settings.h"
#include "SoundPlayer.h"

#include <assert.h>

State::State()
{
    mp_parent = NULL;
    set = Settings::Instance();
    m_song = NULL;
}

State::~State()
{
    if(m_song != NULL)
        delete m_song;
}


void State::JustMadeActive()
{
    LOG(LV_INFO, "State", "--> %s just made active", GetName());
}

void State::JustMadeInactive()
{
    LOG(LV_INFO, "State", "<-- %s just made inactive", GetName());
}

void State::PopState()
{ 
    mp_parent->PopState(); 
}

void State::playMusic()
{
    if (!m_song || !set->GetMusic())
        return;

    auto* player = SoundPlayer::Instance();
    // A streamed song can finish between two queries.
    const auto* current = player->getCurrentSong();
    if (!current || current->filename != m_song->filename || current->track != m_song->track)
        player->playMusic(m_song->filename, m_song->track);
}

//-------------------------------------------------------------------

StateMachine::StateMachine()
{
}

StateMachine::~StateMachine()
{
    if (State* state = GetCurrentState())
        state->JustMadeInactive();
}

void StateMachine::PushState(State* state)
{
    std::unique_ptr<State> next(state);
    if (State* current = GetCurrentState())
        current->JustMadeInactive();

    m_stateStack.push_front(std::move(next));
    state->SetParent(this);
    state->JustMadeActive();
}

void StateMachine::PopState()
{
    State* state = GetCurrentState();
    if (!state)
        return;

    state->JustMadeInactive();

    // A widget can pop its own state from a click handler. Detach its
    // container immediately and keep it alive until the event has returned.
    m_retiredStates.splice(m_retiredStates.end(), m_stateStack, m_stateStack.begin());

    if (State* current = GetCurrentState())
        current->JustMadeActive();
    else if (mp_parent)
        mp_parent->PopState();
}

int StateMachine::Execute(float dt)
{
    m_retiredStates.clear();
    DataCache::Instance()->freeGameData();
    State* state = GetCurrentState();
    if (!state)
        return -1;

    state->playMusic();
    if (state->Execute(dt) == -1 && GetCurrentState() == state)
        PopState();

    return 0;
}
