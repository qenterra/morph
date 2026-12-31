#pragma once
#include "preset-browser-operations.h"

namespace morph::instrument::ui::patch {
inline void Browser::paintListBoxItem(int i,Graphics& g,int w,int h,bool highlighted){
    auto* e=row(i);if(!e)return;auto& m=e->metadata;
    const auto first=roundToInt(list.getWidth()*.48f),second=roundToInt(list.getWidth()*.25f);
    g.fillAll(highlighted?activeFill:ground);
    if(highlighted){g.setColour(lavender);g.fillRect(0,0,2,h);}
    bool playing=cached.active.id==m.id;
    auto leading=Rectangle<float>(9.f,h*.5f-6.f,12.f,12.f);
    if(e->problem.isNotEmpty())text(g,"!",{8,0,13,h},14,amber,true);
    else if(playing){glyph(g,Glyph::play,leading,lavender,true);}
    else if(e->favorite)glyph(g,Glyph::star,leading,lavender,true);
    text(g,m.name,{26,0,first-32,h},15,highlighted?type:sub,highlighted);
    text(g,m.category.isEmpty()?String::fromUTF8("—"):m.category,{first+5,0,second-9,h},13.8f,sub);
    text(g,m.author.isEmpty()?String::fromUTF8("—"):m.author,{first+second+4,0,w-first-second-7,h},13.8f,sub);
    g.setColour(rule.withAlpha(.55f));g.drawHorizontalLine(h-1,8.f,float(w-8));
}
inline void Browser::resized(){
    body.setBounds(getLocalBounds());sheet.setBounds(getLocalBounds());
    const int w=getWidth(),h=getHeight(),right=divider();constexpr int left=178;
    close.setBounds(w-143,16,119,33);search.setBounds(left+14,16,narrow?w-left-306:right-left-26,33);
    details.setVisible(narrow);details.setBounds(w-264,16,109,33);details.setButtonText(detailOpen?"Hide details":"Details");
    const auto detailAction=detailOpen?"Hide selected preset details":"Show selected preset details";
    details.setTitle(detailAction);details.setTooltip(detailAction);
    importButton.setBounds(22,h-105,87,33);more.setBounds(117,h-105,37,33);
    for(int i=0;i<5;++i)scopes[i].setBounds(15,107+i*32,left-29,30);
    banks.setBounds(22,318,left-44,32);types.setBounds(22,381,left-44,32);tagChoice.setBounds(22,444,left-44,32);
    clear.setBounds(20,490,left-40,29);
    int l=left+14;int listW=right-l-12;int c1=roundToInt(listW*.48f),c2=roundToInt(listW*.25f);
    sort[0].setBounds(l+18,74,c1-18,32);sort[1].setBounds(l+c1-3,74,c2,32);
    sort[2].setBounds(l+c1+c2-4,74,listW-c1-c2+4,32);
    list.setBounds(l,108,listW,h-161);emptyMessage.setBounds(list.getBounds().reduced(10).withHeight(130).translated(0,12));
    int dx=right+19,dw=w-dx-24;syncInspectorVisibility(current()!=nullptr);
    star.setBounds(w-53,78,31,31);load.setBounds(dx,h-107,dw,37);
    for(int i=0;i<3;++i){const int start=i*(dw-12)/3,end=(i+1)*(dw-12)/3;
        audition[i].setBounds(dx+start+i*6,263,end-start,32);}
    stop.setBounds(w-78,225,54,30);positionDescription();
    repaint();
}
inline void Browser::paint(Graphics& g){
    const int w=getWidth(),h=getHeight(),d=divider(),dx=d+19,dw=w-dx-24;
    constexpr int left=178;g.fillAll(ground);
    g.setColour(rail);g.fillRect(0,0,w,64);g.fillRect(0,65,left,h-65-47);if(detailVisible())g.fillRect(d,65,w-d,h-65-47);
    g.setColour(rule);g.drawHorizontalLine(64,0.f,float(w));g.drawVerticalLine(left,65.f,(float)h-47);
    if(detailVisible())g.drawVerticalLine(d,65.f,(float)h-47);
    g.drawHorizontalLine(h-47,0.f,(float)w);
    text(g,"Presets",{22,10,140,44},23,type,true);
    text(g,"Library",{22,75,150,26},14,sub,true);
    text(g,"Bank",{22,292,138,21},13,sub,true);text(g,"Type",{22,355,138,21},13,sub,true);text(g,"Tag",{22,418,138,21},13,sub,true);
    g.setColour(rule);g.drawHorizontalLine(280,22,float(left-22));g.drawHorizontalLine(107,(float)left+14,(float)d-12);
    if(detailVisible()){
        auto* e=current();
        if(e){auto& m=e->metadata;
            const auto titleWidth=dw-33;const bool wraps=GlyphArrangement::getStringWidthInt(font(20,true),m.name)>titleWidth;
            g.setColour(type);g.setFont(font(20,true));g.drawFittedText(m.name,{dx,83,titleWidth,52},Justification::topLeft,2,1.f);
            String owner=m.author.isEmpty()?"Unknown author":m.author;
            text(g,owner,{dx,wraps?139:113,dw,22},14.5f,sub);
            auto describe=[&](String label,String value,int y){
                text(g,label,{dx,y,62,20},13,quiet);text(g,value.isEmpty()?String::fromUTF8("—"):value,{dx+63,y,dw-63,20},13.5f,type);};
            describe("Type",m.category,163);describe("Bank",m.bank,186);
            g.setColour(rule);g.drawHorizontalLine(219,float(dx),float(w-24));
            text(g,"Preview",{dx,229,dw-58,25},14.6f,type,true);
            for(int i=0;i<2;++i){
                auto sy=310+i*29;auto mark=Rectangle<int>(dx,sy,19,19);
                g.setColour(field);g.fillRoundedRectangle(mark.toFloat(),3);
                text(g,i?"B":"A",mark,12.5f,lavender,true,Justification::centred);
                String label=e->problem.isNotEmpty()?"Unavailable":summaryId!=selected?String::fromUTF8("Reading…"):summary.frames[i]>0?summary.names[i]:"No sample";
                String length=summaryId==selected&&summary.frames[i]>0?String(double(summary.frames[i])/rate,2)+" s":String{};
                text(g,label,{dx+26,sy-2,dw-78,24},13.4f,sub);text(g,length,{w-78,sy-2,54,24},12,quiet,false,Justification::centredRight);
            }
            const bool description=m.notes.isNotEmpty()||e->problem.isNotEmpty();
            if(description)text(g,e->problem.isNotEmpty()?"Unavailable":"Notes",{dx,377,dw,21},13,e->problem.isNotEmpty()?amber:quiet,true);
            if(!m.tags.isEmpty()){
                // A recovery message occupies the same space as the preset notes.
                const int tagsTop=description?accessibleDetails.getBottom()+12:377;
                text(g,"Tags",{dx,tagsTop,dw,21},13,quiet,true);text(g,m.tags.joinIntoString(", "),{dx,tagsTop+21,dw,23},13.5f,sub);
            }
        }else{text(g,"No preset selected",{dx,88,dw,32},16,quiet);}
    }
    String count=String(getNumRows())+(getNumRows()==1?" preset":" presets");
    text(g,count,{22,h-43,143,36},13,quiet);
    auto feedback=notice.isNotEmpty()?notice:busy||cached.loading?String::fromUTF8("Preparing sound…"):String{};
    text(g,feedback,{left+16,h-43,w-left-40,36},13.5f,problem?amber:sub,false,Justification::centredRight);
}
} // namespace morph::instrument::ui::patch
