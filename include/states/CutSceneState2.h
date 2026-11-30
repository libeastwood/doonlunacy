#ifndef DUNE_STATES_CUTSCENESTATE_H
#define DUNE_STATES_CUTSCENESTATE_H

#include <map>
#include <string>
#include <vector>

#include <boost/python.hpp>
#include <eastwood/FntFile.h>
#include <eastwood/Surface.h>

#include "Definitions.h"
#include "houses.h"
#include "Point.h"
#include "states/MenuBase.h"

class Frame;
class TransparentButton;

class CutSceneState : public MenuBaseState
{
public:
    explicit CutSceneState(std::string scene);
    CutSceneState(HOUSETYPE house, int mission);

    const char* GetName() override { return "CutSceneState"; }
    int Execute(float dt) override;
    void JustMadeInactive() override;

private:
    explicit CutSceneState(const boost::python::object& scenes);
    void loadScene();
    void enterFrame();
    void updateLayout();
    void updatePicture();

    Frame* picture_ = nullptr;
    Frame* subtitles_ = nullptr;
    TransparentButton* skip_ = nullptr;
    eastwood::FntFile* font_ = nullptr;
    eastwood::Surface lastFrame_;
    std::vector<boost::python::object> scenes_;
    std::vector<ImagePtr> frames_;
    std::map<std::size_t, std::string> text_;
    std::map<std::size_t, SoundPtr> sounds_;
    std::size_t sceneIndex_ = 0;
    std::size_t frameIndex_ = 0;
    double elapsed_ = 0;
    double frameDuration_ = 0;
    UPoint resolution_{0, 0};
    SPoint pictureOffset_;
    SPoint textOffset_;
    unsigned int textColor_ = 0;
    bool fadeIn_ = false;
    bool fadeOut_ = false;
    bool skipped_ = false;
    std::string subtitle_;
    ImagePtr displayedFrame_;
    ImagePtr scaledFrame_;
};

#endif
