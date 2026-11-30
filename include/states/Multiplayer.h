#pragma once
#include "states/State.h"
#include "Network/MatchSession.h"
#include "PlatformSDL.h"
#include <memory>
#include <functional>

struct Rect;

State* multiplayerMenu();

class MultiplayerGame final : public State {
public:
    MultiplayerGame(int mission, std::unique_ptr<MatchSession> network = {}, bool duel = false,
                    CityDifficulty difficulty = CityDifficulty::Easiest);
    ~MultiplayerGame() override;
    int Execute(float dt) override;
    const char* GetName() override { return "MultiplayerGame"; }
    void JustMadeActive() override;
    void JustMadeInactive() override;
    std::function<void(const std::string&)> onConnectionLost;
    bool split() const;
    Rect viewport(unsigned seat) const;
    bool mouseEvent(const SDL_Event& event, float scaleX, float scaleY);
private:
    struct Match;
    std::unique_ptr<Match> match;
};
