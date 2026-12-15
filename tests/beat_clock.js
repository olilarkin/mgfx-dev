// No network activity. Exercise the same API with and without the Link SDK.
const clock = mgfx.clock;
function check(ok, label) { if (!ok) throw Error(label); }
const initial = clock.capture();
check(!initial.linkEnabled && !initial.startStopSync && !initial.peers, 'initial sync');
check(initial.bpm === 120 && initial.quantum === 4 && !initial.playing, 'defaults');
check(!clock.setTempo(NaN) && !clock.setTempo(-60), 'invalid tempo');
check(!clock.capture(0) && !clock.capture(4, Infinity), 'invalid capture');
check(clock.setTempo(150), 'tempo');
clock.setPlaying(true);
const now = clock.capture(3);
const future = clock.capture(3, 400);
check(now.playing && now.phase >= 0 && now.phase < 3, 'transport and phase');
const expected = (future.timeMs - now.timeMs) * 150 / 60000;
check(Math.abs(future.beat - now.beat - expected) < 0.0001, 'presentation offset');
clock.setPlaying(false);
check(!clock.capture().playing, 'stop');
check(clock.setStartStopSync(true) === clock.linkAvailable, 'sync support');
check(clock.setStartStopSync(false), 'disable sync');
if (!clock.linkAvailable) check(!clock.setLinkEnabled(true), 'local fallback');
console.log('Beat clock passed');
