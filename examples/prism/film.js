import {bpm} from './clock.js';
import {sculpture} from './sculpture.js';
const draw=sculpture();
let frame=0;
function render(){
    draw(frame++*bpm/1800);
    requestAnimationFrame(render);
}
requestAnimationFrame(render);
