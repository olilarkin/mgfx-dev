export const bpm = 145, duration = 180;
const clamp = x => Math.max(0, Math.min(1,x));
export function smooth(x) { x=clamp(x); return x*x*(3-2*x); }
const patterns = ['1001001010100100','1011010110101101','1110101101101011','1101101011011110'];
export function cue(b) {
    const n=Math.floor(b), bar=n>>2, step=Math.floor(b*4);
    const breakdown = b<32 || (b>=160 && b<208) || (b>=336 && b<352) || b>=416;
    const lift = [32,96,160,208,272,336,352,416].reduce((v,k)=>Math.max(v,b<k?smooth((b-k+16)/16):0),0);
    const kick = !breakdown && n%64!==63 && lift<=.97;
    const gate = +patterns[(bar>>3)%4][step%16];
    const drive = breakdown ? 0.26 : (b>=96&&b<160 || b>=272 ? 1 : .72);
    return {kick,gate,drive,lift,fade:smooth(b/8)*smooth((435-b)/10)};
}
