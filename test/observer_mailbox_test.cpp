#include "../src/misc/ObserverMailbox.h"

#include <algorithm>
#include <chrono>
#include <stdexcept>
#include <thread>

using namespace std::chrono_literals;

int main(int argc, char** argv)
{
    if (argc != 2) return 2;
    BattleObserver::Mailbox box(argv[1]);
    int seen = 0;
    const auto deadline = std::chrono::steady_clock::now() + 25s;
    while (seen < 5 && std::chrono::steady_clock::now() < deadline) {
        if (!box.pump([&](bool fresh) {
            ++seen;
            if (fresh != (seen == 1)) throw std::runtime_error("unexpected reset");
            const auto actor = [](int id, int x, bool owned, bool selected) {
                return "[" + std::to_string(id) + ",\"Trike\"," + std::to_string(x) +
                    ",8,0,16," + (owned ? "1" : "0") + ",\"synthetic\",16,0,{\"unit\":1,\"structure\":0,\"hostile\":" +
                    (owned ? "0" : "1") + ",\"observer_selected\":" + (selected ? "true" : "false") + "}]";
            };
            // Group -> lost actor -> full map with reused ID -> enemy inspection -> clear.
            // Actors are well away from the first tile used by the pixel test.
            std::string frame = "{\"center\":[" + std::to_string(std::min(seen, 3)) +
                                ",0],\"objects\":[";
            if (seen == 1) frame += actor(7,72,true,true) + ",";
            frame += actor(8,88,true,seen <= 2) + "," + actor(9,104,seen < 4,seen == 4);
            frame += "],\"sheets\":{},";
            if (seen == 2) return frame + "\"tiles\":[[0,0,2,0]]}";
            if (seen > 3) return frame + "\"tiles\":[]}";
            return frame + "\"start\":[0,0],\"map\":[\"" + (seen == 1 ? "55551111" : "11111111") +
                "\"],\"texture_map\":[[0,0,0,0,0,0,0,0]],\"atlas\":[16,16,16,\"" + std::string(2048,'f') + "\"]}";
        })) return 3;
        std::this_thread::sleep_for(5ms);
    }
    return seen == 5 ? 0 : 1;
}
