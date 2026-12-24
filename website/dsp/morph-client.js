// MIT · QenTerra. Local file I/O only; this client never uploads a recording.
import { RATE, MAX_SECONDS } from './morph-core.js';

export const LIMITS=Object.freeze({
    seconds:MAX_SECONDS, maxSeconds:MAX_SECONDS, maxBytes:32*1024*1024, sampleRate:RATE
});
const inputError=(message,hint)=>Object.assign(new Error(message),{hint});
const durationError=()=>inputError('Files must be '+MAX_SECONDS+' seconds or shorter. Trim the file or use the Mac plug-in.',MAX_SECONDS+'-second limit · choose a shorter file');
const wavPackError=()=>inputError('WavPack is supported by the Mac plug-in, not the browser. Choose WAV or MP3 instead.','WavPack · choose WAV or MP3');
const abortError=()=>new DOMException('Processing cancelled.','AbortError');
const pack=(channels,name,sourceInfo)=>({ channels, name, sampleRate:RATE, frames:channels[0].length, duration:channels[0].length/RATE, ...(sourceInfo ? {sourceInfo} : {}) });
const inputInfo=(sourceRate,sourceChannels,format)=>({sourceRate,sourceChannels,format});
const tag=(v,n)=>String.fromCharCode(v.getUint8(n),v.getUint8(n+1),v.getUint8(n+2),v.getUint8(n+3));

// Inspect uncompressed WAV before asking a codec to allocate a potentially large output.
function pcmHeader(bytes){
    if(bytes.byteLength<44)return null;
    const d=new DataView(bytes);
    if(tag(d,0)!=='RIFF'||tag(d,8)!=='WAVE')return null;
    let format=0,channels=0,rate=0,align=0,bits=0,dataOffset=0,dataSize=0;
    for(let i=12;i+8<=d.byteLength;){
        const id=tag(d,i), size=d.getUint32(i+4,true), offset=i+8;
        if(size>d.byteLength-offset)throw new Error('This WAV is incomplete.');
        if(id==='fmt '&&size>=16){
            format=d.getUint16(offset,true); channels=d.getUint16(offset+2,true);
            rate=d.getUint32(offset+4,true); align=d.getUint16(offset+12,true);
            bits=d.getUint16(offset+14,true);
            if(format===0xfffe&&size>=40)format=d.getUint16(offset+24,true);
        }
        if(id==='data'){dataOffset=offset;dataSize=size;}
        i=offset+size+(size&1);
    }
    if(![1,3].includes(format))return null;
    if(![1,2].includes(channels))throw new Error('Choose a mono or stereo file.');
    if(rate<8000||rate>192000)throw new Error('Choose a recording between 8 and 192 kHz.');
    if(!align||align!==channels*(bits/8)||!dataSize||dataSize%align)throw new Error('This WAV has no readable sample frames.');
    const frames=dataSize/align;
    if(frames>MAX_SECONDS*rate)throw durationError();
    return { format, channels, rate, align, bits, dataOffset, frames };
}

// At the plug-in rate, retain exact PCM without OS mixer/resampler differences.
function readPCM(bytes,h,name){
    if(h.rate!==RATE||!(h.format===1&&[8,16,24,32].includes(h.bits)||h.format===3&&h.bits===32))return null;
    const v=new DataView(bytes), channels=[new Float32Array(h.frames),new Float32Array(h.frames)];
    const bps=h.bits/8;
    for(let i=0;i<h.frames;i++)for(let c=0;c<h.channels;c++){
        const o=h.dataOffset+i*h.align+c*bps;
        let x;
        if(h.format===3)x=v.getFloat32(o,true);
        else if(bps===1)x=(v.getUint8(o)-128)/128;
        else if(bps===2)x=v.getInt16(o,true)/32768;
        else if(bps===3)x=((v.getUint8(o)<<8)|(v.getUint8(o+1)<<16)|(v.getInt8(o+2)<<24))/2147483648;
        else x=v.getInt32(o,true)/2147483648;
        if(!Number.isFinite(x))throw new Error('This file contains invalid audio samples.');
        channels[c][i]=x;
    }
    if(h.channels===1)channels[1].set(channels[0]);
    return pack(channels,name,inputInfo(h.rate,h.channels,"WAV"));
}

