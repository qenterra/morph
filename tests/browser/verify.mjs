// MIT · QenTerra. Supply the actual Morph checkout and asset directory explicitly.
import fs from 'node:fs';
import path from 'node:path';
import os from 'node:os';
import { pathToFileURL,fileURLToPath } from 'node:url';
import { execFileSync } from 'node:child_process';
import assert from 'node:assert/strict';

const tests=path.dirname(fileURLToPath(import.meta.url));
const root=path.resolve(process.argv[2]||'.'), modules=path.resolve(process.argv[3]||'website/dsp');
const {processPair,MAX_SECONDS,RATE}=await import(pathToFileURL(path.join(modules,'morph-core.js')));
const {decodeFile,wavBlob,LIMITS}=await import(pathToFileURL(path.join(modules,'morph-client.js')));
const scratch=fs.mkdtempSync(path.join(os.tmpdir(),'morph-site-parity-'));
const readWav=async name=>(await decodeFile(new Blob([fs.readFileSync(path.join(root,'tests/fixtures',name))]))).channels;
const a=await readWav('stereo48.wav');
const guide=[a[1].slice(0,7969).reverse(),a[0].slice(0,7969)];
const crop=[guide[1].slice(0,600),guide[0].slice(2,602)];
const muted=a.map(c=>c.map(()=>0));
const stereoBuffer=cs=>{const out=Buffer.alloc(cs[0].length*8);for(let i=0;i<cs[0].length;i++)for(let c=0;c<2;c++)out.writeFloatLE(cs[c][i],8*i+4*c);return out;};
const report=[];
try{
    execFileSync(process.env.CXX||'c++',['-O2','-std=c++20','-I'+path.join(root,'src'),path.join(tests,'native-reference.cpp'),path.join(root,'src/dsp/morph-dsp.cpp'),'-o',path.join(scratch,'reference')]);
    for(const [label,p,q,amount,mode] of [
        ['dry',a,guide,0,'stretch'],['partial stretch',a,guide,.43,'stretch'],['full stretch',a,guide,1,'stretch'],
        ['partial loop',a,guide,.73,'loop'],['long ratio loop',a,crop,1,'loop'],['silent guide',a,muted,1,'loop'],
        ['identical',a,a,.99,'stretch']]){
        fs.writeFileSync(path.join(scratch,'a'),stereoBuffer(p));fs.writeFileSync(path.join(scratch,'b'),stereoBuffer(q));
        execFileSync(path.join(scratch,'reference'),['a','b',String(amount),mode,'ab','ba'],{cwd:scratch});
        const actual=processPair(p,q,amount,mode);
        for(const key of ['ab','ba']){
            const ours=stereoBuffer(actual[key]),theirs=fs.readFileSync(path.join(scratch,key));assert.equal(ours.length,theirs.length);
            let e=0,s=0,peak=0,delta=0;
            for(let off=0;off<ours.length;off+=4){
                const x=ours.readFloatLE(off),y=theirs.readFloatLE(off);assert(Number.isFinite(x));peak=Math.max(peak,Math.abs(x));
                e+=(x-y)**2;s+=y*y;delta=Math.max(delta,Math.abs(x-y));
            }
            const db=10*Math.log10((e+1e-40)/(s+1e-30));
            if(!e) assert(ours.equals(theirs)); else assert(db< -75,label+' '+key+' '+db);
            assert(peak<=1);
            const wav=wavBlob({channels:actual[key],frames:actual[key][0].length}),decoded=await decodeFile(wav);
            assert.equal(decoded.frames,actual[key][0].length);assert.equal(decoded.sampleRate,48000);
            for(let c=0;c<2;c++)for(let i=0;i<decoded.frames;i++)assert(Math.abs(decoded.channels[c][i]-actual[key][c][i])<=1/8388608);
            report.push({label,key,frames:decoded.frames,errorDb:e?+db.toFixed(2):'bit exact',maxError:delta});
        }
    }
    assert.throws(()=>processPair(a,crop,1,'stretch'),/4:1/);
    assert.throws(()=>processPair(a,guide,NaN,'loop'));
    assert.throws(()=>processPair([new Float32Array([NaN]),new Float32Array([0])],a,.5,'loop'));
    const quiet=a.map(c=>c.map(x=>x*1e-8));assert.deepEqual(processPair(a,quiet,1,'loop').ab,a);
    const loud=a.map(c=>c.map(x=>x*100));
    const loudBlob=wavBlob({channels:loud,frames:loud[0].length});
    assert.equal(new DataView(await loudBlob.arrayBuffer()).getUint16(20,true),3);
    assert.deepEqual((await decodeFile(loudBlob)).channels,loud);
    const controller=new AbortController();controller.abort();await assert.rejects(decodeFile(new Blob(),{signal:controller.signal}),{name:'AbortError'});
    assert.equal(MAX_SECONDS,60);
    assert.equal(LIMITS.maxSeconds,60);
    assert.equal(LIMITS.maxBytes,32*1024*1024);
    await assert.rejects(decodeFile(new Blob([Buffer.alloc(LIMITS.maxBytes+1)])),/32 MiB/);
    // Repeat the existing first-party codec fixture only to exercise the exact length boundary.
    // No additional audio asset is written or distributed.
    const frames=RATE*MAX_SECONDS;
    const repeated=a.map(c=>{const out=new Float32Array(frames);for(let i=0;i<frames;i+=c.length)out.set(c.subarray(0,frames-i),i);return out;});
    const atLimit=wavBlob({channels:repeated,frames}),boundary=await decodeFile(atLimit);
    assert.equal(boundary.frames,frames);
    assert.equal(boundary.duration,60);
    assert.deepEqual(boundary.channels,repeated);
    const wav=Buffer.from(await atLimit.arrayBuffer()),over=Buffer.concat([wav,wav.subarray(44,50)]);
    over.writeUInt32LE(over.length-8,4);over.writeUInt32LE(over.length-44,40);
    await assert.rejects(decodeFile(new Blob([over])),/60 seconds/);
    await assert.rejects(decodeFile(new Blob(['wvpk'])),/WavPack.*Mac plug-in/);
    assert.throws(()=>processPair([new Float32Array(frames+1),new Float32Array(frames+1)],a,0,'loop'),/60 seconds/);
    console.log(JSON.stringify({gates:'pass',rows:report},null,2));
}finally{fs.rmSync(scratch,{recursive:true,force:true});}
