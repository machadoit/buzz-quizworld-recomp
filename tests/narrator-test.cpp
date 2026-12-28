#undef NDEBUG
#include "../port/mod_audio.h"
#include <cassert>
#include <cmath>

int main() {
    using namespace buzz_narrator;
    assert(enabled());
    submit("Jak nazywa si\xc4\x99 stolica Polski?");
    present();
    float output[960]{};
    bool heard = false;
    for (int i=0; i<420 && !heard; ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
        buzz_audio::mix(output,480);
        heard = std::any_of(output,output+960,[](float x){return std::abs(x) > .0001f;});
    }
    assert(heard);
    submit({});
    std::fill_n(output,960,0.f);
    buzz_audio::mix(output,480);
    assert(!box.ready.load());
    for (float x : output) assert(x==0);
    // A reply past the start deadline must never begin playing.
    box.serial=current.load();
    box.cursor=0;
    startBy.store({});
    box.ready.store(true);
    assert(!box.active() && box.ready.load());
    startBy.store(Clock::now()-std::chrono::seconds(1));
    assert(!box.active());
    std::puts("Narrator playback, cancellation and expiry passed");
}
