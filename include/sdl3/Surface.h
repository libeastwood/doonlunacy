#ifndef DOONLUNACY_SDL3_SURFACE_H
#define DOONLUNACY_SDL3_SURFACE_H

#include <SDL3pp/SDL3pp_surface.h>
#include <eastwood/Surface.h>

#include <array>
#include <optional>
#include <stdexcept>

namespace doonlunacy::sdl {

class Surface : public eastwood::Surface {
public:
    Surface() = default;

    explicit Surface(const eastwood::Surface& pixels)
        : eastwood::Surface(pixels)
    {
        if (pixels)
            bind();
    }

    Surface(int width, int height, uint8_t bpp, const eastwood::Palette& palette)
        : eastwood::Surface(width, height, bpp, palette)
    {
        bind();
    }

    Surface(const Surface& source)
        : Surface(static_cast<const eastwood::Surface&>(source))
    {
        Uint32 key;
        if (source.surface_ && SDL_GetSurfaceColorKey(source, &key))
            SDL_SetSurfaceColorKey(*this, true, key);
    }

    operator SDL_Surface*() const { return surface_ ? surface_->get() : nullptr; }

protected:
    bool setPalette(const eastwood::Palette& colors, int firstColor = 0)
    {
        if (!surface_ || firstColor < 0 || firstColor > 256 ||
            colors.size() > 256 - firstColor)
            return false;
        if (!colors)
            return true;

        auto updated = _palette;
        auto input = colors;
        std::array<SDL::ColorRaw, 256> values;
        for (int i = 0; i < colors.size(); ++i) {
            const auto color = input[i];
            values[i] = {color.r, color.g, color.b, 255};
            updated[firstColor + i] = color;
        }

        surface_->GetPalette().SetColors({values.data(), colors.size()}, firstColor);
        _palette = std::move(updated);
        return true;
    }

private:
    void bind()
    {
        if (_bpp != 8 || _palette.size() > 256 || _width <= 0 || _height <= 0)
            throw std::invalid_argument("Expected an 8-bit game surface");
        auto initial = _palette;
        _palette = eastwood::Palette(256);
        surface_.emplace(SDL::Point{_width, _height}, SDL::PIXELFORMAT_INDEX8,
                         static_cast<uint8_t*>(*this), _pitch);
        SDL::Palette palette(256);
        std::array<SDL::ColorRaw, 256> black;
        black.fill({0, 0, 0, 255});
        palette.SetColors(black);
        surface_->SetPalette(palette);
        setPalette(initial);
    }

    std::optional<SDL::Surface> surface_;
};

}

#endif
