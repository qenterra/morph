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
    require(argc==2,"pass full AU bundle path");
    NSURL* url=[NSURL fileURLWithPath:[NSString stringWithUTF8String:argv[1]] isDirectory:YES];
    CFBundleRef b=CFBundleCreate(nullptr,(__bridge CFURLRef)url);
    require(b && CFBundleLoadExecutable(b),"load actual bundle executable");
    auto factory = reinterpret_cast<AudioComponentFactoryFunction>(CFBundleGetFunctionPointerForName(b,CFSTR("MorphAUFactory")));
    require(factory != nullptr,"AU factory export");
    AudioComponentDescription d={'augn','Qm01','Qent',0,0};
    auto component=AudioComponentRegister(&d,CFSTR("QenTerra: Morph"),0x00010000,factory);
    require(component!=nullptr,"process-local component registration");
    UInt32 ver=0; check(AudioComponentGetVersion(component,&ver),"component version"); require(ver==65536,"version 1.0.0");
    for (Float64 rate : {44100.,48000.,96000.}) { @autoreleasepool {
        AudioUnit au=nullptr; check(AudioComponentInstanceNew(component,&au),"instantiate");
        UInt32 bytes=sizeof(AudioStreamBasicDescription);
        AudioStreamBasicDescription asbd={}; check(AudioUnitGetProperty(au,kAudioUnitProperty_StreamFormat,kAudioUnitScope_Output,0,&asbd,&bytes),"output format");
        asbd.mSampleRate=rate; asbd.mFormatID=kAudioFormatLinearPCM; asbd.mFormatFlags=UInt32(kAudioFormatFlagsNativeFloatPacked)|UInt32(kAudioFormatFlagIsNonInterleaved);
        asbd.mBytesPerPacket=4; asbd.mFramesPerPacket=1; asbd.mBytesPerFrame=4; asbd.mChannelsPerFrame=2; asbd.mBitsPerChannel=32;
        UInt32 inputs=1, nBytes=sizeof(inputs); check(AudioUnitGetProperty(au,kAudioUnitProperty_ElementCount,kAudioUnitScope_Input,0,&inputs,&nBytes),"input bus count"); require(inputs==0,"generator has no live input");
        check(AudioUnitSetProperty(au,kAudioUnitProperty_StreamFormat,kAudioUnitScope_Output,0,&asbd,sizeof(asbd)),"configure stereo output");
        UInt32 params=0; check(AudioUnitGetPropertyInfo(au,kAudioUnitProperty_ParameterList,kAudioUnitScope_Global,0,&params,nullptr),"parameter inventory");
        require(params>=sizeof(AudioUnitParameterID),"non-empty parameter list");
        check(AudioUnitInitialize(au),"initialize");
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
        check(AudioUnitReset(au,kAudioUnitScope_Global,0),"reset"); check(AudioUnitUninitialize(au),"uninitialize"); check(AudioComponentInstanceDispose(au),"dispose");
        printf("%.0f Hz: instantiation, %u parameters, 3 silent renders, host state and disposal PASS\n",rate,params/(unsigned)sizeof(AudioUnitParameterID));
    } }
    // Keep CFBundle loaded until process termination: AudioComponentRegister holds the factory.
    return 0;
} }
