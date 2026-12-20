// Feed the native fallback the same scene curves, glyph strokes and strikes.
import { scenes } from "./scenes";
import { Score, type Strike } from "./score";
import { layoutWord } from "./glyphs";

export function startCPU(width: number, height: number, sceneSeconds: number) {
    const score = new Score();
    let pending: Strike[] = [], active: number[][] = [];
    let last = 0, lastWord = "";
    const values = (s: typeof scenes[number]) => {
        const b = s.behaviour;
        return [b.sensorAngle, b.sensorDistance, b.turn, b.speed, b.decay, b.diffuse,
            b.next, b.previous, ...s.palette.flat(), ...s.background, s.word ? 5 : 0];
    };
    const live = values(scenes[0]!);
    function tick(time: number) {
        const scene = scenes[Math.floor(time / sceneSeconds) % scenes.length]!;
        const dt = time - last;
        last = time;
        values(scene).forEach((v,i) => {
            live[i] += (v-live[i]!) * (1-Math.exp(-dt*(i === 20 ? 1.6 : 1.1)));
        });
        pending.push(...score.advance(time, scene, 0));
        for (const s of pending) if (s.time <= time)
            active.push([.5+s.pan*.42, .12+s.height*.76, s.time, s.strength]);
        pending = pending.filter(s=>s.time>time);
        active = active.filter(p=>time-p[2]! < 2.7).slice(-8);
        let strokes: number[] = [];
        if (scene.word && lastWord !== scene.word) {
            lastWord = scene.word;
            strokes = Array.from(layoutWord(lastWord, {width, height}));
        }
        return JSON.stringify([live,active,strokes]);
    }
    Object.assign(globalThis,{myceliumStep:tick});
}
