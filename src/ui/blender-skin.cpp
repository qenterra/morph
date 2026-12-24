#include "blender-skin.h"
#include "MorphSkinData.h"
#include <array>
#include <cstring>
#include <mutex>

namespace morphui::skin {
using namespace juce;
namespace {
constexpr std::array names{
    "chassis-900.png","chassis-720.png","control-rail.png","badge.png","about-plate.png",
    "crt-body.png","crt-body-empty.png","crt-glass.png","dial-morph-poses.png","dial-output-poses.png",
    "led-off.png","led-ready.png","led-error.png",
    "crt-body-right.png","crt-body-empty-right.png","crt-glass-right.png","crt-phosphor-motion.png"};
static_assert(names.size()==size_t(Part::count));
struct Entry { std::once_flag decoded; Image pixels; };
struct Insets { int side,top,bottom; };
// Edges retain their physical radius at any aspect ratio. Cut boundaries
// are integral both in source and destination, including odd host widths.
void split(Graphics& g,Part part,Rectangle<int> r,Insets in,int density,float alpha=1.f){
    const auto& im=image(part);
    if(!im.isValid()||r.isEmpty()||alpha<=0.f)return;
    Graphics::ScopedSaveState save(g);
    g.setOpacity(alpha);g.setImageResamplingQuality(Graphics::mediumResamplingQuality);
    const int dx=std::min(in.side,r.getWidth()/2), dy=std::min(in.top,r.getHeight()/2),
              db=std::min(in.bottom,r.getHeight()-dy);
    const int xs[]{r.getX(),r.getX()+dx,r.getRight()-dx,r.getRight()};
    const int ys[]{r.getY(),r.getY()+dy,r.getBottom()-db,r.getBottom()};
    const int sx[]{0,in.side*density,im.getWidth()-in.side*density,im.getWidth()};
    const int sy[]{0,in.top*density,im.getHeight()-in.bottom*density,im.getHeight()};
    for(int y=0;y<3;++y)for(int x=0;x<3;++x)
        if(xs[x+1]>xs[x]&&ys[y+1]>ys[y])
            g.drawImage(im,xs[x],ys[y],xs[x+1]-xs[x],ys[y+1]-ys[y],
                        sx[x],sy[y],sx[x+1]-sx[x],sy[y+1]-sy[y]);
}
}
const char* filename(Part p){return names[size_t(p)];}
namespace {
Image decode(const char* file){
    for(int i=0;i<MorphSkinData::namedResourceListSize;++i)
        if(std::strcmp(MorphSkinData::originalFilenames[i],file)==0){
            int n=0; auto* b=MorphSkinData::getNamedResource(MorphSkinData::namedResourceList[i],n);
            if(b&&n>0)return ImageFileFormat::loadFrom(b,size_t(n));
        }
    return {};
}
}
const Image& image(Part p){
    static std::array<Entry,names.size()> entries;
    auto& e=entries[size_t(p)];
    std::call_once(e.decoded,[&]{e.pixels=decode(filename(p));});
    return e.pixels;
}
void draw(Graphics& g,Part p,Rectangle<float> r,float opacity){
    const auto& im=image(p);if(!im.isValid()||r.isEmpty()||opacity<=0.f)return;
    Graphics::ScopedSaveState save(g);g.setOpacity(opacity);
    g.setImageResamplingQuality(Graphics::mediumResamplingQuality);
    g.drawImage(im,r,RectanglePlacement::stretchToFit);
}
void cabinet(Graphics& g,Rectangle<int> r,bool compact){
    split(g,compact?Part::chassis720:Part::chassis900,r,compact?Insets{22,53,39}:Insets{22,66,43},2);
}
void rail(Graphics& g,Rectangle<int> r){split(g,Part::rail,r,{12,9,9},2);}
void plate(Graphics& g,Rectangle<int> r){split(g,Part::about,r,{15,15,15},2);}
const Image& caps(Cap cap,Finish finish){
    static constexpr std::array names{"play-source","play-result","stop-source","stop-result",
        "load","replace","relink","clear","save-wav","about","close","stretch","loop"};
    static constexpr std::array states{"normal","selected","disabled"};
    static_assert(names.size()==size_t(Cap::count));
    static std::array<Entry,names.size()*states.size()> sheets;
    auto& entry=sheets[size_t(cap)*states.size()+size_t(finish)];
    std::call_once(entry.decoded,[&]{
        const auto file=String("cap-")+names[size_t(cap)]+"-"+states[size_t(finish)]+".png";
        entry.pixels=decode(file.toRawUTF8());
    });
    return entry.pixels;
}
void drawCap(Graphics& g,Rectangle<int> r,Cap cap,Finish finish,float depth){
    const auto& im=caps(cap,finish);
    if(!im.isValid()||r.isEmpty())return;
    const int count=finish==Finish::disabled?1:5,w=im.getWidth()/count;
    const int i=roundToInt(jlimit(0.f,1.f,depth)*float(count-1));
    Graphics::ScopedSaveState save(g);g.setOpacity(1.f);
    g.setImageResamplingQuality(Graphics::highResamplingQuality);
    g.drawImage(im,r.getX(),r.getY(),r.getWidth(),r.getHeight(),i*w,0,w,im.getHeight());
}
void drawDial(Graphics& g,Rectangle<float> r,Part p,double value,float opacity){
    const auto& sheet=image(p);
    if(!sheet.isValid()||r.isEmpty())return;
    const auto index=roundToInt(jlimit(0.,1.,value)*80.);
    const int width=sheet.getWidth()/9;
    const auto cell=sheet.getClippedImage({(index%9)*width,(index/9)*width,width,width});
    Graphics::ScopedSaveState save(g);g.setOpacity(opacity);
    g.setImageResamplingQuality(Graphics::highResamplingQuality);
    g.drawImage(cell,r,RectanglePlacement::stretchToFit);
}
void drawPhosphor(Graphics& g,Rectangle<float> r,int phase){
    const auto& sheet=image(Part::phosphorAtlas);
    if(!sheet.isValid()||r.isEmpty())return;
    const auto area=r.toNearestInt();
    const int w=sheet.getWidth()/4,h=sheet.getHeight()/4;
    Graphics::ScopedSaveState save(g);g.setOpacity(1.f);
    g.setImageResamplingQuality(Graphics::mediumResamplingQuality);
    g.drawImage(sheet,area.getX(),area.getY(),area.getWidth(),area.getHeight(),(phase&3)*w,((phase>>2)&3)*h,w,h);
}
}
