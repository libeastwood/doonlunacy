#pragma once
#include <array>
#include <algorithm>
#include <cstdint>
#include <sstream>

// Public asset-free handoff fixture, not the native GameMan campaign.
// All positions and ticks belong to this one C++ state, never to either view.
namespace dlweb {
constexpr int scale=256, limit=24*scale;
enum class View { SDL=0, Godot=1 };
struct Actor {
    int id, kind, x, z, tx, tz;
    bool owned, moving;
};
struct Field {
    std::array<Actor,7> actors{{
      {1,2,-10*scale,0,0,0,true,false},
      {2,3,-scale,-8*scale,0,0,true,false},
      {3,3,-8*scale,-9*scale,0,0,true,false},
      {10,0,scale,4*scale,7*scale,5*scale,true,true},
      {11,0,-4*scale,6*scale,4*scale,10*scale,true,true},
      {12,1,-4*scale,2*scale,12*scale,-7*scale,true,true},
      {20,0,13*scale,7*scale,15*scale,6*scale,false,true},
    }};
    View view=View::SDL;
    int selected=10;
    bool paused=false;
    uint64_t tick=0;
    unsigned transitions=0;
    Actor* find(int id) {
        for (auto& a:actors) if(a.id==id) return &a;
        return nullptr;
    }
    bool switch_to(View target) {
        if(target==view) return false;
        view=target; ++transitions; return true;
    }
    bool select(View source,int id) {
        if(source!=view) return false;
        auto* a=find(id);
        if(id!=-1 && (!a || !a->owned)) return false;
        selected=id; return true;
    }
    bool order(View source,int id,int x,int z) {
        auto* a=find(id);
        if(source!=view || paused || !a || !a->owned || a->kind>1 ||
           x < -limit || x > limit || z < -limit || z > limit) return false;
        a->tx=x; a->tz=z; a->moving=true; return true;
    }
    bool set_paused(View source,bool p) {
        if(source!=view) return false;
        paused=p; return true;
    }
    void advance() {
        if(paused) return;
        ++tick;
        for(auto& a:actors) {
            if(!a.moving) continue;
            const int speed=a.kind==1?12:24;
            a.x+=std::clamp(a.tx-a.x,-speed,speed);
            a.z+=std::clamp(a.tz-a.z,-speed,speed);
            if(a.x==a.tx && a.z==a.tz) {
                if(a.id==12) {
                    if(a.tx==12*scale){a.tx=-4*scale; a.tz=2*scale;}
                    else {a.tx=12*scale; a.tz=-7*scale;}
                } else a.moving=false;
            }
        }
    }
    uint32_t digest() const {
        uint32_t h=2166136261u;
        auto add=[&](uint64_t v){for(int i=0;i<8;++i){h^=uint8_t(v>>(8*i)); h*=16777619u;}};
        add(tick); add(selected); add(paused);
        for(const auto& a:actors) {
            add(a.id);add(a.kind);add(a.x);add(a.z);add(a.tx);add(a.tz);add(a.owned);add(a.moving);
        }
        return h;
    }
    std::string snapshot() const {
        std::ostringstream out;
        out << "{\"tick\":" << tick << ",\"digest\":" << digest()
            << ",\"selected\":" << selected << ",\"paused\":" << (paused?"true":"false")
            << ",\"view\":" << int(view) << ",\"transitions\":" << transitions << ",\"actors\":[";
        bool comma=false;
        for(const auto& a:actors) {
            if(comma) out << ',';
            comma=true;
            out << '[' << a.id << ',' << a.x << ',' << a.z << ',' << a.tx << ',' << a.tz << ']';
        }
        out << "]}";
        return out.str();
    }
};
}
