#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <span>

namespace morph::instrument::ui::optics {
using Point = juce::Point<float>;
using Rect = juce::Rectangle<float>;

// Coordinates are measured on the entire rendered Blender bezel, not guessed
// from a rectangular widget inset. Electrical coordinates (0..1) are shared by
// peaks, editable curves, handles and the inverse used by pointer gestures.
struct Lens {
    Rect frame;

    Point onFrame(float u, float v) const noexcept {
        return { frame.getX() + u * frame.getWidth(), frame.getY() + v * frame.getHeight() };
    }
    Point project(Point uv) const noexcept {
        const auto x = 2 * uv.x - 1, y = 2 * uv.y - 1;
        return onFrame(.5f + .437f*x*(1-.045f*x*x-.047f*y*y),
                       .5f + .325f*y*(1-.115f*x*x-.025f*y*y));
    }
    Point unproject(Point p) const noexcept {
        const auto tx = ((p.x-frame.getX())/juce::jmax(1.f,frame.getWidth())-.5f)/.437f;
        const auto ty = ((p.y-frame.getY())/juce::jmax(1.f,frame.getHeight())-.5f)/.325f;
        // Beyond the bezel only the saturated stage value matters. A bounded
        // solve prevents a far outside drag from jumping to an unrelated root.
        const auto bound = [](float x){ return juce::jlimit(-1.25f,1.25f,x); };
        auto x=bound(tx), y=bound(ty);
        for (int i=0;i<5;++i) {
            const auto xx=x*x, yy=y*y, xy=x*y;
            const auto a=1-.135f*xx-.047f*yy, b=-.094f*xy;
            const auto c=-.23f*xy, d=1-.115f*xx-.075f*yy, det=a*d-b*c;
            const auto ex=x*(1-.045f*xx-.047f*yy)-tx;
            const auto ey=y*(1-.115f*xx-.025f*yy)-ty;
            x=bound(x-(d*ex-b*ey)/det); y=bound(y-(a*ey-c*ex)/det);
        }
        return { (x+1)*.5f,(y+1)*.5f };
    }
    juce::Path aperture() const {
        juce::Path p;
        auto at=[this](float x,float y){ return onFrame(x,y); };
        p.startNewSubPath(at(.5f,.144f));
        p.cubicTo(at(.76f,.145f),at(.912f,.157f),at(.947f,.267f));
        p.cubicTo(at(.962f,.385f),at(.962f,.612f),at(.947f,.727f));
        p.cubicTo(at(.913f,.847f),at(.76f,.852f),at(.5f,.852f));
        p.cubicTo(at(.24f,.852f),at(.087f,.847f),at(.053f,.727f));
        p.cubicTo(at(.038f,.612f),at(.038f,.385f),at(.053f,.267f));
        p.cubicTo(at(.087f,.157f),at(.24f,.145f),at(.5f,.144f));
        p.closeSubPath();
        return p;
    }
};

// The preview's appearance is applied to measured min/max bins, never to a
// generated decorative trace. Downsampling retains extrema, upsampling keeps
// the last bin and interpolates its neighbours.
inline void signal(juce::Graphics& g, Lens lens, std::span<const float> lows,
                   std::span<const float> highs, bool dim) {
    using namespace juce;
    if (lows.empty() || lows.size()!=highs.size() || lens.frame.isEmpty()) return;
    Graphics::ScopedSaveState save(g);
    if (!g.reduceClipRegion(lens.aperture())) return;
    const auto n=static_cast<int>(lows.size());
    const int cols=jlimit(2,740,roundToInt(lens.frame.getWidth()*.87f));
    Path shape,outline;
    auto edge=[&](int i,bool upper) {
        const auto& bins=upper?highs:lows;
        const auto u=float(i)/float(cols-1);
        float amp=0;
        if (cols<n) {
            for (int k=i*n/cols;k<(i+1)*n/cols;++k)
                amp=upper?jmax(amp,bins[size_t(k)]):jmin(amp,bins[size_t(k)]);
        } else {
            const auto t=u*float(n-1); const auto a=int(t), b=jmin(a+1,n-1);
            amp=jmap(t-float(a),bins[size_t(a)],bins[size_t(b)]);
        }
        amp=std::isfinite(amp)?jlimit(upper?0.f:-1.f,upper?1.f:0.f,amp):0.f;
        return lens.project({u,.5f-.47f*amp});
    };
    auto first=edge(0,true);shape.startNewSubPath(first);outline.startNewSubPath(first);
    for (int i=1;i<cols;++i) {auto pt=edge(i,true);shape.lineTo(pt);outline.lineTo(pt);}
    for (int i=cols-1;i>=0;--i) {
        auto pt=edge(i,false);shape.lineTo(pt);
        if (i==cols-1) outline.startNewSubPath(pt);else outline.lineTo(pt);
    }
    shape.closeSubPath();
    const Colour phosphor(0xffbde2ad), core(0xffccecc1);
    g.setColour(phosphor.withAlpha(dim?.045f:.105f));g.fillPath(shape);
    g.setColour(phosphor.withAlpha(dim?.045f:.13f));g.strokePath(outline,PathStrokeType(dim?2.1f:2.55f));
    g.setColour(core.withAlpha(dim?.42f:.93f));g.strokePath(outline,PathStrokeType(dim?.78f:.96f));
}
}
