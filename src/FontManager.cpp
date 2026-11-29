#include "FontManager.h"
#include "Log.h"
#include "ResMan.h"

FontManager::FontManager() = default;
FontManager::~FontManager() = default;

eastwood::FntFile* FontManager::getFont(std::string filename)
{
    auto& font = m_fonts[filename];
    if (!font)
    {
        LOG(LV_INFO, "Font", "Loading %s", filename.c_str());
        font = std::make_unique<eastwood::FntFile>(ResMan::Instance()->getFile(filename));
    }

    return font.get();
}