// A hidden browser tab need not enable a hardware media pipeline just to inspect duration.
// These are container-header readers, not codecs. Actual decoding still uses Web Audio.
function knownDuration(bytes){
    const d=new DataView(bytes), b=new Uint8Array(bytes), length=b.length;
    const valid=(seconds,channels,rate,format)=>{
        if(channels<1||channels>2)throw new Error('Choose a mono or stereo file.');
        if(seconds>MAX_SECONDS+.1)throw durationError(); // MP3 encoder padding is verified again after decode.
        return Number.isFinite(seconds)&&seconds>0?inputInfo(rate,channels,format):false;
    };
    if(length>=42&&tag(d,0)==='fLaC'&&(b[4]&127)===0&&d.getUint16(6,false)===34){
        const rate=d.getUint32(18,false)>>>12, frames=(b[21]&15)*4294967296+d.getUint32(22,false);
        if(!rate||!frames)return false;
        return valid(frames/rate,((b[20]>>1)&7)+1,rate,"FLAC");
    }
    if(length>=38&&tag(d,0)==='FORM'&&['AIFF','AIFC'].includes(tag(d,8))){
        for(let i=12;i+8<=length;){
            const size=d.getUint32(i+4,false),o=i+8;if(size>length-o)return false;
            if(tag(d,i)==='COMM'&&size>=18){
                const frames=d.getUint32(o+2,false),exp=d.getUint16(o+8,false);
                const hi=d.getUint32(o+10,false),lo=d.getUint32(o+14,false);
                const rate=(hi+lo/4294967296)*2**(exp-16383-31);
                if(rate<8000||rate>192000)return false;
                return valid(frames/rate,d.getUint16(o,false),rate,"AIFF");
            }
            i=o+size+(size&1);
        }
    }
    // Count complete MPEG audio layer III frames. Never estimate VBR length from file size.
    let at=0;
    if(length>=10&&b[0]===73&&b[1]===68&&b[2]===51){
        for(let j=6;j<10;j++)if(b[j]&128)return false;
        at=10+b[6]*2097152+b[7]*16384+b[8]*128+b[9]+((b[5]&16)?10:0);
    }
    if(at+4>length||b[at]!==255||(b[at+1]&0xe0)!==0xe0)return false;
    const v1=[0,32,40,48,56,64,80,96,112,128,160,192,224,256,320,0];
    const v2=[0,8,16,24,32,40,48,56,64,80,96,112,128,144,160,0];
    let seconds=0,count=0,originalRate=0,originalChannels=0;
    while(at+4<=length){
        if(b[at]!==255||(b[at+1]&0xe0)!==0xe0)break;
        const ver=(b[at+1]>>3)&3, layer=(b[at+1]>>1)&3, sr=(b[at+2]>>2)&3;
        if(ver===1||layer!==1||sr===3)return false;
        const bitrate=(ver===3?v1:v2)[b[at+2]>>4];if(!bitrate)return false;
        const rate=[44100,48000,32000][sr]/(ver===3?1:ver===2?2:4);
        const channelCount=(b[at+3]>>6)===3?1:2;
        if(!count){originalRate=rate;originalChannels=channelCount;}
        else {if(originalRate!==rate)originalRate=0;if(originalChannels!==channelCount)originalChannels=0;}
        const size=Math.floor((ver===3?144000:72000)*bitrate/rate)+((b[at+2]>>1)&1);
        if(size<4||size>length-at)return false;
        at+=size;count++;seconds+=(ver===3?1152:576)/rate;
        if(seconds>MAX_SECONDS+.1)throw durationError();
    }
    // Unknown trailing payload is not a duration proof (ID3v1 is a fixed 128-byte tag).
    return (at===length||(length-at===128&&tag(d,at).slice(0,3)==='TAG'))&&count>0&&valid(seconds,2)&&inputInfo(originalRate,originalChannels,"MP3");
}

