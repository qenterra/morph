// MIT · QenTerra. Browser port of src/dsp/morph-dsp.cpp from Morph 1.0.0.
export const RATE = 48000;
export const MAX_SECONDS = 20;
const N = 2048, H = 512, K = N / 2 + 1;
const DRY = Math.fround(3.16227766e-6);
const clamp = (x, lo, hi) => Math.min(hi, Math.max(lo, x));
const stereo = n => [new Float32Array(n), new Float32Array(n)];
const lerp = (a,b,t) => a + t * (b-a);
const rev = new Uint16Array(N), windowFn = new Float32Array(N);
const twRe = new Float32Array(N/2), twIm = new Float32Array(N/2);
const low = new Uint16Array(K), high = new Uint16Array(K);
const pi = Math.fround(Math.PI);
for (let i=0; i<N; i++) {
    let r=0, b=i;
    for (let j=N; j>1; j>>=1) { r=(r<<1)|(b&1); b>>=1; }
    rev[i]=r;
    windowFn[i]=Math.sin(Math.fround(pi*(i+.5))/N);
    if(i<N/2) {
        const angle=Math.fround(-2*pi*i)/N;
        twRe[i]=Math.cos(angle); twIm[i]=Math.sin(angle);
    }
    if(i<K) {
        const half=Math.max(2,Math.round(Math.fround(i*Math.fround(.135))));
        low[i]=Math.max(0,i-half); high[i]=Math.min(K,i+half+1);
    }
}

function fft(re, im, inverse) {
    for(let i=0;i<N;i++) {
        const j=rev[i];
        if(i<j) {
            let t=re[i]; re[i]=re[j]; re[j]=t;
            t=im[i]; im[i]=im[j]; im[j]=t;
        }
    }
    const sign=inverse?-1:1;
    for(let len=2;len<=N;len*=2) {
        const half=len/2, step=N/len;
        for(let off=0;off<N;off+=len) for(let j=0;j<half;j++) {
            const e=off+j, o=e+half, tr=twRe[j*step], ti=sign*twIm[j*step];
            const er=re[e], ei=im[e], or=re[o], oi=im[o];
            const r=Math.fround(or*tr-oi*ti), m=Math.fround(or*ti+oi*tr);
            re[e]=er+r; im[e]=ei+m; re[o]=er-r; im[o]=ei-m;
        }
    }
    if(inverse) for(let i=0;i<N;i++){re[i]/=N;im[i]/=N;}
}

function inspect(ch) {
    if(!Array.isArray(ch)||ch.length!==2||!ch.every(c=>c instanceof Float32Array)
        ||!ch[0].length||ch[0].length!==ch[1].length||ch[0].length>MAX_SECONDS*RATE)
        throw new Error('Choose a mono or stereo file up to '+MAX_SECONDS+' seconds long.');
    let total=0,peak=0;
    for(const c of ch) for(let i=0;i<c.length;i++){
        const s=c[i]; if(!Number.isFinite(s)) throw new Error('This file contains invalid audio samples.');
        peak=Math.max(peak,Math.abs(s)); total+=s*s;
    }
    return {rms:Math.sqrt(total/(2*ch[0].length)),peak};
}

function correlation(src,tail,cand,hop) {
    let ab=0,aa=0,bb=0;
    const stride=Math.max(1,Math.floor(hop/64));
    for(let i=0;i<hop;i+=stride) for(let c=0;c<2;c++) {
        const a=src[c][tail+i], b=src[c][cand+i];
        ab+=a*b; aa+=a*a; bb+=b*b;
    }
    return ab/Math.sqrt(aa*bb+1e-30);
}

function align(src,target,mode) {
    const n=src[0].length;
    if(n===target) return src;
    const out=stereo(target);
    if(mode==='loop') {
        const fade=Math.min(240,Math.floor(n/4)),period=n-fade;
        for(let i=0;i<target;i++) {
            const k=i<n?i:fade+(i-n)%period, seam=target>n&&fade>1&&k>=period;
            const t=seam?(k-period)/(fade-1):0, a=t*t*(3-2*t);
            for(let c=0;c<2;c++) out[c][i]=seam?lerp(src[c][k],src[c][k-period],a):src[c][k];
        }
        return out;
    }
    let grain=1024;
    while(grain>2&&grain>Math.min(n,target)) grain/=2;
    if(n===1||target===1){for(let c=0;c<2;c++)out[c].fill(src[c][0]);return out;}
    const hop=grain/2,radius=Math.min(216,Math.floor(hop/2)),stride=clamp(Math.floor(radius/8),1,6);
    let prev=0;
    for(let c=0;c<2;c++)out[c].set(src[c].subarray(0,grain));
    for(let dest=hop;dest<target;dest+=hop){
        const nominal=clamp(Math.round(dest*n/target),0,n-grain);
        const lo=Math.max(0,nominal-radius), hi=Math.min(n-grain,nominal+radius);
        const score=s=>correlation(src,prev+hop,s,hop)-.004*Math.abs(s-nominal)/Math.max(1,radius);
        let start=nominal,best=score(start);
        for(let s=lo;s<=hi;s+=stride){const q=score(s);if(q>best){best=q;start=s;}}
        let refined=start;
        for(let s=Math.max(lo,start-stride+1);s<=Math.min(hi,start+stride-1);s++){
            const q=score(s);if(q>best){best=q;refined=s;}
        }
        start=refined;
        for(let j=0;j<Math.min(grain,target-dest);j++){
            const t=Math.min(1,j/Math.max(1,hop-1)),a=t*t*(3-2*t);
            for(let c=0;c<2;c++){
                const v=src[c][start+j];
                out[c][dest+j]=j<hop?lerp(out[c][dest+j],v,a):v;
            }
        }
        prev=start;
    }
    return out;
}

