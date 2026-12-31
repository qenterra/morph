#include "../model.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <wavpack.h>
#define FLAC__NO_DLL 1
// JUCE pins and compiles this library; its high-level reader papers over frame errors.
// Use the same library's public decoder callbacks to reject incomplete streams instead.
#include <juce_audio_formats/codecs/flac/stream_decoder.h>
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>
#include <exception>
#include <limits>
#include <numbers>
#include <stdexcept>

#define MINIMP3_IMPLEMENTATION
#define MINIMP3_ONLY_MP3
#define MINIMP3_NO_STDIO
#define MINIMP3_FLOAT_OUTPUT
#include "minimp3/minimp3-ex.h"

namespace morph { namespace {
[[noreturn]] void fail(const char* s) { throw std::runtime_error(s); }
void checkCancel(const Cancel& c) { if (c && c()) fail("Operation cancelled."); }
constexpr int block = 4096;
constexpr std::int64_t fileLimit = 256LL * 1024 * 1024;
void validate(int hz, int nc, std::int64_t n, bool unknown = false) {
    if (nc < 1 || nc > 2) fail("Only mono and stereo audio files are supported.");
    if (hz < 8000 || hz > 192000) fail("Sample rate must be between 8 and 192 kHz.");
    if (n > std::int64_t(hz) * maxSeconds) fail("This file exceeds the 120-second limit. Trim it and try again.");
    if (n <= 0 && !unknown) fail("This file has no readable audio frames.");
}
void checkedSize(const juce::File& f) {
    if (!f.existsAsFile()) fail("File not found. Locate the file and try again.");
    if (f.getSize() <= 0) fail("This file is empty.");
    if (f.getSize() > fileLimit) fail("This file exceeds the 256 MiB encoded-file limit.");
}

// Push-based, centred polyphase windowed sinc. Keep only the history and lookahead
// needed for one block. A rate-matched stream uses an exact copy, not the filter.
class Resampler {
    static constexpr int radius = 32, taps = 2*radius, phases = 512;
    int hz, nc, read = 0, emitted = 0, base = 0;
    int64_t declared;
    const Cancel& cancel;
    std::array<std::vector<float>,2> pending;
    std::vector<float> coeff;
    std::shared_ptr<Audio> result = std::make_shared<Audio>();

