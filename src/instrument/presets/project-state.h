#pragma once
#include "preset.h"
#include <juce_cryptography/juce_cryptography.h>
#include <mutex>

namespace morph::instrument::preset {
// Host state and the portable patch are distinct formats. Compact state stores
// parameter/source edits inside the host; only immutable PCM is cached on disk.
class ProjectState {
    using Digest = std::array<std::uint8_t,32>;
    static constexpr std::size_t prefixBytes=76, hashBytes=32, maxPathBytes=32768;
    static constexpr char magic[9]="MRPHPRJ2";
    static constexpr auto cacheId="12b7cf65c1ed47bc85df6e337fdb0254";
    juce::File cache;
    struct Cached {std::weak_ptr<const Audio> pcm; Digest digest{};std::size_t size=0;};
    std::array<Cached,2> cached{};
    std::mutex cacheGuard;
    static juce::File defaultCache() {
        auto path=juce::SystemStats::getEnvironmentVariable("MORPH_PROJECT_CACHE_DIR",{});
        if(juce::File::isAbsolutePath(path))return juce::File(path);
        auto root=juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory);
       #if JUCE_MAC
        root=root.getChildFile("Application Support");
       #endif
        return root.getChildFile("QenTerra").getChildFile("Morph").getChildFile("Project Cache");
    }
    static Digest digest(const void* ptr,std::size_t len) {
        Digest d{};auto b=juce::SHA256(ptr,len).getRawData();
        std::memcpy(d.data(),b.getData(),d.size());return d;
    }
    juce::File file(const Digest& d)const{return cache.getChildFile(juce::String::toHexString(d.data(),32,0)+".morphpcm");}
    bool storeSlot(int i,const std::shared_ptr<const Audio>& pcm,Digest& d) {
        std::lock_guard lock(cacheGuard);
        if(cached[i].pcm.lock()==pcm){
            const auto f=file(cached[i].digest);const auto& expected=cached[i].digest;
            if(f.existsAsFile()&&f.getSize()==static_cast<juce::int64>(cached[i].size)&&
               juce::SHA256(f).getRawData().matches(expected.data(),expected.size())){
                d=expected;return true;
            }
        }
        Document sample;sample.metadata.id=cacheId;sample.metadata.name="PCM";
        sample.slots[0]={"PCM",pcm};
        juce::MemoryBlock bytes;if(encode(sample,bytes).failed())return false;
        d=digest(bytes.getData(),bytes.getSize());auto target=file(d);
        if(!cache.createDirectory())return false;
        // A missing/truncated/externally damaged entry must not poison future saves.
        if(!target.existsAsFile()||target.getSize()!=static_cast<juce::int64>(bytes.getSize())||
           juce::SHA256(target)!=juce::SHA256(bytes)){
            if(!target.replaceWithData(bytes.getData(),bytes.getSize()))return false;
        }
        cached[i]={pcm,d,bytes.getSize()};return true;
    }
public:
    ProjectState():cache(defaultCache()){}
    using References = std::array<juce::File,2>;
    static constexpr auto maxBytes=maxDocumentBytes+prefixBytes+hashBytes+2*(4+maxPathBytes);
    static bool matches(const void* data,std::size_t n){return data&&n>=8&&std::memcmp(data,magic,8)==0;}
    juce::Result write(const Document& current,bool embed,bool dirty,juce::MemoryBlock& out,const References& missing={}) {
        Document snapshot=current;std::array<Digest,2> ids{};bool compact=!embed;
        if(compact)for(int i=0;i<2;++i)if(snapshot.slots[i].audio){
            if(!storeSlot(i,snapshot.slots[i].audio,ids[i])){compact=false;ids={};snapshot=current;break;}
            snapshot.slots[i].audio.reset();
        }
        juce::MemoryBlock payload;auto r=encode(snapshot,payload);if(!r)return r;
        juce::MemoryBlock bytes(prefixBytes,true);auto* dst=static_cast<std::uint8_t*>(bytes.getData());
        std::memcpy(dst,magic,8);dst[8]=compact;dst[9]=embed;dst[10]=dirty;
        std::memcpy(dst+12,ids.data(),64);
        // Only unresolved sources need local relink paths. Normal embedded and
        // compact states retain their exact prior wire format; presets are unchanged.
        if(missing!=References{}) {
            dst[11]=1;
            juce::MemoryOutputStream paths;
            for(int i=0;i<2;++i){
                const auto name=missing[i].getFullPathName();const auto size=name.getNumBytesAsUTF8();
                if(size>maxPathBytes||(!name.isEmpty()&&current.slots[i].audio))
                    return juce::Result::fail("Invalid missing-source reference.");
                paths.writeInt(static_cast<int>(size));paths.write(name.toRawUTF8(),size);
            }
            bytes.append(paths.getData(),paths.getDataSize());
        }
        bytes.append(payload.getData(),payload.getSize());
        auto sum=digest(bytes.getData(),bytes.getSize());bytes.append(sum.data(),sum.size());
        out.swapWith(bytes);return juce::Result::ok();
    }
    juce::Result read(const juce::MemoryBlock& bytes,Document& output,bool& embed,bool& dirty,References& missing)const {
        const auto n=bytes.getSize();auto* b=static_cast<const std::uint8_t*>(bytes.getData());
        if(n<prefixBytes+hashBytes||n>maxBytes||!matches(b,n)||b[8]>1||b[9]>1||b[10]>1||b[11]>1)
            return juce::Result::fail("Invalid project state.");
        auto sum=digest(b,n-hashBytes);
        if(std::memcmp(sum.data(),b+n-hashBytes,hashBytes)!=0)return juce::Result::fail("Project state checksum mismatch.");
        References refs{};std::size_t offset=prefixBytes;
        if(b[11]) {
            for(auto& ref:refs) {
                if(n-hashBytes-offset<4)return juce::Result::fail("Invalid missing-source reference.");
                const auto size=juce::ByteOrder::littleEndianInt(b+offset);offset+=4;
                if(size>maxPathBytes||size>n-hashBytes-offset)return juce::Result::fail("Invalid missing-source reference.");
                if(size) {
                    const auto* name=reinterpret_cast<const char*>(b+offset);
                    if(std::memchr(name,0,size)||!juce::CharPointer_UTF8::isValidString(name,static_cast<int>(size)))
                        return juce::Result::fail("Invalid missing-source reference.");
                    const auto text=juce::String::fromUTF8(name,static_cast<int>(size));
                    if(!juce::File::isAbsolutePath(text))return juce::Result::fail("Invalid missing-source reference.");
                    ref=juce::File(text);
                }
                offset+=size;
            }
        }
        Document doc;auto r=decode(b+offset,n-offset-hashBytes,doc);if(!r)return r;
        for(int i=0;i<2;++i){
            Digest id{};std::memcpy(id.data(),b+12+32*i,32);
            if((!b[8]&&id!=Digest{})||(b[8]&&doc.slots[i].audio))return juce::Result::fail("Invalid cached project source.");
            if(refs[i]!=juce::File{}&&(id!=Digest{}||doc.slots[i].audio))return juce::Result::fail("Conflicting project source.");
            if(id==Digest{})continue;
            auto f=file(id);juce::MemoryBlock pcm;auto in=f.createInputStream();
            if(!in||in->getTotalLength()<=0||std::uint64_t(in->getTotalLength())>maxDocumentBytes||
               in->readIntoMemoryBlock(pcm,static_cast<int>(in->getTotalLength()))!=std::size_t(in->getTotalLength())||
               digest(pcm.getData(),pcm.getSize())!=id)return juce::Result::fail("Missing or damaged project audio cache.");
            Document sample;r=decode(pcm.getData(),pcm.getSize(),sample);if(!r)return r;
            if(sample.metadata.id!=cacheId||!sample.slots[0].audio||sample.slots[1].audio)
                return juce::Result::fail("Invalid cached project audio.");
            doc.slots[i].audio=std::move(sample.slots[0].audio);
        }
        output=std::move(doc);missing=std::move(refs);embed=b[9]!=0;dirty=b[10]!=0;return juce::Result::ok();
    }
};
}
