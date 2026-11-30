#pragma once
#include "states/State.h"
#include "Network/MatchSession.h"
#include "PlatformSDL.h"
#include <memory>

State* multiplayerMenu();

class MultiplayerGame final : public State {
public:
    MultiplayerGame(int mission, std::unique_ptr<MatchSession> network = {}, bool duel = false);
    ~MultiplayerGame() override;
    int Execute(float dt) override;
    const char* GetName() override { return "MultiplayerGame"; }
    void JustMadeActive() override;
    void JustMadeInactive() override;
    bool split() const;
    bool mouseEvent(const SDL_Event& event, float scaleX, float scaleY);
private:
    struct Match;
    std::unique_ptr<Match> match;
};
