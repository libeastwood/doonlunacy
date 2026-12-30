#include "../src/misc/ObserverMailbox.h"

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
    while (seen < 3 && std::chrono::steady_clock::now() < deadline) {
        if (!box.pump([&](bool fresh) {
            ++seen;
            if (fresh != (seen == 1)) throw std::runtime_error("unexpected reset");
            // A full map, a delta revealing a peak, then a replacement map.
            std::string frame = "{\"center\":[" + std::to_string(seen) +
                                ",0],\"objects\":[],\"sheets\":{},";
            if (seen == 2) return frame + "\"tiles\":[[0,0,2,0]]}";
            return frame + "\"start\":[0,0],\"map\":[\"" + (seen == 1 ? "5555" : "1111") +
                "\"],\"texture_map\":[[0,0,0,0]],\"atlas\":[16,16,16,\"" + std::string(2048,'f') + "\"]}";
        })) return 3;
        std::this_thread::sleep_for(5ms);
    }
    return seen == 3 ? 0 : 1;
}
