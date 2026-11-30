#include <array>
#include "states/CutSceneState2.h"

#include <algorithm>
#include <cmath>
#include <sstream>
#include <stdexcept>

#include <eastwood/CpsFile.h>
#include <eastwood/Exception.h>
#include <eastwood/WsaFile.h>

#include "Application.h"
#include "DataCache.h"
#include "FontManager.h"
#include "GameData.h"
#include "Gfx.h"
#include "PythonObjects.h"
#include "ResMan.h"
#include "Settings.h"
#include "Sfx.h"
#include "SoundPlayer.h"
#include "gui2/Button.h"
#include "gui2/Frame.h"

namespace {

class SkipButton : public TransparentButton
{
public:
    using TransparentButton::TransparentButton;

private:
    bool handleKeyDown(KeyInput* key) override
    {
        if (key->sym != SDLK_ESCAPE)
            return false;
        onClick();
        return true;
    }
};

UPoint scaledSize(UPoint size)
{
    const auto scaled = size.getScaled();
    return UPoint(std::max<int>(scaled.x, 1), std::max<int>(scaled.y, 1));
}

void appendFrames(std::vector<ImagePtr>& timeline, const std::vector<ImagePtr>& frames,
                  const Rect& loop, int hold)
{
    for (int i = 0; i < static_cast<int>(frames.size()); ++i) {
        timeline.push_back(frames[i]);
        if (i != loop.x)
            continue;

        timeline.insert(timeline.end(), loop.h, frames[i]);
        for (int repeat = 0; repeat < loop.w; ++repeat)
            timeline.insert(timeline.end(), frames.begin() + loop.y, frames.begin() + i + 1);
    }
    timeline.insert(timeline.end(), hold, frames.back());
}

}

CutSceneState::CutSceneState(std::string name)
    : CutSceneState(python::import("cutscenes").attr(name.c_str())) {}

CutSceneState::CutSceneState(HOUSETYPE house, int mission)
    : CutSceneState(python::import("cutscenes").attr("palace_interludes")[
          python::make_tuple(std::array{"atreides", "ordos", "harkonnen"}.at(house), mission)]) {}

CutSceneState::CutSceneState(const python::object& scenes)
{
    scenes_ = getPyObjectVector<python::object>(scenes);
    font_ = FontManager::Instance()->getFont("INTRO:INTRO.FNT");

    picture_ = new Frame();
    subtitles_ = new Frame();
    skip_ = new SkipButton(set->GetResolution());
    skip_->onClick.connect([this] { skipped_ = true; });
    m_backgroundFrame->addChild(skip_);
    m_backgroundFrame->addChild(picture_);
    m_backgroundFrame->addChild(subtitles_);
    updateLayout();
}

void CutSceneState::JustMadeInactive()
{
    auto* sound = SoundPlayer::Instance();
    sound->stopSound(0);
    sound->stopMusic();
    Application::Instance()->SetPalette();
    MenuBaseState::JustMadeInactive();
}

