// Isolated AUv2 validation: register the exact candidate factory only in this process.
// No plug-in installation, application launch, persistent registry edit, or sound output.
#import <AppKit/AppKit.h>
#import <AudioToolbox/AudioToolbox.h>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
static void require(bool x, const char* msg) { if (!x) { fprintf(stderr, "FAIL: %s\n",msg); std::exit(1); } }
static void check(OSStatus s, const char* msg) { if (s!=noErr) { fprintf(stderr, "FAIL: %s (%d)\n",msg,int(s)); std::exit(1); } }
int main(int argc, const char** argv) { @autoreleasepool {
    require(argc==2||argc==4,"pass AU bundle, optionally 220/880 Hz fixtures");
    NSURL* url=[NSURL fileURLWithPath:[NSString stringWithUTF8String:argv[1]] isDirectory:YES];
    CFBundleRef b=CFBundleCreate(nullptr,(__bridge CFURLRef)url);
    require(b && CFBundleLoadExecutable(b),"load actual bundle executable");
    auto factory = reinterpret_cast<AudioComponentFactoryFunction>(CFBundleGetFunctionPointerForName(b,CFSTR("Morph_InstrumentAUFactory")));
    require(factory != nullptr,"AU factory export");
    AudioComponentDescription d={'aumu','QmI1','Qent',0,0};
    NSDictionary* info=(__bridge NSDictionary*)CFBundleGetInfoDictionary(b);
    NSArray* registrations=info[@"AudioComponents"];
    NSNumber* version=registrations.firstObject[@"version"];
    require(version!=nil && version.unsignedIntValue==0x00010100,"bundle version 1.1.0");
    require([registrations.firstObject[@"name"] isEqualToString:@"QenTerra: Morph"],"Audio Unit display name");
    require([info[@"CFBundleIdentifier"] isEqualToString:@"com.qenterra.morph.instrument"],"stable bundle ID");
    require([info[@"CFBundleName"] isEqualToString:@"Morph"] && [info[@"CFBundleDisplayName"] isEqualToString:@"Morph"],"bundle display name");
    auto component=AudioComponentRegister(&d,CFSTR("QenTerra: Morph"),version.unsignedIntValue,factory);
    require(component!=nullptr,"process-local component registration");
    UInt32 ver=0; check(AudioComponentGetVersion(component,&ver),"component version"); require(ver==version.unsignedIntValue,"registered bundle version");
    for (Float64 rate : {44100.,48000.,96000.}) { @autoreleasepool {
        AudioUnit au=nullptr; check(AudioComponentInstanceNew(component,&au),"instantiate");
        UInt32 bytes=sizeof(AudioStreamBasicDescription);
        AudioStreamBasicDescription asbd={}; check(AudioUnitGetProperty(au,kAudioUnitProperty_StreamFormat,kAudioUnitScope_Output,0,&asbd,&bytes),"output format");
        asbd.mSampleRate=rate; asbd.mFormatID=kAudioFormatLinearPCM; asbd.mFormatFlags=UInt32(kAudioFormatFlagsNativeFloatPacked)|UInt32(kAudioFormatFlagIsNonInterleaved);
        asbd.mBytesPerPacket=4; asbd.mFramesPerPacket=1; asbd.mBytesPerFrame=4; asbd.mChannelsPerFrame=2; asbd.mBitsPerChannel=32;
        UInt32 inputs=1, nBytes=sizeof(inputs); check(AudioUnitGetProperty(au,kAudioUnitProperty_ElementCount,kAudioUnitScope_Input,0,&inputs,&nBytes),"input bus count"); require(inputs==0,"generator has no live input");
        check(AudioUnitSetProperty(au,kAudioUnitProperty_StreamFormat,kAudioUnitScope_Output,0,&asbd,sizeof(asbd)),"configure stereo output");
        UInt32 params=0; check(AudioUnitGetPropertyInfo(au,kAudioUnitProperty_ParameterList,kAudioUnitScope_Global,0,&params,nullptr),"parameter inventory");
        require(params>=43*sizeof(AudioUnitParameterID),"instrument parameter inventory");
        check(AudioUnitInitialize(au),"initialize");
        check(MusicDeviceMIDIEvent(au,0x90,60,100,0),"accept MIDI note-on");
        check(MusicDeviceMIDIEvent(au,0x80,60,0,20),"accept MIDI note-off at offset");
        Float64 pos=0;
        for (UInt32 n:{64u,256u,511u}) {
            std::array<float,512> left{},right{};
            struct Buffers { UInt32 count; AudioBuffer data[2]; } io={2,{{1,n*4u,left.data()},{1,n*4u,right.data()}}};
            AudioTimeStamp t={}; t.mSampleTime=pos; t.mFlags=kAudioTimeStampSampleTimeValid; AudioUnitRenderActionFlags flags=0;
            check(AudioUnitRender(au,&flags,&t,0,n,reinterpret_cast<AudioBufferList*>(&io)),"render empty plugin");
            for (UInt32 i=0;i<n;++i) require(std::isfinite(left[i])&&std::isfinite(right[i])&&left[i]==0&&right[i]==0,"empty output remains silent");
            pos+=n;
        }
        CFPropertyListRef state=nullptr; bytes=sizeof(state);
        check(AudioUnitGetProperty(au,kAudioUnitProperty_ClassInfo,kAudioUnitScope_Global,0,&state,&bytes),"read host state");
        require(state!=nullptr,"state is serializable"); check(AudioUnitSetProperty(au,kAudioUnitProperty_ClassInfo,kAudioUnitScope_Global,0,&state,sizeof(state)),"restore host state"); CFRelease(state);
        if (argc==4 && rate==48000.) {
            UInt32 offline=1;check(AudioUnitSetProperty(au,kAudioUnitProperty_OfflineRender,kAudioUnitScope_Global,0,&offline,sizeof(offline)),"offline mode");
            CFPropertyListRef native=nil;bytes=sizeof(native);check(AudioUnitGetProperty(au,kAudioUnitProperty_ClassInfo,kAudioUnitScope_Global,0,&native,&bytes),"saved state for offline note");
            NSMutableDictionary *preset=[(__bridge NSDictionary*)native mutableCopy];CFRelease(native);
            NSXMLElement* cfg=[NSXMLElement elementWithName:@"MORPH_INSTRUMENT"];
            NSDictionary* fields=@{@"schema":@"1",@"fileA":[NSString stringWithUTF8String:argv[2]],@"fileB":[NSString stringWithUTF8String:argv[3]],
              @"rootModeA":@"1",@"rootModeB":@"1",@"rootA":@"60",@"rootB":@"60",@"morph":@"0.5",
              @"envAttack":@"0",@"envHold":@"0",@"envDecay":@"0",@"envSustain":@"1",@"envRelease":@"0.05"};
            for(NSString* key in fields)[cfg addAttribute:[NSXMLNode attributeWithName:key stringValue:fields[key]]];
            NSData* xml=[[cfg XMLStringWithOptions:0] dataUsingEncoding:NSUTF8StringEncoding];
            uint32_t header[]={0x21324356u,(uint32_t)[xml length]};uint8_t nul=0;
            NSMutableData* data=[NSMutableData dataWithBytes:header length:8];[data appendData:xml];[data appendBytes:&nul length:1];
            preset[@"jucePluginState"]=data;CFPropertyListRef newState=(__bridge CFPropertyListRef)preset;
            check(AudioUnitSetProperty(au,kAudioUnitProperty_ClassInfo,kAudioUnitScope_Global,0,&newState,sizeof(newState)),"restore two files");
            constexpr UInt32 N=224;double energy=0,peak=0;unsigned rising=0,samples=0;float prev=0;
            for(int block=0;block<90;++block){
                if(block==0)check(MusicDeviceMIDIEvent(au,0x90,60,102,19),"first restored offline MIDI note");
                std::array<float,N> l{},r{};
                struct Buffers{UInt32 count;AudioBuffer data[2];} io={2,{{1,N*4,l.data()},{1,N*4,r.data()}}};
                AudioTimeStamp t={};t.mSampleTime=pos;t.mFlags=kAudioTimeStampSampleTimeValid;AudioUnitRenderActionFlags flags=0;
                check(AudioUnitRender(au,&flags,&t,0,N,reinterpret_cast<AudioBufferList*>(&io)),"render two-source audio");
                for(unsigned j=0;j<N;++j){int idx=block*N+j;require(std::isfinite(l[j])&&std::isfinite(r[j]),"finite source output");if(idx<19)require(l[j]==0&&r[j]==0,"sample-accurate event prefix");
                    if(idx>=2400){energy+=l[j]*l[j];peak=std::max(peak,double(std::abs(l[j])));rising+=prev<=0&&l[j]>0;++samples;}prev=l[j];}
                pos+=N;
            }
            double hz=rising*rate/samples; printf("AU cold two-source offline restore + MIDI note: %.2f Hz, RMS %.6f, peak %.6f, protected 19-sample prefix.\n",hz,std::sqrt(energy/samples),peak);
            require(std::abs(hz-440.)<5 && peak>.005 && peak<1,"actual intermediate pitch and expected nonzero AU signal");
        }
        check(AudioUnitReset(au,kAudioUnitScope_Global,0),"reset"); check(AudioUnitUninitialize(au),"uninitialize"); check(AudioComponentInstanceDispose(au),"dispose");
        printf("%.0f Hz: instantiation, %u parameters, 3 silent renders, host state and disposal PASS\n",rate,params/(unsigned)sizeof(AudioUnitParameterID));
    } }
    // Keep CFBundle loaded until process termination: AudioComponentRegister holds the factory.
    return 0;
} }
