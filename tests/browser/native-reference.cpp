// MIT · QenTerra. Test-only adapter for the released DSP. Input is existing, interleaved stereo PCM, not a generator.
#include "model.h"
#include <fstream>
#include <stdexcept>
#include <string>

static morph::Audio load(const char* path) {
    std::ifstream f(path,std::ios::binary);
    morph::Audio a;
    float pair[2];
    while(f.read(reinterpret_cast<char*>(pair),sizeof(pair))){
        a.ch[0].push_back(pair[0]);a.ch[1].push_back(pair[1]);
    }
    if(!f.eof()||a.ch[0].empty())throw std::runtime_error("Invalid PCM input.");
    return a;
}
static void save(const morph::Audio& a,const char* path){
    std::ofstream f(path,std::ios::binary);if(!f)throw std::runtime_error("No output.");
    for(int i=0;i<a.frames();++i)for(int c=0;c<2;++c)
        f.write(reinterpret_cast<const char*>(&a.ch[c][i]),sizeof(float));
}
int main(int argc,char** argv){
    if(argc!=7)return 2;
    auto r=morph::render(load(argv[1]),load(argv[2]),std::stof(argv[3]),
        std::string(argv[4])=="stretch"?morph::Timing::stretch:morph::Timing::loop,{});
    save(*r.ab,argv[5]);save(*r.ba,argv[6]);return 0;
}