void CutSceneState::loadScene()
{
    const auto& scene = scenes_[sceneIndex_];
    const auto fps = python::extract<double>(scene.attr("fps"))();
    const auto hold = python::extract<int>(scene.attr("hold"))();
    if (!std::isfinite(fps) || fps <= 0 || hold < 0)
        throw std::runtime_error("Invalid cutscene frame rate or hold time");
    frameDuration_ = 1.0 / fps;
    pictureOffset_ = python::extract<SPoint>(scene.attr("animPosition"));
    textOffset_ = python::extract<SPoint>(scene.attr("textPosition"));
    textColor_ = python::extract<unsigned int>(scene.attr("textColor"));
    fadeIn_ = python::extract<bool>(scene.attr("fadeIn"));
    fadeOut_ = python::extract<bool>(scene.attr("fadeOut"));

    std::vector<ImagePtr> images;
    std::string filename;
    if (!getPyObject(scene.attr("filename"), &filename)) {
        const auto palette = python::extract<std::string>(scene.attr("palette"))();
        auto image = std::make_shared<Image>(UPoint(1, 1));
        image->setPalette(DataCache::Instance()->getPalette(palette));
        image->fillRect(0);
        images.push_back(std::move(image));
    } else if (filename.ends_with(".CPS")) {
        const auto palette = python::extract<std::string>(scene.attr("palette"))();
        const auto colors = DataCache::Instance()->getPalette(palette);
        auto& data = ResMan::Instance()->getFile(filename);
        eastwood::CpsFile cps(data, colors);
        images.push_back(std::make_shared<Image>(cps.getSurface()));
    } else {
        const auto palette = python::extract<std::string>(scene.attr("palette"))();
        const bool continuation = python::extract<bool>(scene.attr("continuation"));
        // A second lookup in the same PAK would replace the open animation stream.
        const auto colors = DataCache::Instance()->getPalette(palette);
        auto& data = ResMan::Instance()->getFile(filename);
        try {
            eastwood::WsaFile wsa(data, colors, continuation ? lastFrame_ : eastwood::Surface());
            const python::object still = scene.attr("stillFrame");
            const bool single = !nonePyObject(still);
            const uint32_t first = single ? python::extract<uint32_t>(still)() : 0;
            if (first >= wsa.size())
                throw std::runtime_error("Missing cutscene frame in " + filename);
            const auto end = single ? first + 1 : wsa.size();
            for (uint32_t i = first; i < end; ++i) {
                auto frame = wsa.getSurface(i);
                images.push_back(std::make_shared<Image>(frame));
                if (i + 1 == end)
                    lastFrame_ = std::move(frame);
            }
        } catch (const eastwood::Exception& error) {
            throw std::runtime_error(filename + ": " + error.getMessage().c_str());
        }
    }
    if (images.empty())
        throw std::runtime_error("Cutscene has no frames: " + filename);

    Rect loop(-1, 0, 0, 0);
    if (getPyObject(scene.attr("loop"), &loop)) {
        if (loop.y < 0 || loop.y > loop.x)
            throw std::runtime_error("Invalid cutscene loop: " + filename);
        // Some animations have fewer frames in the Westwood demo.
        const int last = static_cast<int>(images.size()) - 1;
        loop.x = std::min<int>(loop.x, last);
        loop.y = std::min<int>(loop.y, last);
    }
    frames_.clear();
    appendFrames(frames_, images, loop, hold);
    frameIndex_ = 0;
    displayedFrame_.reset();
    scaledFrame_.reset();
    subtitle_.clear();
    text_.clear();
    sounds_.clear();

    if (!nonePyObject(scene.attr("text"))) {
        const auto captions = getPyObjectVector<python::object>(scene.attr("text"));
        for (const auto& entry : captions) {
            const auto frame = python::extract<std::size_t>(entry[0])();
            const auto value = entry[1];
            python::extract<int> index(value);
            if (!index.check())
                text_[frame] = python::extract<std::string>(value)();
            else if (python::extract<std::string>(scene.attr("textTable"))() == "game")
                text_[frame] = DataCache::Instance()->getInterludeString(index());
            else
                text_[frame] = DataCache::Instance()->getIntroString(index());
            std::replace(text_[frame].begin(), text_[frame].end(), '\r', '\n');
        }
    }
    if (set->GetSound() && !nonePyObject(scene.attr("sound"))) {
        const auto cues = python::extract<python::dict>(scene.attr("sound"))();
        const auto keys = cues.keys();
        for (int i = 0; i < python::len(keys); ++i) {
            const auto key = keys[i];
            const auto frame = python::extract<std::size_t>(key)();
            const python::object value = cues[key];
            SoundPtr sound = std::make_shared<GameSound>();
            if (PyTuple_Check(value.ptr())) {
                for (int j = 0; j < python::len(value); ++j)
                    sound = concatSound(sound, DataCache::Instance()
                        ->getGameData(getPyObjectType(value[j], 0))->getSound());
            } else {
                sound = DataCache::Instance()->getGameData(getPyObjectType(value, 0))->getSound();
            }
            sounds_[frame] = std::move(sound);
        }
    }

    std::size_t frameCount = frames_.size();
    if (!text_.empty())
        frameCount = std::max(frameCount, text_.rbegin()->first + static_cast<std::size_t>(std::ceil(fps * 2)));
    for (const auto& [frame, sound] : sounds_) {
        if (sound && sound->size() && sound->frequency() && sound->channels()) {
            const double seconds = sound->size() /
                (2.0 * sound->channels() * sound->frequency());
            frameCount = std::max(frameCount, frame + static_cast<std::size_t>(std::ceil(fps * seconds)));
        }
    }
    frames_.resize(frameCount, frames_.back());

    const python::object music = scene.attr("song");
    if (!nonePyObject(music)) {
        python::extract<int> introTrack(music);
        if (introTrack.check())
            SoundPlayer::Instance()->playMusic(MUSIC_INTRO, introTrack());
        else
            SoundPlayer::Instance()->playMusic(python::extract<std::string>(music[0])(),
                                              python::extract<int>(music[1])());
    }
    enterFrame();
    subtitles_->setVisible(!subtitle_.empty());
}

