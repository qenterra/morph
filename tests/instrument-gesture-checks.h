// Exercise the product editor and processor together. A value write without a
// surrounding gesture is insufficient for a host recording in touch mode.
void nativeAutomationGestures(){
    mi::InstrumentProcessor processor;
    struct Trace final : AudioProcessorParameter::Listener {
        std::vector<std::pair<int, char>> events;
        void parameterValueChanged(int i,float) override { events.emplace_back(i,'v'); }
        void parameterGestureChanged(int i,bool down) override { events.emplace_back(i,down?'+':'-'); }
    } trace;
    auto& params=processor.getParameters();
    for(auto* p:params)p->addListener(&trace);
    struct Detach { const Array<AudioProcessorParameter*>& ps; Trace& trace;
        ~Detach(){for(auto* p:ps)p->removeListener(&trace);}
    } detach{params,trace};
    auto index=[&](const char* id){
        for(auto* p:params)if(auto* identified=dynamic_cast<AudioProcessorParameterWithID*>(p);identified&&identified->paramID==id)return p->getParameterIndex();
        throw std::runtime_error(std::string("Missing host parameter: ")+id);
    };
    auto expect=[&](const char* id,const char* sequence,const char* error){
        std::vector<std::pair<int,char>> wanted;
        for(auto* c=sequence;*c;++c)wanted.emplace_back(index(id),*c);
        require(trace.events==wanted,error);trace.events.clear();
    };
    std::unique_ptr<AudioProcessorEditor> editor(processor.createEditor());
    auto& dial=as<Slider>(*editor,"morph");
    auto mouse=[](Component& target,Point<float> pt,Point<float> down,int modifiers){
        const auto now=Time::getCurrentTime();
        return MouseEvent(Desktop::getInstance().getMainMouseSource(),pt,ModifierKeys(modifiers),1,0,0,0,0,
                          &target,&target,now,down,now,1,pt!=down);
    };
    const Point<float> start{15,45};const int left=ModifierKeys::leftButtonModifier;
    dial.mouseDown(mouse(dial,start,start,left));
    for(auto delta:{4,9,16})dial.mouseDrag(mouse(dial,start.translated(0,-delta),start,left));
    dial.mouseUp(mouse(dial,start.translated(0,-16),start,0));
    expect("morph","+vvv-","Morph drag: expected one begin, three values, one end on Morph alone");
    auto& output=as<Slider>(*editor,"output");output.keyPressed(KeyPress(KeyPress::downKey));
    expect("output","+v-","Output key edit did not bracket its parameter");
    click(*editor,"free");expect("alignment","+v-","Alignment click did not bracket its parameter");
    click(*editor,"link-1");
    // Unlinking snapshots the current Morph position to the dimension. Both
    // writes are intentional, but neither a morph nor an Output touch is.
    const std::vector<std::pair<int,char>> unlinked{
        {index("pitchLink"),'+'},{index("pitchLink"),'v'},{index("pitchLink"),'-'},
        {index("pitch"),'+'},{index("pitch"),'v'},{index("pitch"),'-'}};
    require(trace.events==unlinked,"Unlink did not isolate link and pitch edits");trace.events.clear();
    auto& pitch=as<Slider>(*editor,"dimension-1");
    pitch.mouseDown(mouse(pitch,start,start,left));
    pitch.mouseDrag(mouse(pitch,start.translated(0,-8),start,left));
    pitch.mouseUp(mouse(pitch,start.translated(0,-8),start,0));
    expect("pitch","+v-","Independent blend dial touched the global or wrong dimension");

    auto& env=as<ui::Envelope>(*editor,"amplitude-envelope");
    const auto attack=env.points()[0];
    env.mouseDown(mouse(env,attack,attack,left));
    for(auto dx:{4,9})env.mouseDrag(mouse(env,attack.translated(dx,0),attack,left));
    env.mouseUp(mouse(env,attack.translated(9,0),attack,0));
    expect("envAttack","+vv-","Envelope pointer drag did not isolate Attack");

    const auto freshAttack=env.points()[0];
    env.mouseDown(mouse(env,freshAttack,freshAttack,left));
    env.mouseDrag(mouse(env,freshAttack.translated(5,0),freshAttack,left));
    click(*editor,"wave-mode");expect("envAttack","+v-","Hiding an envelope did not release its touch");
    click(*editor,"envelope-mode");
    env.mouseDrag(mouse(env,freshAttack.translated(10,0),freshAttack,left));
    require(trace.events.empty(),"A cancelled pointer restarted a stale envelope gesture");
    env.mouseUp(mouse(env,freshAttack,freshAttack,0));

    click(*editor,"mod-source-1");expect("modSource","+v-","Modulation source click not bracketed");
    auto& graph=as<Component>(*editor,"mod-plot");
    const Point<float> low{14,40};
    graph.mouseDown(mouse(graph,low,low,left));graph.mouseDrag(mouse(graph,low.translated(0,-9),low,left));
    graph.mouseUp(mouse(graph,low.translated(0,-9),low,0));
    expect("modLow","+vv-","Modulation graph drag did not isolate the lower limit");
    auto& bend=as<Slider>(*editor,"bend-range");
    // Exercise the same synchronous slider callbacks used by JUCE during a drag.
    bend.onDragStart();bend.setValue(8,sendNotificationSync);bend.setValue(11,sendNotificationSync);bend.onDragEnd();
    expect("bend","+vv-","Performance slider did not keep a continuous touch");
    click(*editor,"mod-source-0");expect("modSource","+v-","Returning to Manual did not bracket its parameter");

    dial.mouseDown(mouse(dial,start,start,ModifierKeys::rightButtonModifier));
    dial.mouseUp(mouse(dial,start,start,0));require(trace.events.empty(),"Right click touched automation");
    dial.mouseDown(mouse(dial,start,start,left));editor.reset();
    expect("morph","+-","Closing the editor left Morph automation touched");
}
