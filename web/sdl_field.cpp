#include "field_state.hpp"
#include "sprite_data.hpp"
#include <SDL3/SDL.h>
#include <emscripten.h>
#include <cmath>
#include <string>
using namespace dlweb;
namespace {
Field field;
SDL_Window* window=nullptr;
SDL_Renderer* renderer=nullptr;
SDL_Texture* textures[4]{};
std::string json;
constexpr float W=960.f,H=640.f, unit=12.f;
float px(int x){return W/2 + float(x)/scale*unit;}
float py(int z){return H/2 + float(z)/scale*unit;}
int wx(float x){return int((x-W/2)*scale/unit);}
int wz(float z){return int((z-H/2)*scale/unit);}
bool loaded=false;
Uint64 last=0;
double accumulator=0;
void rect(float x,float y,float w,float h,Uint8 r,Uint8 g,Uint8 b) {
  SDL_FRect a{x,y,w,h}; SDL_SetRenderDrawColor(renderer,r,g,b,255); SDL_RenderFillRect(renderer,&a);
}
void loop(){
    SDL_Event e;
    while(SDL_PollEvent(&e)) {
        if(field.view!=View::SDL) continue;
        if(e.type==SDL_EVENT_MOUSE_BUTTON_DOWN) {
            float x=e.button.x,z=e.button.y;
            SDL_RenderCoordinatesFromWindow(renderer,x,z,&x,&z);
            if(e.button.button==SDL_BUTTON_LEFT){
                int id=-1; float best=40.f*40.f;
                for(auto& a:field.actors){
                    float d=(x-px(a.x))*(x-px(a.x))+(z-py(a.z))*(z-py(a.z));
                    if(a.owned && d<best){id=a.id;best=d;}
                }
                field.select(View::SDL,id);
            } else if(e.button.button==SDL_BUTTON_RIGHT)
                field.order(View::SDL,field.selected,wx(x),wz(z));
        }
    }
    Uint64 now=SDL_GetTicks();
    if(last) accumulator+=std::min<double>(now-last,100);
    last=now;
    while(accumulator>=1000.0/30.0){field.advance();accumulator-=1000.0/30.0;}
    if(field.view!=View::SDL) return;
    SDL_SetRenderDrawColor(renderer,30,24,19,255); SDL_RenderClear(renderer);
    rect(px(-limit),py(-limit),48*unit,48*unit,187,145,82);
    for(int z=-24;z<24;z+=2)for(int x=-24;x<24;x+=2) {
        const int n=(x*x+z*z+3*x*z+2000)%9;
        Uint8 k=Uint8(174+n*3);
        rect(px(x*scale),py(z*scale),2*unit,2*unit,k,Uint8(k*0.76f),Uint8(k*.44f));
    }
    rect(px(10*scale),py(-9*scale),4*unit,4*unit,178,105,48);
    for(const auto& a:field.actors) {
        const float size=a.kind==2?66.f:a.kind==3?55.f:a.kind==1?34.f:26.f;
        SDL_FRect dst{px(a.x)-size/2,py(a.z)-size/2,size,size};
        if(a.id==field.selected) {
            SDL_FRect r{dst.x-4,dst.y-4,dst.w+8,dst.h+8};
            SDL_SetRenderDrawColor(renderer,135,247,190,255); SDL_RenderRect(renderer,&r);
        }
        int frame=0;
        if(a.kind<2 && (a.tx!=a.x || a.tz!=a.z)){
            frame=(int(std::lround(std::atan2(double(a.tz-a.z),double(a.tx-a.x))*4/3.141592653589793))+8)%8;
        }
        SDL_FRect src{float(frame*64),0,64,64};
        SDL_RenderTexture(renderer,textures[a.kind],&src,&dst);
    }
    SDL_RenderPresent(renderer);
}
SDL_Texture* texture(const unsigned char* pixels,int width) {
    auto* surface=SDL_CreateSurfaceFrom(width,64,SDL_PIXELFORMAT_RGBA32,const_cast<unsigned char*>(pixels),width*4);
    if(!surface)return nullptr;
    auto* t=SDL_CreateTextureFromSurface(renderer,surface); SDL_DestroySurface(surface);
    if(t) SDL_SetTextureScaleMode(t,SDL_SCALEMODE_NEAREST);
    return t;
}
}
extern "C" {
EMSCRIPTEN_KEEPALIVE const char* dl_snapshot(){json=field.snapshot();return json.c_str();}
EMSCRIPTEN_KEEPALIVE int dl_ready(){return loaded;}
EMSCRIPTEN_KEEPALIVE int dl_switch(int target){return target>=0&&target<=1&&field.switch_to(View(target));}
EMSCRIPTEN_KEEPALIVE int dl_select(int source,int id){return source>=0&&source<=1&&field.select(View(source),id);}
EMSCRIPTEN_KEEPALIVE int dl_order(int source,int id,int x,int z){return source>=0&&source<=1&&field.order(View(source),id,x,z);}
EMSCRIPTEN_KEEPALIVE int dl_pause(int source,int paused){return source>=0&&source<=1&&field.set_paused(View(source),paused!=0);}
}
int main(){
    if(!SDL_Init(SDL_INIT_VIDEO)||!SDL_CreateWindowAndRenderer("Doon Lunacy SDL3",960,640,0,&window,&renderer))return 1;
    SDL_SetRenderLogicalPresentation(renderer,960,640,SDL_LOGICAL_PRESENTATION_LETTERBOX);
    textures[0]=texture(sprite_trike,512);textures[1]=texture(sprite_harvester,512);
    textures[2]=texture(sprite_refinery,64);textures[3]=texture(sprite_windtrap,64);
    for(auto* t:textures)if(!t)return 2;
    loaded=true;
    emscripten_set_main_loop(loop,0,1);
}