void CutSceneState::enterFrame()
{
    if (const auto entry = text_.find(frameIndex_); entry != text_.end()) {
        subtitle_ = entry->second;
        updateLayout();
    }
    if (const auto entry = sounds_.find(frameIndex_); entry != sounds_.end())
        SoundPlayer::Instance()->playSound(entry->second, 0);
}

void CutSceneState::updateLayout()
{
    resolution_ = set->GetResolution();
    m_container->setSize(resolution_);
    if (m_backgroundFrame->getSize() != resolution_) {
        const auto background = std::make_shared<Image>(resolution_);
        background->fillRect(0);
        m_backgroundFrame->changeBackground(background);
        skip_->setSize(resolution_);
        displayedFrame_.reset();
    }

    subtitles_->setVisible(!subtitle_.empty());
    if (subtitle_.empty())
        return;
    auto text = std::make_shared<Image>(UPoint(320, 50));
    text->setPalette(DataCache::Instance()->getPalette("INTRO:INTRO.PAL"));
    text->fillRect(0);
    text->setColorKey();
    std::istringstream lines(subtitle_);
    std::string line;
    int y = 0;
    while (std::getline(lines, line)) {
        uint16_t width, height;
        font_->extents(line, width, height);
        text->renderText(line, font_, (320 - width) / 2, y, textColor_);
        y += height;
    }
    auto scaled = text->getResized(scaledSize(text->getSize()));
    subtitles_->changeBackground(scaled);
    const auto offset = textOffset_.getScaled();
    subtitles_->setPosition(SPoint(offset.x, (resolution_.y - scaled->getSize().y) / 2 + offset.y));
}

void CutSceneState::updatePicture()
{
    const auto& frame = frames_[frameIndex_];
    if (frame != displayedFrame_) {
        displayedFrame_ = frame;
        scaledFrame_ = frame->getResized(scaledSize(frame->getSize()));
        const auto offset = pictureOffset_.getScaled();
        const auto size = scaledFrame_->getSize();
        picture_->setPosition(SPoint(std::max(0, (resolution_.x - size.x) / 2 + offset.x),
                                     std::max(0, (resolution_.y - size.y) / 2 + offset.y)));
    }
    const double position = frameIndex_ * frameDuration_ + elapsed_;
    const double remaining = frames_.size() * frameDuration_ - position;
    constexpr double fadeDuration = 0.4;
    const double fade = std::min(fadeIn_ ? position / fadeDuration : 1.0,
                                 fadeOut_ ? remaining / fadeDuration : 1.0);
    auto palette = scaledFrame_->getPalette();
    auto image = scaledFrame_;
    if (fade < 1.0) {
        for (uint16_t i = 0; i < palette.size(); ++i) {
            auto& color = palette[i];
            color.r = static_cast<uint8_t>(color.r * fade);
            color.g = static_cast<uint8_t>(color.g * fade);
            color.b = static_cast<uint8_t>(color.b * fade);
        }
        image = scaledFrame_->getCopy();
        image->setPalette(palette);
    }
    Application::Instance()->Screen().setPalette(palette);
    picture_->changeBackground(image);
}

int CutSceneState::Execute(float dt)
{
    if (skipped_ || scenes_.empty())
        return -1;

    if (frames_.empty())
        loadScene();
    else
        elapsed_ += dt;

    while (elapsed_ >= frameDuration_) {
        elapsed_ -= frameDuration_;
        if (++frameIndex_ == frames_.size()) {
            if (++sceneIndex_ == scenes_.size())
                return -1;
            loadScene();
        } else {
            enterFrame();
        }
    }
    if (resolution_ != set->GetResolution())
        updateLayout();
    updatePicture();
    return 0;
}
