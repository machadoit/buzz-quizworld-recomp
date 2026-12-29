// Run in an isolated prepared directory with the helper and an empty voices
// directory. This integration test downloads the Polish model after consent.
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include "../port/narrator_control.h"
#include "../port/mod_audio.h"
#include <iostream>
using namespace buzz_narrator;
using namespace std::chrono_literals;
int main() {
    Control c;
    auto expect=[&](Control::Phase target,std::chrono::seconds timeout=10s){
        auto end=Clock::now()+timeout;
        std::string last;
        while(Clock::now()<end){
            c.poll();
            if(last!=c.label()){
                std::cout<<c.label()<<" "<<c.detail<<std::endl;
                last=c.label();
            }
            if(c.phase==target)return;
            if(c.phase==Control::error)break;
            std::this_thread::sleep_for(40ms);
        }
        throw std::runtime_error("unexpected narrator state");
    };
    if(enabled())return 1;
    c.start();expect(Control::consent);
    if(enabled())return 2;
    c.stop();expect(Control::off);
    c.start();expect(Control::consent);
    c.confirm();expect(Control::on,90s);
    if(!enabled())return 3;
    submit("Jak nazywa si\xc4\x99 stolica Polski?");
    present();
    for(int i=0;i<400 && !lastStarted.load();i++){
        std::this_thread::sleep_for(10ms);
        float audio[960]{};
        buzz_audio::mix(audio,480);
    }
    if(!lastStarted.load())return 4;
    c.stop();expect(Control::off);
    if(enabled())return 5;
    c.start();expect(Control::on);
    c.stop();expect(Control::off);
    std::cout<<"PASS default off, consent, cancel, download, playback, disable and offline reuse"<<std::endl;
}
