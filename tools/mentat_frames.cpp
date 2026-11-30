// Extract reference frames for modeling from the player's own Dune II data.
#include <eastwood/Exception.h>
#include <eastwood/PakFile.h>
#include <eastwood/PalFile.h>
#include <eastwood/WsaFile.h>

#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace fs = std::filesystem;

int main(int argc, char** argv) try
{
    if (argc < 4) {
        std::cerr << "usage: mentat-frames DATA_DIR OUTPUT_DIR TRIKE.WSA [WINDTRAP.WSA ...]\n";
        return 2;
    }
    const fs::path data(argv[1]), output(argv[2]);
    std::fstream colors(data/"DUNE.PAK", std::ios::in | std::ios::binary);
    std::fstream plates(data/"MENTAT.PAK", std::ios::in | std::ios::binary);
    if (!colors || !plates)
        throw std::runtime_error("DUNE.PAK and MENTAT.PAK are required");
    eastwood::PakFile dune(colors), mentat(plates);
    dune.open("IBM.PAL");
    const auto palette = eastwood::PalFile(dune).getPalette();
    fs::create_directories(output);
    for (int i = 3; i < argc; ++i) {
        const fs::path name(argv[i]);
        if (name.filename() != name || !mentat.exists(name.string()))
            throw std::runtime_error("unknown Mentat plate: " + name.string());
        mentat.open(name.string());
        eastwood::WsaFile frames(mentat,palette);
        for (unsigned frame = 0; frame < frames.size(); ++frame) {
            const auto path = output / (name.stem().string()+"-"+std::to_string(frame)+".bmp");
            std::ofstream bmp(path,std::ios::binary);
            auto original = frames.getSurface(frame);
            if (!bmp || !original.saveBMP(bmp) || !bmp.flush())
                throw std::runtime_error("could not write " + path.string());
#ifdef HAVE_EASTWOOD_ART_SCALERS
            const auto preview = output / (path.stem().string()+"-super-xbr.bmp");
            std::ofstream display(preview,std::ios::binary);
            if (!display || !original.getScaled(eastwood::SuperXbr2X).saveBMP(display) || !display.flush())
                throw std::runtime_error("could not write " + preview.string());
#endif
        }
        mentat.close();
    }
} catch (const eastwood::Exception& e) {
    std::cerr << e.getMessage() << '\n';
    return 1;
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
