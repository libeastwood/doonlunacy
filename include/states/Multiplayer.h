#pragma once
#include "states/State.h"
#include "Network/MatchSession.h"
#include "PlatformSDL.h"
#include <memory>
#include <functional>
#include <utility>

struct Rect;

State* multiplayerMenu();

class MultiplayerGame final : public State {
public:
    MultiplayerGame(int mission, std::unique_ptr<MatchSession> network = {}, MatchHouses houses = MatchHouses::Shared,
                    CityDifficulty difficulty = CityDifficulty::Easiest);
    MultiplayerGame(int mission, std::unique_ptr<MatchSession> network, bool duel,
                    CityDifficulty difficulty = CityDifficulty::Easiest)
        : MultiplayerGame(mission, std::move(network), duel ? MatchHouses::AtreidesFirst : MatchHouses::Shared, difficulty) {}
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
