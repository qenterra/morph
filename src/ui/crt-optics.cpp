#include "crt-optics.h"


namespace morphui::crt {
using namespace juce;
namespace {
const Colour phosphor(0xff9fdfaa), chart(0xff9cae91),
             sourceCore(0xffc0f1c6), resultCore(0xffceffd0);

void strand(Path& p,const Lens& lens,Point<float> from,Point<float> to){
    const auto a=lens.project(from.x,from.y);
    p.startNewSubPath(a);
    for(int i=1;i<=16;++i){
        const auto t=float(i)/16.f;
        const auto q=from+(to-from)*t;p.lineTo(lens.project(q.x,q.y));
    }
}
Path glassShape(Rectangle<float> r){
    const auto x=r.getX(),y=r.getY(),right=r.getRight(),bottom=r.getBottom(),c=r.getCentreX();
    const auto bow=jlimit(1.4f,3.8f,r.getHeight()*.038f);
    const auto corner=jlimit(6.f,12.f,r.getHeight()*.105f);
    const auto in=1.3f;
    Path p;
    p.startNewSubPath(x+corner,y+bow);
    p.cubicTo(x+r.getWidth()*.20f,y+bow*.34f,c-r.getWidth()*.18f,y,c,y);
    p.cubicTo(c+r.getWidth()*.19f,y,right-r.getWidth()*.18f,y+bow*.39f,right-corner,y+bow);
    p.cubicTo(right-in,y+bow+.8f,right,y+corner,right,y+corner*1.65f);
    p.lineTo(right,bottom-corner*1.65f);
    p.cubicTo(right,bottom-corner,right-in,bottom-bow-1.f,right-corner,bottom-bow);
    p.cubicTo(right-r.getWidth()*.19f,bottom+1.f,c+r.getWidth()*.18f,bottom,c,bottom);
    p.cubicTo(c-r.getWidth()*.17f,bottom,x+r.getWidth()*.21f,bottom+.6f,x+corner,bottom-bow);
    p.cubicTo(x+in,bottom-bow-.8f,x,bottom-corner,x,bottom-corner*1.65f);
    p.lineTo(x,y+corner*1.65f);
    p.cubicTo(x,y+corner,x+in,y+bow+.8f,x+corner,y+bow);p.closeSubPath();
    return p;
}
}

Point<float> Lens::project(float x,float y)const noexcept{
    return {area.getX()+area.getWidth()*(.5f+.447f*x*(1.f-.021f*y*y)),
            area.getY()+area.getHeight()*(.5f+.354f*y*(1.f-.086f*x*x))};
}
Path aperture(Rectangle<float> r){return glassShape(r);}
Path Lens::beam(float x)const{
    Path p;strand(p,*this,{x,-.90f},{x,.90f});return p;
}
Lens scopeLens(Rectangle<float> glass){
    return {glass};
}
void field(Graphics& g,const Lens& lens,bool contrast,bool hasSignal){
    Path lattice,cross,ticks;
    for(int i=-4;i<=4;++i){
        const auto x=float(i)*.235f;
        if(i!=0||hasSignal)strand(i==0?cross:lattice,lens,{x,-.83f},{x,.83f});
    }
    for(int i=-2;i<=2;++i){
        const auto y=float(i)*.41f;
        if(i!=0||hasSignal)strand(i==0?cross:lattice,lens,{-.975f,y},{.975f,y});
    }
    if(hasSignal){
        for(int i=-18;i<=18;++i){
            const auto x=float(i)*.0515f;
            if(i%5!=0)strand(ticks,lens,{x,-.019f},{x,.019f});
        }
        for(int i=-7;i<=7;++i){
            const auto y=float(i)*.1025f;
            if(i%4!=0)strand(ticks,lens,{-.0065f,y},{.0065f,y});
        }
    }
    g.setColour(chart.withAlpha(contrast?.25f:.185f));g.strokePath(lattice,PathStrokeType(.6f));
    if(hasSignal){
        g.setColour(chart.withAlpha(contrast?.54f:.33f));g.strokePath(cross,PathStrokeType(.65f));
        g.setColour(chart.withAlpha(contrast?.43f:.285f));g.strokePath(ticks,PathStrokeType(.6f));
    }
    if(!contrast){
        // Narrow, dark, stable lines. Sampling follows the optical map so that
        // their pattern bends with the glass rather than reading as an overlay.
        Path lines;
        for(float yy=3.f;yy<lens.area.getHeight()-2.f;yy+=3.0f){
            const auto v=yy*2.f/lens.area.getHeight()-1.f;
            strand(lines,lens,{-.986f,v},{.986f,v});
        }
        g.setColour(Colour(0xff080c09).withAlpha(.19f));g.strokePath(lines,PathStrokeType(.58f));
    }
}
void signal(Graphics& g,const Lens& lens,std::span<const float> lower,std::span<const float> upper,
            bool source,bool stale,bool contrast){
    const int columns=jlimit(2,740,int(lens.area.getWidth())),n=int(lower.size());
    if(n==0||upper.size()!=lower.size())return;
    std::array<Point<float>,740> lo{},hi{};
    Path positive,negative,envelope;
    constexpr float amplitude=.94f;
    for(int i=0;i<columns;++i){
        float low=0.f,high=0.f;
        if(columns>n){
            const float p=float(i*(n-1))/float(columns-1);
            const int a=int(p),b=jmin(a+1,n-1);
            low=jmap(p-float(a),lower[size_t(a)],lower[size_t(b)]);
            high=jmap(p-float(a),upper[size_t(a)],upper[size_t(b)]);
        }else{
            const int a=i*n/columns,b=jlimit(a+1,n,(i+1)*n/columns);
            for(int j=a;j<b;++j){low=jmin(low,lower[size_t(j)]);high=jmax(high,upper[size_t(j)]);}
        }
        const float u=2.f*float(i)/float(columns-1)-1.f;
        lo[size_t(i)]=lens.project(u,-amplitude*jlimit(-1.f,0.f,low));
        hi[size_t(i)]=lens.project(u,-amplitude*jlimit(0.f,1.f,high));
        if(i==0){
            positive.startNewSubPath(hi[0]);negative.startNewSubPath(lo[0]);envelope.startNewSubPath(hi[0]);
        }else{
            positive.lineTo(hi[size_t(i)]);negative.lineTo(lo[size_t(i)]);envelope.lineTo(hi[size_t(i)]);
        }
    }
    for(int i=columns-1;i>=0;--i)envelope.lineTo(lo[size_t(i)]);
    envelope.closeSubPath();
    const auto core=source?sourceCore:resultCore;
    if(!stale&&!contrast){
        g.setColour(phosphor.withAlpha(source?.14f:.175f));
        g.strokePath(positive,PathStrokeType(3.2f));g.strokePath(negative,PathStrokeType(3.2f));
    }
    g.setColour((contrast?Colours::white:phosphor).withAlpha(stale?.085f:contrast?.17f:source?.29f:.34f));
    g.fillPath(envelope);
    g.setColour(stale?Colour(0xff889886).withAlpha(.68f):contrast?Colours::white:core.withAlpha(.96f));
    g.strokePath(positive,PathStrokeType(contrast?1.2f:.94f));g.strokePath(negative,PathStrokeType(contrast?1.2f:.94f));
}
Colour highlight(){return Colour(0xffd7f6d5);}
Colour emptyLabel(){return Colour(0xffd1d9bf);}
}
