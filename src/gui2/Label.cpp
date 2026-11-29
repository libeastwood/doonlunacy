#include "FontManager.h"
#include "Gfx.h"
#include "Log.h"

#include <algorithm>
#include <sstream>

#include "gui2/Label.h"

Label::Label(std::string caption, int textColor, int bgColor, int maxLineLength)
{
    m_textColor = textColor;
    m_bgColor = bgColor;
    m_maxLineLength = maxLineLength;
    m_caption = caption;
    m_redraw = true;
	m_resizeRatio = 0;
	m_resize = false;
}

Label::~Label()
{
}

void Label::drawBackground(uint16_t textw, uint16_t texth, uint16_t numLines)
{
    m_surface.reset(new Image(UPoint(textw + 4-(textw%4), texth * numLines) ) );
    m_surface->recolor(0, m_bgColor);
}

void Label::redraw()
{
    auto* font = FontManager::Instance()->getFont("INTRO:INTRO.FNT");
    std::vector<std::string> lines;
    std::istringstream caption(m_caption);
    for (std::string paragraph; std::getline(caption, paragraph);)
    {
        if (!m_maxLineLength)
        {
            lines.push_back(std::move(paragraph));
            continue;
        }

        std::istringstream words(paragraph);
        std::string line;
        for (std::string word; words >> word;)
        {
            if (!line.empty() && line.size() + 1 + word.size() > m_maxLineLength)
            {
                lines.push_back(std::move(line));
                line.clear();
            }

            if (!line.empty())
                line += ' ';
            line += word;
        }
        lines.push_back(std::move(line));
    }

    if (lines.empty())
        lines.emplace_back();

    uint16_t lineHeight = 0;
    uint16_t width = 0;
    std::vector<uint16_t> widths(lines.size());
    for (std::size_t i = 0; i < lines.size(); ++i)
    {
        font->extents(lines[i], widths[i], lineHeight);
        width = std::max(width, widths[i]);
    }

    drawBackground(width, lineHeight, lines.size());
    if (m_surface)
    {
        const auto size = m_surface->getSize();
        const int textHeight = lineHeight * static_cast<int>(lines.size());
        const int top = m_maxLineLength ? 0 : (size.y - textHeight) / 2;
        for (std::size_t i = 0; i < lines.size(); ++i)
        {
            const int left = m_maxLineLength ? 0 : (size.x - widths[i]) / 2;
            m_surface->renderText(lines[i], font, left, top + lineHeight * static_cast<int>(i), m_textColor);
        }

        if (m_resizeRatio)
            m_surface = m_surface->getResized(m_resizeRatio);
        if (m_resize)
            m_surface = m_surface->getResized();
        setSize(m_surface->getSize());
    }
    m_redraw = false;
}

void Label::setLabel(std::string caption)
{
    m_caption = caption;
    m_redraw = true;
}

void Label::draw(Image& dest, SPoint off)
{
    if (!m_visible) return;

    if (m_redraw)
        redraw();

    if (m_surface)
        m_surface->blitTo(dest, UPoint(off.x + x, off.y + y));

}

TransparentLabel::TransparentLabel(std::string caption, int textColor, int maxLineLength) : Label(caption, textColor, 0, maxLineLength)
{
}

void TransparentLabel::drawBackground(uint16_t textw, uint16_t texth, uint16_t numLines)
{
    m_surface.reset(new Image(UPoint(textw + 4-(textw%4), texth * numLines) ) );
    m_surface->setColorKey();
}

GraphicsLabel::GraphicsLabel(ImagePtr background, std::string caption, int textColor, int maxLineLength) : Label(caption, textColor, 0, maxLineLength)
{
    changeBackground(background);
}


void GraphicsLabel::drawBackground(uint16_t textw, uint16_t texth, uint16_t numLines)
{
    m_surface = m_background ? m_background->getCopy() : nullptr;
}

GraphicsLabel::~GraphicsLabel()
{
}

void GraphicsLabel::changeBackground(ImagePtr background)
{
    m_background = std::move(background);
    redraw();
}

AnimationLabel::AnimationLabel(ConstUPoint origSize)
{
	m_curFrameStartTime = SDL_GetTicks();
	m_frameDurationTime = 1;
	m_curFrame = 0;
	m_origSize = origSize;
	setSize(m_origSize.getScaled());
}

AnimationLabel::AnimationLabel()
{
	m_curFrameStartTime = SDL_GetTicks();
	m_frameDurationTime = 1;
	m_curFrame = 0;
	m_origSize = UPoint(0,0);
}

AnimationLabel::~AnimationLabel()
{
}

void AnimationLabel::addFrame(ImagePtr animFrame, bool setColorKey) {
	if(m_origSize == UPoint(0,0))
		m_origSize = animFrame->getSize(), setSize(m_origSize.getScaled());
	else if(animFrame->getSize() != m_origSize)
        LOG(LV_ERROR, "AnimationLabel:", "Frame size %dx%d doesn't match %dx%d!",
				animFrame->getSize().x, animFrame->getSize().y, m_origSize.x, m_origSize.y);
	assert(animFrame->getSize() == m_origSize);

	if(setColorKey)
		animFrame->setColorKey();
	
	m_animFrames.push_back(animFrame);
}


void AnimationLabel::draw(Image& screen, SPoint off)
{
    if (!m_visible || m_animFrames.empty()) return;

	m_surface = m_animFrames[m_curFrame];
	if(m_surface->getSize() != getSize())
	{
		m_surface = m_surface->getResized();
		m_animFrames[m_curFrame] = m_surface;
	}

	screen.blitFrom(*m_surface, UPoint(off.x + x, off.y + y));

	if((SDL_GetTicks() - m_curFrameStartTime) > m_frameDurationTime && m_enabled) {
		m_curFrameStartTime = SDL_GetTicks();
		m_curFrame++;
		if(m_curFrame >= m_animFrames.size()) {
			m_curFrame = 0;
		}		
	}
}