function localDuration(file,signal){
    return new Promise((resolve,reject)=>{
        const media=document.createElement('audio'),url=URL.createObjectURL(file);
        let done=false;
        const finish=(error,duration)=>{
            if(done)return; done=true;
            clearTimeout(timer);
            signal?.removeEventListener('abort',cancel);
            media.onloadedmetadata=media.onerror=null;
            media.removeAttribute('src'); media.load(); URL.revokeObjectURL(url);
            if(error)reject(error);else resolve(duration);
        };
        const cancel=()=>finish(abortError());
        const timer=setTimeout(()=>finish(new Error('Could not inspect this file. Try a short PCM WAV.')),10000);
        if(signal?.aborted)return cancel();
        signal?.addEventListener('abort',cancel,{once:true});
        media.preload='metadata';
        media.onloadedmetadata=()=>{
            const seconds=media.duration;
            if(!Number.isFinite(seconds)||seconds<=0)finish(new Error('Unknown file duration. Try a short PCM WAV.'));
            else if(seconds>MAX_SECONDS+.001)finish(durationError());
            else finish(null,seconds);
        };
        media.onerror=()=>finish(new Error('Your browser cannot read this format. Try a PCM WAV.'));
        media.src=url;
    });
}

export async function decodeFile(file,{signal}={}){
    if(signal?.aborted)throw abortError();
    if(!(file instanceof Blob)||!file.size)throw new Error('Choose a non-empty local audio file.');
    if(/\.wv$/i.test(file.name||''))throw wavPackError();
    if(file.size>LIMITS.maxBytes)throw inputError('Files must be '+LIMITS.maxBytes/(1024*1024)+' MiB or smaller. Choose a smaller file.',LIMITS.maxBytes/(1024*1024)+' MiB limit · choose a smaller file');
    const bytes=await file.arrayBuffer(),name=file.name||'Audio';
    if(signal?.aborted)throw abortError();
    if(bytes.byteLength>=4&&tag(new DataView(bytes),0)==='wvpk')throw wavPackError();
    const header=pcmHeader(bytes);
    let metadata=header?inputInfo(header.rate,header.channels,"WAV"):null;
    if(header){const direct=readPCM(bytes,header,name);if(direct)return direct;}
    else {
        metadata=knownDuration(bytes)||null;
        if(!metadata)await localDuration(file,signal);
    }
    if(signal?.aborted)throw abortError();
    const Ctx=globalThis.OfflineAudioContext||globalThis.webkitOfflineAudioContext;
    if(!Ctx)throw new Error('Local audio decoding is unavailable in this browser.');
    let buf;
    try{buf=await new Ctx(2,1,RATE).decodeAudioData(bytes);}
    catch{throw new Error('Your browser could not decode this file. Try a PCM WAV.');}
    if(signal?.aborted)throw abortError();
    if(buf.length<=0||buf.length>RATE*MAX_SECONDS)throw durationError();
    if(buf.numberOfChannels<1||buf.numberOfChannels>2)throw new Error('Choose a mono or stereo file.');
    if(buf.sampleRate!==RATE)throw new Error('This browser does not support 48 kHz audio conversion.');
    const channels=[buf.getChannelData(0).slice(),buf.getChannelData(buf.numberOfChannels===1?0:1).slice()];
    for(const ch of channels)for(let i=0;i<ch.length;i++)if(!Number.isFinite(ch[i]))throw new Error('This file contains invalid audio samples.');
    return pack(channels,name,metadata||{decodedRate:buf.sampleRate,decodedChannels:buf.numberOfChannels});
}

