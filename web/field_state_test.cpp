#include "field_state.hpp"
#include <cassert>
int main() {
    using namespace dlweb;
    Field control, switched;
    assert(switched.select(View::SDL,10));
    assert(switched.order(View::SDL,10,12*scale,12*scale));
    assert(control.order(View::SDL,10,12*scale,12*scale));
    for(int i=0;i<100;++i) {
        const auto digest=switched.digest();
        auto next=switched.view==View::SDL?View::Godot:View::SDL;
        const auto old=switched.view;
        assert(switched.switch_to(next));
        assert(switched.digest()==digest);
        assert(!switched.order(old,10,0,0));
        assert(!switched.select(old,11));
        assert(!switched.set_paused(old,true));
        assert(switched.digest()==digest);
        switched.advance(); control.advance();
        assert(switched.digest()==control.digest());
    }
    assert(switched.transitions==100 && switched.selected==10);
    assert(switched.view==View::SDL);
    assert(switched.set_paused(View::SDL,true));
    auto before=switched.digest(); switched.advance();
    assert(switched.digest()==before);
    assert(!switched.order(View::SDL,20,0,0));
    assert(!switched.order(View::SDL,10,limit+1,0));
}