class Frame {
    constructor(){this.re=new Float32Array(N);this.im=new Float32Array(N);this.power=new Float64Array(K+1);this.rms=0;}
    read(ch,off) {
        const {re,im,power}=this, n=ch[0].length;
        let energy=0;
        for(let j=0;j<N;j++){
            const i=j+off;
            re[j]=(i>=0&&i<n)?ch[0][i]*windowFn[j]:0;
            im[j]=(i>=0&&i<n)?ch[1][i]*windowFn[j]:0;
            energy+=Math.fround(re[j]*re[j]+im[j]*im[j]);
        }
        this.rms=Math.sqrt(energy/N);
        fft(re,im,false);
        for(let k=0;k<K;k++){
            const j=(N-k)%N;
            const v=Math.fround(re[k]*re[k]+im[k]*im[k]), w=Math.fround(re[j]*re[j]+im[j]*im[j]);
            power[k+1]=power[k]+.5*Math.fround(v+w);
        }
    }
}

function direction(primary,secondary,lp,ls,amount,mode,onProgress) {
    const n=primary[0].length;
    if(amount===0||lp.peak<=DRY||ls.peak<=DRY){onProgress(1);return primary.map(c=>c.slice());}
    const guide=align(secondary,n,mode), out=stereo(n);
    const x=new Frame(),y=new Frame(),prev=new Float32Array(K),smoothed=new Float32Array(K);
    let count=0;
    for(let pos=H-N;pos<n;pos+=H) {
        x.read(primary,pos);y.read(guide,pos);
        const ex=x.power[K],ey=y.power[K];
        let flux=0,mag=0;
        for(let k=0;k<K;k++){
            const m=Math.fround(Math.sqrt(Math.max(0,x.power[k+1]-x.power[k])));
            flux+=Math.max(0,m-prev[k]); mag+=m; prev[k]=m;
        }
        const trans=clamp((flux/(mag+1e-20)-.06)*2.5,0,1);
        const active=clamp((Math.min(x.rms,y.rms)-DRY)/(3*DRY),0,1);
        const strength=amount*active*(1-.78*trans);
        const dyn=clamp(.27*Math.log((y.rms/(ls.rms+1e-12)+.04)/(x.rms/(lp.rms+1e-12)+.04)),-.46051702,.46051702);
        for(let k=0;k<K;k++){
            const lo=low[k],hi=high[k];
            const ps=(x.power[hi]-x.power[lo])/((ex+1e-24)*(hi-lo));
            const gs=(y.power[hi]-y.power[lo])/((ey+1e-24)*(hi-lo));
            const colour=clamp(.5*Math.log((gs+1e-6)/(ps+1e-6)),-1.38155106,1.38155106);
            smoothed[k]+=.48*(colour+dyn-smoothed[k]);
            const gain=Math.fround(Math.exp(strength*smoothed[k]*Math.min(1,k*.5)));
            x.re[k]*=gain;x.im[k]*=gain;
            if(k!==0&&k!==N/2){x.re[N-k]*=gain;x.im[N-k]*=gain;}
        }
        fft(x.re,x.im,true);
        const first=Math.max(0,-pos),last=Math.min(N,n-pos);
        for(let j=first;j<last;j++){
            const w=.5*windowFn[j];
            out[0][pos+j]+=w*x.re[j];out[1][pos+j]+=w*x.im[j];
        }
        if((++count&15)===0)onProgress(Math.max(0,pos/n));
    }
    for(let c=0;c<2;c++) for(let i=0;i<n;i++){
        const v=out[c][i],abs=Math.abs(v), threshold=clamp(Math.abs(primary[c][i]),.94,.99999);
        if(abs>threshold){const over=abs-threshold,w=1-threshold;out[c][i]=Math.sign(v)*(threshold+w*(over/(w+over)));}
        else if(abs<1e-30)out[c][i]=0;
    }
    onProgress(1);
    return out;
}

export function processPair(a,b,amount,timing,onProgress=()=>{}){
    if(!Number.isFinite(amount)||amount<0||amount>1)throw new Error('Morph amount must be between 0 and 100%.');
    if(timing!=='stretch'&&timing!=='loop')throw new Error('Choose Stretch or Loop timing.');
    const la=inspect(a),lb=inspect(b);
    if(amount>0&&Math.max(la.peak,lb.peak)>1e12)throw new Error('This file exceeds the safe processing level.');
    const n=a[0].length,m=b[0].length,weight=n/(n+m);
    if(amount>0&&timing==='stretch'&&Math.max(n,m)>Math.min(n,m)*4)
        throw new Error('These files differ by more than 4:1 in length. Choose Loop or use closer lengths.');
    const ab=direction(a,b,la,lb,Math.fround(amount),timing,p=>onProgress(p*weight));
    const ba=direction(b,a,lb,la,Math.fround(amount),timing,p=>onProgress(weight+p*(1-weight)));
    return {ab,ba};
}