export function renderPair(a,b,{amount=.65,timing='stretch',signal,onProgress}={}){
    return new Promise((resolve,reject)=>{
        if(signal?.aborted){reject(abortError());return;}
        if(!a||!b||a.sampleRate!==RATE||b.sampleRate!==RATE){reject(new Error('Choose two 48 kHz decoded recordings.'));return;}
        const worker=new Worker(new URL('./morph-worker.js',import.meta.url),{type:'module'});
        let done=false;
        const finish=(error,out)=>{
            if(done)return;done=true;
            clearTimeout(timeout);worker.terminate();signal?.removeEventListener('abort',cancel);
            if(error)reject(error);else resolve(out);
        };
        const cancel=()=>finish(abortError());
        const timeout=setTimeout(()=>finish(new Error('This render took too long. Try shorter files.')),90000);
        signal?.addEventListener('abort',cancel,{once:true});
        worker.onerror=()=>finish(new Error('The local audio worker could not start. Try a current browser.'));
        worker.onmessageerror=()=>finish(new Error('The audio worker returned an unreadable result.'));
        worker.onmessage=({data})=>{
            if(data.error)finish(new Error(data.error));
            else if(data.output)finish(null,{ab:pack(data.output.ab,'Morph A to B'),ba:pack(data.output.ba,'Morph B to A')});
            else if(Number.isFinite(data.progress))onProgress?.(data.progress);
        };
        try{worker.postMessage({a:a.channels,b:b.channels,amount,timing});}
        catch(error){finish(error);}
    });
}

export function makeBuffer(ctx,clip){
    const buffer=ctx.createBuffer(2,clip.frames,RATE);
    let peak=0;
    for(const ch of clip.channels)for(let i=0;i<ch.length;i++)peak=Math.max(peak,Math.abs(ch[i]));
    for(let c=0;c<2;c++){
        if(peak<=1)buffer.copyToChannel(clip.channels[c],c);
        else {const dst=buffer.getChannelData(c),src=clip.channels[c];for(let i=0;i<dst.length;i++)dst[i]=src[i]/peak;}
    }
    return buffer;
}

export function wavBlob(clip){
    const {channels,frames}=clip;
    if(!Number.isInteger(frames)||frames<=0||frames>RATE*MAX_SECONDS||channels.length!==2||channels.some(c=>c.length!==frames))throw new Error('No valid stereo result to export.');
    let floating=false;
    for(const c of channels)for(const x of c){if(!Number.isFinite(x))throw new Error('Invalid sample in export.');if(Math.abs(x)>1)floating=true;}
    const bps=floating?4:3, dataSize=frames*2*bps;
    const offset=floating?56:44;
    const bytes=new ArrayBuffer(offset+dataSize),v=new DataView(bytes);
    const chars=(o,s)=>{for(let i=0;i<s.length;i++)v.setUint8(o+i,s.charCodeAt(i));};
    chars(0,'RIFF');v.setUint32(4,bytes.byteLength-8,true);chars(8,'WAVE');
    chars(12,'fmt ');v.setUint32(16,16,true);v.setUint16(20,floating?3:1,true);v.setUint16(22,2,true);
    v.setUint32(24,RATE,true);v.setUint32(28,RATE*2*bps,true);v.setUint16(32,bps*2,true);v.setUint16(34,bps*8,true);
    if(floating){chars(36,'fact');v.setUint32(40,4,true);v.setUint32(44,frames,true);}
    chars(offset-8,'data');v.setUint32(offset-4,dataSize,true);
    let at=offset;
    for(let i=0;i<frames;i++)for(let c=0;c<2;c++){
        const x=channels[c][i];
        if(floating)v.setFloat32(at,x,true);
        else{
            const sample=Math.min(8388607,Math.max(-8388608,Math.sign(x)*Math.floor(Math.abs(x)*8388608+.5)));
            v.setUint8(at,sample);v.setUint8(at+1,sample>>8);v.setUint8(at+2,sample>>16);
        }
        at+=bps;
    }
    return new Blob([bytes],{type:'audio/wav'});
}
