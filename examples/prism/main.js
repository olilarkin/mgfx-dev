import {bpm,duration} from './clock.js';
import {sculpture} from './sculpture.js';

const draw=sculpture();
const audio=new AudioContext({sampleRate:48000});
const track=audio.createBufferSource();
track.buffer=await audio.decodeAudioData(await (await fetch('Prism.wav')).arrayBuffer());
track.connect(audio.destination);
let start;
function frame(){
    if(start===undefined){
        draw(0);
        start=audio.currentTime+.25;
        track.start(start);
        audio.resume();
    }
    const seconds=Math.max(0,audio.currentTime-start);
    if(seconds>=duration){window.close();return;}
    draw(seconds*bpm/60);
    requestAnimationFrame(frame);
}
window.addEventListener('keydown',e=>{
    if(e.key==='Escape') window.close();
    if(e.key===' '&&!e.repeat) audio.state==='running'?audio.suspend():audio.resume();
});
requestAnimationFrame(frame);
