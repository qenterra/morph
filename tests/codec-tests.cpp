#include "../src/model.h"
#include <algorithm>
#include <array>
#include <bit>
#include <limits>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <numbers>
#include <stdexcept>
#include <vector>
namespace fs=std::filesystem;
using namespace morph;
void expect(bool v,const std::string& msg) { if(!v) throw std::runtime_error(msg); }
template<class F> void reject(F fn) { bool rejected=false; try{fn();}catch(const std::exception&){rejected=true;}expect(rejected,"Bad input accepted"); }
double diff(const Audio& a,const Audio& b) {
    expect(a.frames()==b.frames(),"duration mismatch"); double e=0;
    for(int c=0;c<2;++c) for(int i=0;i<a.frames();++i) e=std::max(e,std::abs(double(a.ch[c][i])-b.ch[c][i]));
    return e;
}
double spectral(const Audio& a,int c,double hz) {
    double x=0,y=0; int count=a.frames()-2048;
    for(int i=1024;i<a.frames()-1024;++i) {
        double phi=2*std::numbers::pi_v<double>*i*hz/rate, v=a.ch[c][i];
        x+=v*std::cos(phi);y+=v*std::sin(phi);
    }
    return 2*std::hypot(x,y)/count;
}
std::vector<char> readFile(const fs::path& p) {
    std::ifstream in(p,std::ios::binary);return {std::istreambuf_iterator<char>(in),{}};
}
void writeFile(const fs::path& p,const std::vector<char>& data) { std::ofstream out(p,std::ios::binary);out.write(data.data(),static_cast<std::streamsize>(data.size())); }
void changeShort(const fs::path& from,const fs::path& to,size_t point) {
    auto bytes=readFile(from); expect(bytes.size()>point,"missing test fixture");bytes.resize(point);writeFile(to,bytes);
}
int main(int argc,char** argv) {
    try {
        fs::path f=MORPH_FIXTURE_DIR;
        fs::path d=fs::temp_directory_path()/("morph-codec-test-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
        expect(fs::create_directory(d),"Could not create temporary test folder");
        struct Cleanup {fs::path d;bool keep;~Cleanup(){ std::error_code e; if(!keep)fs::remove_all(d,e); }} cleanup{d,argc>1 && std::string(argv[1])=="--keep"};
        const Audio reference=*decode((f/"stereo48.wav").string()).audio;
        for(const char* name:{"stereo48.wav","stereo48.flac","lossless.wv","float.wv","corrected.wv"}) {
            auto s=decode((f/name).string());
            expect(s.sourceChannels==2 && s.sourceRate==48000 && s.seconds==0.25 && s.filename==name,"metadata mismatch");
            double e=diff(reference,*s.audio);expect(e<=1./8388608.,"lossless content mismatch");
            if(std::string(name)=="corrected.wv")expect(s.warning.empty() && s.format.find("corrected")!=std::string::npos,"missing verified correction");
            std::cout<<name<<" error "<<e<<" "<<s.format<<"\n";
        }
        auto mono=decode((f/"mono44.aiff").string());
        expect(mono.sourceChannels==1 && mono.sourceRate==44100 && mono.audio->frames()==12000,"AIFF duration or SR");
        expect(mono.audio->ch[0]==mono.audio->ch[1],"mono must be duplicated");
        expect(std::abs(spectral(*mono.audio,0,311)-.22)<.003,"resampler changed fundamental level");
        auto vbr=decode((f/"mono44-vbr.mp3").string());
        expect(vbr.sourceChannels==1 && vbr.sourceRate==44100 && vbr.audio->frames()==12000 &&
               vbr.audio->ch[0]==vbr.audio->ch[1] && spectral(*vbr.audio,0,311)>.18, "VBR gapless MP3 duration, mono, or resampling");
        auto wide=decode((f/"wide96.flac").string());
        expect(wide.sourceRate==96000 && wide.audio->frames()==12000 &&
               std::abs(spectral(*wide.audio,0,1000)-.18)<.003 && spectral(*wide.audio,0,8000)<.0008,
               "96 kHz resampler passband/alias rejection");
        for(const char* name:{"stereo48.ogg","stereo48.mp3","core.wv"}) {
            auto s=decode((f/name).string());
            expect(s.sourceChannels==2 && s.sourceRate==48000 && std::abs(s.seconds-.25)<.06,"lossy duration/rate");
            const double l=spectral(*s.audio,0,311),r=spectral(*s.audio,1,619);
            std::cout<<name<<" "<<s.audio->frames()<<" frames; fundamentals "<<l<<" "<<r<<"\n";
            expect(l>.14 && l<.28 && r>.075 && r<.19 && spectral(*s.audio,1,311)<l*.3,"lossy spectral content or stereo routing");
            if(std::string(name)=="core.wv"){
                expect(s.warning.find("Lossy")!=std::string::npos && diff(reference,*s.audio)>1./8388608.,"missing lossy core identification");
            }

        }
        {
            Audio out=reference;out.ch[0][0]=-1.f;out.ch[0][1]=1.f;out.ch[1][0]=.12345671f;
            fs::path p=d/"export.wav";
            writeWav(p.string(),out);
            auto decoded=decode(p.string());
            expect(decoded.sourceChannels==2 && decoded.sourceRate==48000 && diff(*decoded.audio,out)<=1./8388608.,"export mismatch");
            auto good=readFile(p); out.ch[1][6000]=std::numeric_limits<float>::quiet_NaN();
            reject([&]{writeWav(p.string(),out);});expect(good==readFile(p),"failed encode replaced destination");
            int checks=0;reject([&]{writeWav(p.string(),reference,[&]{return ++checks>=3;});});
            expect(good==readFile(p),"cancelled encode replaced destination");
        }
        {
            Audio hot=reference;hot.ch[0][31]=1.25f;hot.ch[1][55]=-1.375f;hot.ch[0][19]=-0.f;
            const auto wav=d/"float-overrange.wav";writeWav(wav.string(),hot);
            const auto round=decode(wav.string());for(int c=0;c<2;++c)for(int i=0;i<hot.frames();++i)
                expect(std::bit_cast<uint32_t>(round.audio->ch[c][i])==std::bit_cast<uint32_t>(hot.ch[c][i]),"hot WAV conversion loses float samples");
        }
        for(auto [name,point]:std::array<std::pair<const char*,size_t>,5>{{{"stereo48.mp3",3200},{"stereo48.wav",2018},{"stereo48.ogg",2400},{"stereo48.flac",19000},{"lossless.wv",18000}}}) {
            auto p=d/name;changeShort(f/name,p,point);reject([&]{decode(p.string());});
        }
        auto bad=d/"bad.wv";fs::copy_file(f/"core.wv",bad);writeFile(d/"bad.wvc",{'b','a','d'});reject([&]{decode(bad.string());});
        reject([&]{ decode((f/"lossless.wv").string(),[]{return true;}); });
        writeFile(d/"empty.wav",{});reject([&]{decode((d/"empty.wav").string());});
        auto bytes=readFile(f/"stereo48.wav");bytes[22]=4;writeFile(d/"quad.wav",bytes);reject([&]{decode((d/"quad.wav").string());});
        // Forged lengths must be refused without allocating an advertised giant source.
        auto fl=readFile(f/"stereo48.flac");fl[21]=char((unsigned(fl[21])&240)|1);writeFile(d/"long.flac",fl);
        reject([&]{decode((d/"long.flac").string());});
        auto corrupt=readFile(f/"stereo48.ogg");corrupt[corrupt.size()-55]^=3;writeFile(d/"bitflip.ogg",corrupt);
        reject([&]{decode((d/"bitflip.ogg").string());});
        std::cout<<"Codec tests passed. "<<(cleanup.keep?d.string():"")<<"\n"; return 0;
    } catch (const std::exception& e) {std::cerr<<"Codec test failed: "<<e.what()<<"\n";return 1;}
}
