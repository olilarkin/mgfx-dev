// Render the stereo master once. Live Web Audio and the film use the same samples.
import {writeFileSync} from 'node:fs';
import {bpm,duration,cue,smooth} from './clock.js';
const R=48000, N=R*duration, beat=60/bpm;
const {sin,exp,tanh,PI}=Math, tau=2*PI;
const out=Buffer.alloc(44+4*N);
out.write('RIFF'); out.writeUInt32LE(out.length-8,4); out.write('WAVEfmt ',8);
out.writeUInt32LE(16,16); out.writeUInt16LE(1,20); out.writeUInt16LE(2,22);
out.writeUInt32LE(R,24); out.writeUInt32LE(R*4,28); out.writeUInt16LE(4,32);
out.writeUInt16LE(16,34); out.write('data',36); out.writeUInt32LE(4*N,40);
const hz=n=>46.2493*2**(n/12);
let seed=19831;
function noise(){seed=(Math.imul(seed,1664525)+1013904223)>>>0;return seed/2147483648-1;}
const chords=[[12,19,24,27,34],[8,15,20,24,31],[10,17,22,26,29],[5,12,17,20,27]];
const motif=[0,7,12,15,19,12,7,10,0,12,15,7,22,19,15,10];
const dl=new Float32Array(Math.round(.75*beat*R)),dr=new Float32Array(Math.round(1.25*beat*R));
const tanks=[1559,1867,2137,2473,3163,3637].map(n=>new Float32Array(n));
const damp=new Float64Array(6);
let hp=0, lp=0, slow=0, a=0, acid=0, bass=0, low=0, band=0, echoL=0,echoR=0;
let state, note,root,step=-1;
for(let i=0;i<N;i++){
    const t=i/R,b=t/beat,n=Math.floor(b),f=b-n,k=Math.floor(b*4),u=b*4-k;
    if(k!==step){
        state=cue(k/4);step=k;
        root=[0,-4,-2,-7][(n>>4)%4];
        note=hz(24+root+motif[(k+(n>>4)*3)%16]);
    }
    const {drive,gate,kick,lift}=state;
    const final=smooth((435-b)/10), intro=smooth(b/8);
    const x=f*beat,y=u*beat;
    const white=noise(), air=white-hp;
    hp+=.59*air;lp+=.09*(white-lp);slow+=.012*(lp-slow);
    const drum=kick? .72*tanh(1.55*sin(tau*(46*x+3.86*(1-exp(-43*x))+.31*(1-exp(-285*x))))*exp(-9*x))
        +.12*white*exp(-490*x):0;
    const pump=kick?smooth((f-.07)/.48):1;
    const pulse=smooth(u*20)*smooth((.89-u)*5);
    bass+=tau*hz(root+(k%16===15?12:0))/R;
    const sub=kick&&k%4!==0?.322*pulse*(sin(bass)+.33*sin(2*bass)+.21*sin(3*bass)*exp(-23*y)):0;
    const hats=(b>47&&b<416?drive:0)*air*(k%4===2?.143*exp(-29*y):.064*exp(-113*y));
    const clap=(n%2&&drive>.65&&b>64)?(white-hp*.72)*.179*(exp(-22*x)+.7*exp(-150*(x%.012))*(x<.036)):0;
    const rush=(lp-slow)*lift*lift*.52;
    // Five detuned voices crossfade across chord boundaries.
    let left=0,right=0;
    for(let j=0;j<2;j++){
        const chord=chords[((n>>4)+3+j)%4], weight=j?smooth(b%16/3):1-smooth(b%16/3);
        if(!weight) continue;
        for(let v=0;v<5;v++){
            const phase=tau*hz(chord[v])*t,mod=.7*sin(.51*t+v*1.7);
            left+=weight*(sin(phase+mod)+.42*sin(phase*2.002+mod)+.32*sin(phase*.997));
            right+=weight*(sin(phase*1.002-mod)+.42*sin(phase*1.998-mod)+.32*sin(phase*1.005));
        }
    }
    a+=((gate ? pulse:0)-a)*.007;
    const pad=(.028+.017*(1-drive))*(.53+.92*a)*(.48+.52*pump);
    const drone=.081*sin(tau*hz(0)*t+.26*sin(t*.4))*(1-.8*drive);
    // Resonant low-pass on a phase-continuous saw, with a plucked FM overtone.
    acid=(acid+note/R)%1;
    const cutoff=.025+(.08+.27*lift+.06*sin(b*.113))*a*exp(-18*y);
    low+=cutoff*band;
    band+=cutoff*(acid*2-1-low-.47*band);
    const pluck=(tanh(low*1.9)+.55*sin(tau*acid+2*exp(-42*y)*sin(2*tau*acid)))*a*exp(-13*y)
        *(.054+.065*drive)*smooth((b-15)/30)*(.4+.6*pump);
    const pan=.5+.38*sin(k*2.4);
    const l=i%dl.length,r=i%dr.length;
    echoL+=.28*(dl[l]-echoL); echoR+=.28*(dr[r]-echoR);
    dl[l]=pluck*pan+echoR*.47;dr[r]=pluck*(1-pan)+echoL*.52;
    const dry=drum+sub+clap+drone+hats+rush;
    let L=left*pad+pluck*pan+echoL*.69,Rt=right*pad+pluck*(1-pan)+echoR*.69;
    let tail=0;
    for(let v=0;v<6;v++){
        const line=tanks[v],p=i%line.length;
        damp[v]+=.31*(line[p]-damp[v]);
        line[p]=.23*(L+Rt+clap+ rush)+damp[v]*.81;
        tail+=damp[v]*(v%2?1:-1);
    }
    const gain=.91*intro*final;
    out.writeInt16LE(Math.round(32767*gain*tanh(1.51*(dry+L+.29*tail))),44+i*4);
    out.writeInt16LE(Math.round(32767*gain*tanh(1.51*(dry+Rt-.29*tail))),46+i*4);
}
writeFileSync('Prism.wav',out);
