#ifndef DUNE_FONTMANAGER_H
#define DUNE_FONTMANAGER_H

#include <map>
#include <memory>

#include "Definitions.h"

#include <eastwood/FntFile.h>

#include "singleton.h"

class FontManager : public Singleton<FontManager>
{
    friend class Singleton<FontManager>;

    protected:
        FontManager();
        ~FontManager();

    public:
	eastwood::FntFile* getFont(std::string fn);

    private:
	std::map<std::string, std::unique_ptr<eastwood::FntFile>> m_fonts;
};

#endif // DUNE_FONTMANAGER_H