    int length(int n) const { return n == 0 ? 0 : std::max(1, int(std::llround(double(n)*rate/hz))); }
    void room(int target) {
        for (int c=0;c<nc;++c) {
            auto& v=result->ch[c];
            if (v.capacity()<size_t(target)) v.reserve(std::min<size_t>(rate*maxSeconds,std::max<size_t>(target,2*v.capacity()+block)));
        }
    }
    void emit(bool final) {
        const int end=length(read);
        room(end);
        while (emitted<end) {
            int64_t num=int64_t(emitted)*hz;
            int k=int(num/rate), ph=int(((num%rate)*phases+rate/2)/rate);
            if (ph==phases) { ++k; ph=0; }
            if (!final && k+radius >= read) break;
            auto* weights=coeff.data()+ph*taps;
            int first=k-radius+1-base;
            for (int c=0;c<nc;++c) {
                const auto& buf=pending[c]; double y=0.0;
                if (first>=0 && first+taps<=int(buf.size())) {
                    auto* p=buf.data()+first;
                    for (int j=0;j<taps;++j) y+=p[j]*weights[j];
                } else {
                    for (int j=0;j<taps;++j) y+=buf[std::clamp(first+j,0,int(buf.size())-1)]*weights[j];
                }
                result->ch[c].push_back(float(y));
            }
            ++emitted;
        }
        int keep=std::clamp(int(int64_t(emitted)*hz/rate)-radius,base,read);
        for (int c=0;c<nc;++c) pending[c].erase(pending[c].begin(),pending[c].begin()+(keep-base));
        base=keep;
    }
public:
    Resampler(int sr,int channels,int64_t frames,const Cancel& stop)
      : hz(sr),nc(channels),declared(frames),cancel(stop) {
        validate(hz,nc,declared,frames==0);
        if (frames>0) for (int c=0;c<nc;++c) result->ch[c].reserve(length(int(frames)));
        if (hz == rate) return;
        coeff.resize(phases*taps);
        const double cut=std::min(1.0,double(rate)/hz)*0.955;
        const double pi=std::numbers::pi_v<double>;
        for (int p=0;p<phases;++p) {
            double sum=0;
            for (int j=0;j<taps;++j) {
                double d=double(j-radius+1)-double(p)/phases;
                double win=0.42+0.5*std::cos(pi*d/radius)+0.08*std::cos(2*pi*d/radius);
                double v=std::abs(d)<1.e-12 ? cut : std::sin(pi*cut*d)/(pi*d);
                coeff[p*taps+j]=float(v*win); sum+=v*win;
            }
            for (int j=0;j<taps;++j) coeff[p*taps+j]/=float(sum);
        }
    }
    void push(const float* const data[],int count) {
        checkCancel(cancel);
        validate(hz,nc,int64_t(read)+count);
        if (declared>0 && int64_t(read)+count>declared) fail("Audio length differs from its file header.");
        for (int c=0;c<nc;++c) for (int i=0;i<count;++i)
            if (!std::isfinite(data[c][i]) || std::abs(data[c][i])>16.f)
                fail("Invalid or unsafe sample values. Convert this file to standard PCM.");
        read+=count;
        if (hz==rate) {
            room(read);
            for (int c=0;c<nc;++c) result->ch[c].insert(result->ch[c].end(),data[c],data[c]+count);
        } else {
            for (int c=0;c<nc;++c) pending[c].insert(pending[c].end(),data[c],data[c]+count);
            emit(false);
        }
    }
    auto finish() {
        checkCancel(cancel);
        if (!read || (declared>0 && read!=declared)) fail("The audio stream is empty or incomplete.");
        if (hz!=rate) emit(true);
        if (nc==1) result->ch[1]=result->ch[0];
        return result;
    }
    double seconds() const { return double(read)/hz; }
};

uint32_t le(const uint8_t* b) {
    return uint32_t(b[0]) | uint32_t(b[1])<<8 | uint32_t(b[2])<<16 | uint32_t(b[3])<<24;
}

void checkContainer(const juce::File& file,bool isWav) {
    juce::FileInputStream in(file);
    uint8_t h[12]{};
    if (in.read(h,12)!=12 || std::memcmp(h,isWav?"RIFF":"FORM",4)!=0
        || (isWav ? std::memcmp(h+8,"WAVE",4)!=0 : (std::memcmp(h+8,"AIFF",4)!=0 && std::memcmp(h+8,"AIFC",4)!=0)))
        fail("Unsupported or damaged RIFF WAVE / AIFF container.");
    auto size=[isWav](const uint8_t* p) { return isWav ? le(p) : uint32_t(p[0])<<24|uint32_t(p[1])<<16|uint32_t(p[2])<<8|uint32_t(p[3]); };
    const int64_t end=int64_t(size(h+4))+8;
    if (end>in.getTotalLength() || end<12) fail("Incomplete WAVE or AIFF file: container length is invalid.");
    while (in.getPosition()+8<=end) {
        if (in.read(h,8)!=8) fail("Incomplete audio chunk header.");
        const int64_t len=size(h+4), next=in.getPosition()+len;
        if (next>end) fail("Incomplete audio file: a chunk is shorter than its header.");
        if (!in.setPosition(std::min(end,next+(len&1)))) fail("Could not read the audio container.");
    }
}

void checkOgg(const juce::File& f,const Cancel& stop) {
    // JUCE's Vorbis wrapper permits padding after premature EOF; check complete pages
    // and their transport CRCs before decoding one logical Vorbis stream.
    static const auto table=[] { std::array<uint32_t,256> a{}; for (unsigned i=0;i<256;++i) {
        uint32_t r=uint32_t(i)<<24; for(int j=0;j<8;++j) r=r&0x80000000u?(r<<1)^0x04c11db7u:r<<1; a[i]=r;
    } return a; }();
    juce::FileInputStream in(f); std::vector<uint8_t> page(27+255+65025);
    uint32_t serial=0, seq=0; bool last=false;
    while (in.getPosition()<in.getTotalLength()) {
        checkCancel(stop);
        auto* p=page.data();
        if (last || in.read(p,27)!=27 || std::memcmp(p,"OggS",4) || p[4]!=0)
            fail("Damaged or chained Ogg file. Use a single Vorbis stream.");
        if (!seq) serial=le(p+14);
        if (le(p+14)!=serial || le(p+18)!=seq++) fail("Incomplete or multiplexed Ogg stream.");
        const int n=p[26]; if (in.read(p+27,n)!=n) fail("Incomplete Ogg page.");
        int body=0; for(int j=0;j<n;++j) body+=p[27+j];
        if (in.read(p+27+n,body)!=body) fail("Truncated Ogg audio data.");
        if (seq==1 && (body<7 || std::memcmp(p+27+n,"\x01vorbis",7))) fail("This .ogg file does not contain Vorbis audio.");
        uint32_t expected=le(p+22), crc=0; std::memset(p+22,0,4);
        for (int j=0;j<27+n+body;++j) crc=(crc<<8)^table[((crc>>24)^p[j])&255];
        if (crc!=expected) fail("Ogg audio file failed its page checksum.");
        last=(p[5]&4)!=0;
    }
    if (!last) fail("The final Ogg page is missing.");
}

// A native reader may conceal an incomplete final MPEG frame. Validate frame lengths
// before handing the stream to it; ignore recognised trailing metadata, not random bytes.
void checkMP3(const juce::File& file,const Cancel& stop) {
    juce::FileInputStream in(file); uint8_t h[10]{};
    if (in.read(h,10)!=10) fail("Incomplete MP3 file.");
    int64_t pos=0, end=in.getTotalLength();
    if (!std::memcmp(h,"ID3",3)) {
        for(int j=6;j<10;++j) if(h[j]&128) fail("Invalid MP3 metadata length.");
        pos=10+(h[6]<<21)+(h[7]<<14)+(h[8]<<7)+h[9]+((h[3]==4 && (h[5]&16))?10:0);
    }
    int count=0;
    while (pos<end) {
        if ((count&63)==0) checkCancel(stop);
        if (!in.setPosition(pos)) fail("Could not read the MP3 frame.");
        int got=in.read(h,10);
        if (count && ((end-pos==128 && got>=3 && !std::memcmp(h,"TAG",3))
               || (got>=8 && !std::memcmp(h,"APETAGEX",8)))) break;
        if (got<4 || h[0]!=255 || (h[1]&0xe6)!=0xe2) fail("Invalid or truncated MPEG Layer III frame.");
        int v=(h[1]>>3)&3, r=(h[2]>>2)&3, br=(h[2]>>4)&15;
        if (v==1 || r==3 || !br || br==15) fail("Unsupported MP3 frame mode. Use a standard Layer III file.");
        constexpr int rates[]={44100,48000,32000};
        constexpr int br1[]={0,32,40,48,56,64,80,96,112,128,160,192,224,256,320,0};
        constexpr int br2[]={0,8,16,24,32,40,48,56,64,80,96,112,128,144,160,0};
        int sr=rates[r]/(v==3?1:v==2?2:4);
        int size=(v==3?144000*br1[br]:72000*br2[br])/sr+((h[2]>>1)&1);
        pos+=size; ++count;
        if (pos>end) fail("The final MP3 frame is incomplete.");
        if (count>16000) fail("This MP3 file exceeds the 120-second limit.");
    }
    if (!count) fail("No playable MP3 frames.");
}

void mp3Read(const juce::File& file,Source& src,const Cancel& stop) {
    checkMP3(file,stop);
    juce::FileInputStream input(file);
    mp3dec_io_t io {
      [](void* dst,size_t count,void* context) -> size_t { int n=int(std::min<size_t>(count,1<<20)); int got=static_cast<juce::FileInputStream*>(context)->read(dst,n); return size_t(std::max(0,got)); }, &input,
      [](uint64_t pos,void* context) -> int { return static_cast<juce::FileInputStream*>(context)->setPosition(int64_t(pos))?0:-1; }, &input };
    mp3dec_ex_t decoder{};
    if (mp3dec_ex_open_cb(&decoder,&io,MP3D_DO_NOT_SCAN)) fail("Could not initialise the Layer III decoder.");
    struct Close { mp3dec_ex_t* d; ~Close(){mp3dec_ex_close(d);} } close{&decoder};
    int nc=decoder.info.channels; src.sourceChannels=nc; src.sourceRate=decoder.info.hz; src.format="MP3";
    validate(src.sourceRate,nc,0,true);
    int64_t total=int64_t(decoder.detected_samples/nc);
    Resampler sink(src.sourceRate,nc,total,stop);
    std::array<float,block*2> raw{}; std::array<std::array<float,block>,2> pcm{};
    const float* p[]={pcm[0].data(),pcm[1].data()};
    for (;;) {
        checkCancel(stop);
        size_t got=mp3dec_ex_read(&decoder,raw.data(),block*nc);
        if (decoder.last_error!=0 || got%nc) fail("Unreadable MP3 audio frames.");
        int n=int(got/nc); if (!n) break;
        for(int i=0;i<n;++i) for(int c=0;c<nc;++c) pcm[c][i]=raw[i*nc+c];
        sink.push(p,n);
    }
    src.audio=sink.finish();src.seconds=sink.seconds();
}

using Wp=std::unique_ptr<WavpackContext,decltype(&WavpackCloseFile)>;
void wvRead(const juce::File& file,Source& src,const Cancel& stop) {
    auto correction=juce::File(file.getFullPathName()+"c");
    if (correction.existsAsFile()) checkedSize(correction);
    char err[128]{};
    Wp w(WavpackOpenFileInput(src.path.c_str(),err,OPEN_WVC|OPEN_FILE_UTF8|OPEN_NORMALIZE|OPEN_ALT_TYPES,0),WavpackCloseFile);
    if (!w) { if (std::strstr(err,"DSD")) fail("WavPack DSD is not supported. Convert to PCM first.");
        fail("Could not open WavPack audio. A valid PCM or floating-point .wv file is required."); }
    if (WavpackGetQualifyMode(w.get())&QMODE_DSD_AUDIO) fail("WavPack DSD is not supported. Convert to PCM first.");
    const int mode=WavpackGetMode(w.get());
    src.sourceRate=int(WavpackGetSampleRate(w.get())); src.sourceChannels=WavpackGetNumChannels(w.get());
    int64_t frames=WavpackGetNumSamples64(w.get());
    validate(src.sourceRate,src.sourceChannels,frames,frames==-1);
    bool hybrid=mode&MODE_HYBRID, corrected=(mode&MODE_WVC) && (mode&MODE_LOSSLESS);
    if (hybrid && !corrected && correction.existsAsFile()) fail("WavPack correction file is unreadable or does not match.");
    src.format=hybrid?(corrected?"WavPack (corrected)":"WavPack (lossy core)"):((mode&MODE_LOSSLESS)?"WavPack":"WavPack (lossy)");
    if (hybrid && !corrected) src.warning="Lossy WavPack core. Place its matching .wvc beside the .wv and reload.";
    if (!hybrid && !(mode&MODE_LOSSLESS)) src.warning="This WavPack stream is not lossless.";
    Resampler sink(src.sourceRate,src.sourceChannels,std::max<int64_t>(0,frames),stop);
    std::array<int32_t,block*2> raw{}; std::array<std::array<float,block>,2> pcm{};
    const float* p[]={pcm[0].data(),pcm[1].data()};
    const float scale=std::ldexp(1.f,1-8*WavpackGetBytesPerSample(w.get()));
    for (;;) {
        checkCancel(stop);
        const int got=int(WavpackUnpackSamples(w.get(),raw.data(),block));
        if (WavpackGetNumErrors(w.get()) || (corrected && WavpackLossyBlocks(w.get()))) fail("Damaged WavPack data or incomplete correction file.");
        if (!got) break;
        for(int i=0;i<got;++i) for(int c=0;c<src.sourceChannels;++c) {
            auto v=raw[i*src.sourceChannels+c]; pcm[c][i]=(mode&MODE_FLOAT)?std::bit_cast<float>(v):float(double(v)*scale);
        }
        sink.push(p,got);
    }
    if (corrected && !(WavpackGetMode(w.get())&MODE_LOSSLESS)) fail("The WavPack correction stream is incomplete.");
    src.audio=sink.finish(); src.seconds=sink.seconds();
}

struct FlacIn {
    juce::FileInputStream input;
    Source& src; const Cancel& cancel;
    std::unique_ptr<Resampler> sink;
    bool bad=false;
    std::exception_ptr error;
    explicit FlacIn(const juce::File& f,Source& s,const Cancel& c):input(f),src(s),cancel(c){}
    static FLAC__StreamDecoderReadStatus rd(const FLAC__StreamDecoder*,FLAC__byte* buf,size_t* n,void* context) {
        auto& self=*static_cast<FlacIn*>(context);
        int got=self.input.read(buf,int(std::min<size_t>(*n,1<<20))); *n=size_t(std::max(0,got));
        return got>0?FLAC__STREAM_DECODER_READ_STATUS_CONTINUE:FLAC__STREAM_DECODER_READ_STATUS_END_OF_STREAM;
    }
    static void meta(const FLAC__StreamDecoder*,const FLAC__StreamMetadata* m,void* context) {
        auto& self=*static_cast<FlacIn*>(context); if (m->type!=FLAC__METADATA_TYPE_STREAMINFO) return;
        try {
            auto& info=m->data.stream_info; self.src.sourceChannels=int(info.channels); self.src.sourceRate=int(info.sample_rate);
            self.sink=std::make_unique<Resampler>(int(info.sample_rate),int(info.channels),int64_t(info.total_samples),self.cancel);
        } catch (...) { self.error=std::current_exception(); }
    }
    static FLAC__StreamDecoderWriteStatus wr(const FLAC__StreamDecoder*,const FLAC__Frame* frame,const FLAC__int32* const raw[],void* context) {
        auto& self=*static_cast<FlacIn*>(context);
        if (self.error || self.bad || !self.sink) return FLAC__STREAM_DECODER_WRITE_STATUS_ABORT;
        try {
            auto& h=frame->header;
            if (int(h.channels)!=self.src.sourceChannels || int(h.sample_rate)!=self.src.sourceRate || h.bits_per_sample<4 || h.bits_per_sample>32)
                fail("Inconsistent FLAC frame format.");
            std::array<std::array<float,block>,2> pcm; const float* p[]={pcm[0].data(),pcm[1].data()};
            double scale=std::ldexp(1.,1-int(h.bits_per_sample));
            for(int offset=0;offset<int(h.blocksize);offset+=block) {
                int n=std::min(block,int(h.blocksize)-offset);
                for (int c=0;c<int(h.channels);++c) for (int i=0;i<n;++i) pcm[c][i]=float(raw[c][i+offset]*scale);
                self.sink->push(p,n);
            }
            return FLAC__STREAM_DECODER_WRITE_STATUS_CONTINUE;
        } catch (...) { self.error=std::current_exception(); return FLAC__STREAM_DECODER_WRITE_STATUS_ABORT; }
    }
    static void err(const FLAC__StreamDecoder*,FLAC__StreamDecoderErrorStatus,void* context) { static_cast<FlacIn*>(context)->bad=true; }
};
void flacRead(const juce::File& f,Source& s,const Cancel& stop) {
    FlacIn state(f,s,stop);
    std::unique_ptr<FLAC__StreamDecoder,decltype(&FLAC__stream_decoder_delete)> dec(FLAC__stream_decoder_new(),FLAC__stream_decoder_delete);
    if (!dec || !FLAC__stream_decoder_set_md5_checking(dec.get(),true) ||
        FLAC__stream_decoder_init_stream(dec.get(),FlacIn::rd,nullptr,nullptr,nullptr,nullptr,FlacIn::wr,FlacIn::meta,FlacIn::err,&state)!=FLAC__STREAM_DECODER_INIT_STATUS_OK)
        fail("Could not initialise the FLAC decoder.");
    bool ok=FLAC__stream_decoder_process_until_end_of_stream(dec.get());
    bool integrity=FLAC__stream_decoder_finish(dec.get());
    if (state.error) std::rethrow_exception(state.error);
    if (!ok || !integrity || state.bad || !state.sink) fail("Unreadable or damaged FLAC frames.");
    s.audio=state.sink->finish(); s.seconds=state.sink->seconds(); s.format="FLAC";
}
} // namespace
Source decode(const std::string& path,const Cancel& stop) {
    checkCancel(stop);
    juce::File file(juce::String::fromUTF8(path.c_str()));
    checkedSize(file);
    Source source;
    source.path=file.getFullPathName().toStdString(); source.filename=file.getFileName().toStdString();
    auto ext=file.getFileExtension().toLowerCase();
    if (ext==".wv") { wvRead(file,source,stop); return source; }
    if (ext==".flac") { flacRead(file,source,stop); return source; }
    std::unique_ptr<juce::AudioFormat> format;
    if (ext==".wav" || ext==".wave") {
        checkContainer(file,true); format=std::make_unique<juce::WavAudioFormat>(); source.format="WAV";
    } else if (ext==".aif" || ext==".aiff" || ext==".aifc") {
        checkContainer(file,false); format=std::make_unique<juce::AiffAudioFormat>(); source.format="AIFF";
    } else if (ext==".ogg") {
        checkOgg(file,stop); format=std::make_unique<juce::OggVorbisAudioFormat>(); source.format="Ogg Vorbis";
    } else if (ext==".mp3") {
        mp3Read(file,source,stop); return source;
    } else fail("Unsupported file. Choose WAV, AIFF, FLAC, MP3, Ogg Vorbis or WavPack.");
    auto input=file.createInputStream();
    if (!input || input->failedToOpen()) fail("Could not open this audio file. Check its permissions.");
    std::unique_ptr<juce::AudioFormatReader> reader(format->createReaderFor(input.release(),true));
    if (!reader) fail("Could not decode this audio file. It may be damaged or encoded in an unsupported mode.");
    source.sourceChannels=int(reader->numChannels); source.sourceRate=int(std::lround(reader->sampleRate));
    int64_t frames=reader->lengthInSamples;
    validate(source.sourceRate,source.sourceChannels,frames);
    Resampler sink(source.sourceRate,source.sourceChannels,frames,stop);
    std::array<std::array<float,block>,2> pcm{};
    float* dest[]={pcm[0].data(),pcm[1].data()};
    for(int64_t offset=0;offset<frames;offset+=block) {
        checkCancel(stop);
        int n=int(std::min<int64_t>(block,frames-offset));
        if (!reader->read(dest,source.sourceChannels,offset,n)) fail("Could not read all audio frames. The file may be damaged.");
        sink.push(dest,n);
    }
    source.audio=sink.finish(); source.seconds=sink.seconds(); return source;
}

namespace {
int to24(float x) {
    if (!std::isfinite(x)) fail("This result contains invalid samples and cannot be exported.");
    if (x < -1.f || x > 1.f) fail("PCM sample exceeds the 24-bit range.");
    return int(std::clamp(std::llround(double(x)*8388608.0),-8388608LL,8388607LL));
}
}

void writeWav(const std::string& path,const Audio& audio,const Cancel& stop,const std::function<void()>& beforeReplace) {
    checkCancel(stop);
    if(audio.ch[0].empty() || audio.ch[0].size()!=audio.ch[1].size() || audio.ch[0].size()>size_t(rate*maxSeconds))
        fail("No valid stereo result to export.");
    juce::File file(juce::String::fromUTF8(path.c_str()));
    auto ext=file.getFileExtension().toLowerCase();
    if (ext!=".wav" && ext!=".wave") fail("Use a WAV filename.");
    if (!file.getParentDirectory().isDirectory() || file.isDirectory()) fail("Choose a writable output file.");
    bool floatWav=false;
    for (const auto& channel:audio.ch) {
        for(size_t i=0;i<channel.size();++i) {
            if((i&4095)==0)checkCancel(stop);
            if(!std::isfinite(channel[i]))fail("This result contains invalid samples.");
            if(std::abs(channel[i])>1.0f){floatWav=true;break;}
        }
        if(floatWav)break;
    }
    juce::TemporaryFile stage(file,juce::TemporaryFile::useHiddenFile);
    {
        auto stream=stage.getFile().createOutputStream();
        if (!stream || !stream->openedOk()) fail("Could not create an export file in this folder.");
        {
            juce::WavAudioFormat wav;
            std::unique_ptr<juce::AudioFormatWriter> writer(wav.createWriterFor(stream.get(),rate,2,floatWav?32:24,{},5));
            if (!writer) fail("Could not initialise the PCM encoder.");
            stream.release(); // ownership transfers only on success
            std::array<std::array<int,block>,2> raw{};
            const int* ptrs[]={raw[0].data(),raw[1].data(),nullptr};
            for (int i=0;i<audio.frames();i+=block) {
                checkCancel(stop); int n=std::min(block,audio.frames()-i);
                for (int c=0;c<2;++c) for (int j=0;j<n;++j) {
                    const float x=audio.ch[c][i+j];
                    if(!std::isfinite(x))fail("This result contains invalid samples.");
                    raw[c][j]=floatWav?std::bit_cast<int32_t>(x):to24(x)*256;
                }
                if (!writer->write(ptrs,n)) fail("Audio export failed. Check free space.");
            }
        }
    }
    // Finalisation can fail after write() succeeds (e.g. disk full), including in a
    // third-party writer destructor. Never replace a chosen file with a partial encode.
    auto verified=decode(stage.getFile().getFullPathName().toStdString(),stop);
    if (!verified.audio || verified.sourceRate!=rate || verified.sourceChannels!=2 || verified.audio->frames()!=audio.frames())
        fail("Export verification failed: incomplete audio. The destination was not replaced.");
    for(int c=0;c<2;++c) for (int i=0;i<audio.frames();++i) {
        if ((i & 4095)==0) checkCancel(stop);
        if (floatWav ? std::bit_cast<uint32_t>(verified.audio->ch[c][i])!=std::bit_cast<uint32_t>(audio.ch[c][i])
                                  : std::abs(verified.audio->ch[c][i]-audio.ch[c][i])>1.0f/8388608.0f)
            fail("Export verification failed: unexpected sample values. The destination was not replaced.");
    }
    checkCancel(stop);
    // A queued export may have become a loaded source while encoding.
    if (beforeReplace) beforeReplace();
    if (!stage.overwriteTargetFileWithTemporary()) fail("Could not save the export. Check permissions and available space.");
}
} // namespace morph
