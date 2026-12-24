#include "../src/model.h"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <limits>
#include <stdexcept>
using namespace morph;
void check(bool value,const char* error){if(!value)throw std::runtime_error(error);}
template<typename F> void rejects(F call){try{call();}catch(const std::exception&){return;}throw std::runtime_error("Expected processing rejection");}
int main(){try{
    namespace fs=std::filesystem;
    const auto root=fs::path(MORPH_FIXTURE_DIR);
    const auto a=decode((root/"stereo48.wav").string()).audio;
    auto b=*decode((root/"mono44.aiff").string()).audio;
    for(auto& channel:b.ch)channel.resize(channel.size()*3/4);
    for(const auto timing:{Timing::stretch,Timing::loop}){
        auto dry=render(*a,b,0.f,timing,{});
        check(dry.ab->ch==a->ch && dry.ba->ch==b.ch,"0% must preserve both inputs exactly");
        auto pair=render(*a,b,.73f,timing,{});
        check(pair.ab->frames()==a->frames()&&pair.ba->frames()==b.frames(),"Direction duration changed");
        check(pair.ab->ch!=a->ch && pair.ba->ch!=b.ch,"Both directional controls should act");
        auto reverse=render(b,*a,.73f,timing,{});
        check(pair.ba->ch==reverse.ab->ch && pair.ab->ch==reverse.ba->ch,"Source swapping broke channel independence");
        for(const auto& result:{pair.ab,pair.ba})for(const auto& c:result->ch)
            check(std::all_of(c.begin(),c.end(),[](float x){return std::isfinite(x)&&std::abs(x)<=1.f;}),"Non-finite or out-of-range processing");
    }
    auto silent=b;for(auto& channel:silent.ch)std::fill(channel.begin(),channel.end(),0.f);
    auto bypass=render(*a,silent,1.f,Timing::loop,{});check(bypass.ab->ch==a->ch&&bypass.ba->ch==silent.ch,"Silence must be respected");
    rejects([&]{render(*a,b,1.1f,Timing::loop,{});}); rejects([&]{render(*a,b,.8f,Timing::loop,[]{return true;});});
    for(auto& channel:b.ch)channel.resize(32);
    rejects([&]{render(*a,b,1.f,Timing::stretch,{});});
    b.ch[0][0]=std::numeric_limits<float>::quiet_NaN();
    rejects([&]{render(*a,b,.7f,Timing::loop,{});});
    std::cout<<"Directional, silence, invalid-input and exact dry checks passed.\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
