// Aether: 2,097,152 particles in ten scenes over a 150-second loop.
// WGSL port of the Metal shaders (Common, Cosmos, Life, Metamorphosis, Render).
// Original Aether (Swift, AppKit, Metal) by Ivan Fioravanti:
// https://github.com/ivanfioravanti/aether

const COUNT: u32 = 2097152u;
const PI: f32 = 3.14159265358979;
const TAU: f32 = 6.28318530717959;
const gold = vec3f(1., .43, .105);
const honey = vec3f(1., .69, .29);
const ice = vec3f(.19, .75, 1.);
const blue = vec3f(.055, .21, .74);
const pearl = vec3f(.93, .95, 1.);
const rose = vec3f(1., .105, .048);

struct Params {
    stage: vec4f,   // source scene, destination scene, fraction, time
    screen: vec4f,  // width, height, aspect, resolution scale
    view: vec4f,    // yaw, pitch, zoom, time step
    hand: vec4f,    // cursor (screen units), force, physics state
    optics: vec4f,  // reserved
}
struct Sample { p: vec3f, c: vec3f, size: f32 }
struct Seed { u: f32, v: f32, w: f32, k: f32, a: f32, b: f32, h: f32, j: f32, id: u32 }
struct Grain { positionSize: vec4f, light: vec4f }
struct Spring { offset: vec4f, velocity: vec4f }

@group(0) @binding(0) var<storage, read_write> grains: array<Grain>;
@group(0) @binding(1) var<storage, read_write> springs: array<Spring>;
@group(0) @binding(2) var<uniform> P: Params;
@group(0) @binding(3) var<storage, read> grainsIn: array<Grain>;
@group(0) @binding(4) var tex0: texture_2d<f32>;
@group(0) @binding(5) var tex1: texture_2d<f32>;
@group(0) @binding(6) var tex2: texture_2d<f32>;
@group(0) @binding(7) var linearTap: sampler;

// ---------------------------------------------------------------- common

fn hashU(x0: u32) -> u32 {
    var x = x0;
    x ^= x >> 16u; x *= 0x7feb352du; x ^= x >> 15u; x *= 0x846ca68bu;
    return x ^ (x >> 16u);
}
fn rand1(x: u32) -> f32 { return f32(hashU(x) >> 8u) * (1. / 16777216.); }
fn seedFor(i: u32) -> Seed {
    return Seed(rand1(i), rand1(i + 3232181u), rand1(i + 7598591u), rand1(i + 10687729u),
                rand1(i + 13799143u), rand1(i + 16778357u), rand1(i + 19473681u), rand1(i + 22469543u), i);
}
fn sq(x: f32) -> f32 { return x * x; }
fn bell(x: f32) -> f32 { return exp2(-1.44 * x * x); }
fn band(x: f32, w: f32) -> f32 { return bell(x / w); }
fn ease(x: f32) -> f32 { return x * x * (3. - 2. * x); }
fn rot(v: vec2f, a: f32) -> vec2f {
    let c = cos(a); let s = sin(a);
    return vec2f(v.x * c - v.y * s, v.y * c + v.x * s);
}
fn rotXY(p: vec3f, a: f32) -> vec3f { let r = rot(p.xy, a); return vec3f(r.x, r.y, p.z); }
fn rotXZ(p: vec3f, a: f32) -> vec3f { let r = rot(p.xz, a); return vec3f(r.x, p.y, r.y); }
fn rotYZ(p: vec3f, a: f32) -> vec3f { let r = rot(p.yz, a); return vec3f(p.x, r.x, r.y); }
fn polar(angle: f32) -> vec2f { return vec2f(cos(angle), sin(angle)); }
fn sphere(u: f32, v: f32) -> vec3f {
    let y = v * 2. - 1.;
    let r = polar(TAU * u) * sqrt(max(0., 1. - y * y));
    return vec3f(r.x, y, r.y);
}
fn hash2(p: vec2f) -> f32 {
    var p3 = fract(vec3f(p.xyx) * vec3f(.1031, .11369, .13787));
    p3 += dot(p3, p3.yzx + 19.19);
    return fract((p3.x + p3.y) * p3.z);
}
fn n2(p: vec2f) -> f32 {
    let i = floor(p);
    var f = fract(p);
    f = f * f * (3. - 2. * f);
    return mix(mix(hash2(i), hash2(i + vec2f(1., 0.)), f.x),
               mix(hash2(i + vec2f(0., 1.)), hash2(i + 1.), f.x), f.y);
}
fn fbm(p0: vec2f) -> f32 {
    var p = p0;
    var r = 0.;
    var a = .52;
    for (var i = 0; i < 5; i++) {
        r += a * n2(p);
        p = vec2f(1.62 * p.x - 1.23 * p.y, 1.23 * p.x + 1.62 * p.y) + 13.4;
        a *= .49;
    }
    return r;
}
fn bez(a: vec3f, b: vec3f, c: vec3f, d: vec3f, t: f32) -> vec3f {
    let x = 1. - t;
    return a * x * x * x + 3. * b * x * x * t + 3. * c * x * t * t + d * t * t * t;
}
// Tube with a stable local frame and a mildly flared end.
fn pipeAt(a: vec3f, b: vec3f, c: vec3f, d: vec3f, t: f32, angle: f32, radius: f32,
          norm: ptr<function, vec3f>) -> vec3f {
    let tangent = normalize(mix(mix(b - a, c - b, t), mix(c - b, d - c, t), t));
    let side = normalize(cross(tangent, vec3f(.01, .01, 1.)));
    *norm = side * cos(angle) + cross(tangent, side) * sin(angle);
    return bez(a, b, c, d, t) + *norm * radius;
}
fn beat(t: f32) -> f32 {
    let x = fract((t - 120.) / 1.5);
    return band(x - .11, .056) + .57 * band(x - .29, .075);
}

// ---------------------------------------------------------------- cosmos

fn origin(s: Seed) -> Sample { return Sample(vec3f(0.), honey, 0.); }

fn galaxy(s: Seed, t: f32) -> Sample {
    let time = t - 10.;
    let arm = floor(s.k * 5.);
    let r = 1.84 * pow(s.u, 1.16);
    let fuzz = s.w + s.a + s.b - 1.5;
    let dust = s.h + s.v + s.j - 1.5;
    var angle = arm * TAU / 5. + .22 * sin(arm * 3.) - 3.55 * log(r + .18) + .081 * time;
    angle += .14 * sin(r * 4. + arm + time * .09) + .09 * sin(arm * 7. + r * 9.);
    let lane = floor(s.v * 13.);
    angle += .29 * sin(lane * 3.4 + arm) + .046 * sin(14. * r + lane) + .02 * sin(32. * r + lane);
    angle += fuzz * (.025 + .32 * sq(s.j)) + .28 * exp(-3. * r) * dust;
    let thickness = .025 + .09 * sq(s.j);
    var h = thickness * dust + .04 * sin(angle * 3. + 3. * r) * r;
    if (s.k < .14) { angle = s.v * TAU + .09 * time; h *= 1.9; }
    let disk = polar(angle) * r;
    var p = vec3f(disk.x, h, disk.y);
    let cloud = n2(disk * 7. + n2(21. * disk));
    let hot = smoothstep(.38, .89, cloud);
    var c = mix(vec3f(.12, .11, .4), ice, hot);
    c = mix(c, vec3f(1., .26, .12), .68 * band(r - .64, .28));
    c = mix(c, honey, band(r, .41));
    c *= .044 + .19 * hot + .22 * pow(s.h, 8.);
    c *= 1. - smoothstep(1.18, 1.86, r);
    if (s.k < .14) { c *= .51; }
    if (s.w > .992) { c = mix(vec3f(.18, .39, .85), vec3f(1., .67, .33), s.a) * (.7 + 1.6 * s.h); }
    if (s.k > .93) {
        p = sphere(s.b, s.h) * (.003 + .45 * pow(s.u, 2.)) * vec3f(1., .54, 1.);
        c = honey * .045;
    }
    p = rotYZ(p, -.48 - .15 * sin(.26 * time));
    p = rotXY(p, .323 + .031 * time);
    p *= 1. + .012 * time;
    return Sample(p, c, select(1.82, 3.8, s.w > .998));
}

fn lid(x: f32, side: f32) -> f32 {
    let f = 1. - pow(abs(x), 1.75);
    return .018 * x + side * select(.452, .605, side > 0.) * f + .064 * sin(4. * x) * f;
}
fn iris(s: Seed, t: f32) -> Sample {
    let dt = t - 24.;
    let blink = 1. - .91 * band(t - 29.6, .225);
    var p: vec3f;
    var c: vec3f;
    let size = 1.7;
    if (s.k < .60) {
        // Fibres with shared knots, branching crypts, and a scalloped collarette.
        let ray = floor(s.v * 1800.);
        var a = ray * (TAU / 1800.);
        let f = rand1(u32(ray) + 99u);
        let u = s.u;
        let r0 = .189 + .019 * sin(dt * 1.7) + .008 * sin(4. * dt);
        let r = mix(r0, .595, u);
        let twist = .047 * sin(7. * a + u * 5. + dt * .21) + .023 * sin(19. * a - u * 9.);
        let collar = .30 + .07 * sin(11. * a) + .053 * sin(34. * a) + .022 * sin(70. * a);
        let wave = band(u - collar, .083);
        a += twist * sq(sin(PI * u)) + .015 * sin(u * 17. + f * TAU) + .008 * (s.a - .5);
        let xy = polar(a) * r + vec2f(.052 * sin(.72 * dt), .031 * sin(1.3 * dt) + .033);
        p = vec3f(xy, .25 - .37 * r * r + .03 * (s.b - .5) + .022 * wave);
        var val = .075 + .54 * pow(f, 4.) + .09 * sq(sin(122. * a));
        val *= .34 + .66 * n2(vec2f(u * 12., ray * .031));
        c = mix(vec3f(.022, .22, .72), vec3f(.23, .98, 1.), .3 + .69 * sin(41. * a + 3. * u));
        c = max(c, blue * .4);
        c = mix(c, gold, .95 * band(u, .285) + .63 * wave);
        c *= val * (1. - .82 * smoothstep(.75, 1., u));
        c += honey * (.33 * wave * pow(s.h, 3.) + .3 * band(u, .023));
        if (s.k < .012) {
            p = vec3f(vec2f(-.187, .226) + vec2f((s.u - .5) * .168, (s.h - .5) * .071), .29);
            p.y += p.x * .18;
            c = pearl * select(.018, .65, s.w > .968);
        }
        let x = p.x / 1.345;
        let limit = lid(x, select(-1., 1., p.y > 0.)) * blink;
        c *= 1. - smoothstep(-.04, .008, abs(p.y) - abs(limit));
    } else {
        var x = s.u * 2. - 1.;
        let sgn = select(-1., 1., s.a > .47);
        let y = lid(x, sgn);
        p = vec3f(x * 1.345, y * blink, .164 - .285 * x * x);
        let fibre = sin(51. * s.u + 3. * sin(26. * s.u));
        if (s.k < .77) {
            p.y = mix(.018 * x * blink, p.y, s.v);
            p.z = .145 - .24 * x * x - p.y * p.y * .7;
            c = mix(vec3f(.014, .038, .115), ice * .089, s.h);
            c *= smoothstep(.563, .65, length(p.xy)) * blink;
            c += gold * .25 * band(s.v - .99, .025);
        } else if (s.k < .935) {
            let l = pow(s.v, 2.);
            p.y += sgn * (l * .34 + .01 * (s.w - .5) + .024 * sin(l * 8. + s.u * 7.));
            p.x += x * l * .27;
            p.z += .029 * sin(14. * l + fibre);
            c = mix(ice, gold, s.v * .7 + (.5 + .5 * fibre) * .17) * (.057 + .11 * s.h) * sq(1. - l);
        } else {
            let lash = floor(s.u * 152.);
            let l = rand1(u32(lash)) * .19 + .112;
            x = lash / 76. - 1.;
            p.x = x * 1.345 + s.v * (x + .26) * .197 + .008 * s.w;
            p.y = lid(x, sgn) * blink + sgn * (s.v * l * select(.52, 1., sgn > 0.) + .07 * s.v * s.v);
            p.z += s.v * .126;
            c = mix(gold, ice, s.b) * .215 * (1. - s.v);
        }
    }
    p = rotXZ(p, .14 * sin(dt * .37));
    p = rotXY(p, -.053 + .014 * dt);
    return Sample(p * (1.06 + .035 * dt), c, size);
}

fn swell(x: f32, z: f32, t: f32) -> f32 {
    let big = .155 * sin(x * 2.83 + z * 3.39 - t * 1.11 + .47 * sin(z * 2.77 + t * .6));
    let medium = .086 * sin(x * 4.8 - z * 5.1 - t * 1.43 + big * 4.);
    let ripples = .035 * sin(z * 10. + x * 9. + t * 2.1 + medium * 9.);
    let fine = .023 * sin(z * 21. - x * 13. + t * 2.63 + big * 15.);
    return big + medium + ripples + fine + .011 * sin(33. * x + 29. * z - t * 3. + medium * 22.);
}
fn ocean(s: Seed, t: f32) -> Sample {
    let dt = t - 39.;
    let z = 2.61 - 14. * pow(s.u, 2.);
    let x = (s.v - .5) * (4. - z) * 1.28;
    let phase = dt + .3 * z;
    let h = swell(x, z, phase);
    let dx = (swell(x + .014, z, phase) - h) * 71.;
    let dz = (swell(x, z + .014, phase) - h) * 71.;
    let n = normalize(vec3f(-dx, 1., -dz));
    var p = vec3f(x, h - .505, z);
    let facing = dot(n, normalize(vec3f(0., 0., 4.) - p));
    let shine = pow(saturate(dot(n, normalize(vec3f(.2 - x * .48, 1., .07)))), 22.);
    let crest = smoothstep(.097, .239, h);
    var c = mix(blue * .21, ice, .26 * crest + .25 * saturate(facing));
    c += ice * .68 * band(facing - .025, .155) * crest;
    c += gold * shine * 1.85 * band(x - .36, 1.32);
    c *= mix(.31, 1., smoothstep(-.05, .24, facing));
    var size = 2.13;
    if (s.w > .87) {
        let spray = pow((s.w - .87) / .13, 3.);
        p.y += spray * crest * (.16 + .24 * s.j);
        p.x += spray * crest * .27;
        c += mix(ice, honey, s.h) * crest * .91;
        size = 1.4 + 2. * s.h;
    }
    if (s.k < .062) {
        let a = s.u * TAU + dt * .08;
        let sun = polar(a) * (.86 + .08 * sqrt(s.v) + .086 * pow(s.w, 10.));
        p = vec3f(sun + vec2f(1.26, 1.18), -6.4 + .25 * s.h);
        c = gold * (.057 + .1 * s.v);
    }
    p = rotYZ(p, .026 * sin(dt * .61) - .048);
    p = rotXY(p, .039 * sin(dt * .41));
    return Sample(p, c * .46, size);
}

// ---------------------------------------------------------------- life

fn back(u: f32, time: f32) -> f32 {
    return .04 + .12 * sin(4.9 * u + .3) - .135 * u + .385 * pow(u, 3.) * sin(time * 1.31 - 4.5 * u + 4.);
}
fn widthOfWhale(u: f32) -> f32 {
    return .36 * pow(saturate(1. - exp(-u * 12.)), .48) * (.16 + .92 * (1. - smoothstep(.23, .98, u)));
}
fn whale(s: Seed, t: f32) -> Sample {
    let time = t - 54.;
    let angle = s.v * TAU;
    let dir = polar(angle);
    let u = s.u;
    var p: vec3f;
    var c: vec3f;
    var size = 1.94;
    let tex = n2(vec2f(23. * u, 38. * s.v)) * .7 + .3 * n2(vec2f(u * 46., s.v * 97.));
    if (s.k < .576) {
        // Blunt rostrum, jaw crease, ventral grooves, dorsal fin and tapered caudal peduncle.
        var w = widthOfWhale(u);
        let rib = sin(angle * 49. + 6. * u + 1.5 * sin(8. * u));
        let jaw = .32 - .69 * smoothstep(0., .28, u);
        let groove = band(dir.y - jaw, .048) * (1. - smoothstep(.265, .315, u));
        let belly = (1. - smoothstep(jaw - .36, jaw, dir.y)) * (1. - smoothstep(.32, .66, u));
        w += .006 * rib * belly - .021 * groove + .006 * tex;
        let dorsal = .129 * band(u - .653, .032) * band(dir.y - 1., .014);
        p = vec3f(mix(-1.31, 1.11, u) + dorsal * .36, back(u, time) + dir.y * w + dorsal, dir.x * w * .88);
        let n = vec3f(.75 * (u - .31), dir.y, dir.x);
        let top = saturate(dot(n, vec3f(-.34, .86, .33)));
        c = mix(vec3f(.021, .118, .22), ice, pow(top, 2.4)) * (.095 + .52 * sq(tex));
        c += mix(ice, honey, .24) * (.182 + .1 * rib) * belly;
        c *= 1. - .985 * groove;
        c += honey * .26 * band(dir.y - jaw - .052, .018) * (1. - smoothstep(.224, .31, u));
        let eye = vec2f((u - .245) * 2.42, (dir.y + .298) * .345);
        let d = length(eye);
        c *= (.043 + .957 * smoothstep(.022, .037, d));
        c += gold * (1.25 * band(d - .019, .0035) + .67 * band(d, .006));
        c += ice * (.12 + .3 * tex) * pow(abs(dir.y), 11.);
        if (s.a > .983) { c += pearl * .5 * sq(tex); }
        c *= .24 + .76 * smoothstep(-.1, .41, dir.x);
    } else if (s.k < .73) {
        // The flukes twist as the last spinal joint drives them up and down.
        let side = select(-1., 1., s.b > .5);
        let span = .58 * side * u;
        let flap = sin(time * 1.31 - .73);
        let chord = (.23 + .073 * sin(3. * u)) * pow(1. - u, .63);
        p.x = 1.04 + .392 * pow(u, 1.7) + chord * s.v;
        p.y = back(1., time) + .086 * u - .053 * sin(u * 3.) + .16 * flap * (s.v - .5) + span * .625;
        p.z = span * .78 + .14 * sin(u * 3.) + .032 * (s.h - .5);
        c = mix(blue * .21, ice, .5 * s.h + .42 * band(s.v, .14)) * .247;
        c += honey * .28 * band(s.v - 1., .044);
    } else if (s.k < .888) {
        let side = select(-1., 1., s.b > .46);
        let chord = pow(1. - u, .53) * (.172 + .114 * sin(PI * u));
        p.x = -.56 + .78 * u + .128 * sin(u * 4.1) + chord * (s.v - .5);
        p.y = back(.325, time) - .059 - (.57 + .2 * sin(1.29 * time + .9)) * u - .093 * sin(u * PI);
        p.z = side * (.29 + .59 * u + .07 * sin(5. * u)) + .037 * (s.h - .5);
        p.x += .016 * sin(u * 54.) * band(s.v, .3);
        c = mix(vec3f(.025, .151, .34), ice, .63 * band(s.v, .214) + .16 * s.h) * .24;
        c += honey * .29 * band(s.v, .04);
        if (side < 0.) { c *= .255; }
    } else {
        // Streaming wake and the suspended spray from the breach.
        let a = s.h * TAU;
        let q = .16 + 1.79 * s.v;
        p.x = -1.32 + s.u * 3.48;
        p.y = back(s.u, time) + cos(a) * q * (.29 + .17 * sin(p.x * 3. - time)) - .36 * s.v;
        p.z = sin(a) * q * .76;
        p.y -= .44 * band(p.x + .98, .49);
        p.y += .054 * sin(16. * s.u + time + s.w);
        c = mix(ice, honey, s.b) * (.05 + .55 * sq(s.w)) * (1. - s.v);
        size = 1.72 + 1.2 * s.a;
    }
    p = rotXY(p, -.212 + .095 * sin(time * .67));
    p.y += .098 * sin(time * .94) - .025;
    p = rotXZ(p, -.19 + .18 * sin(time * .46));
    p *= .905 + .008 * time;
    return Sample(p, c, size);
}

fn flight(s: Seed, t: f32) -> Sample {
    let time = t - 69.;
    let near = s.id < 524288u;
    let i = select(s.id / 512u, s.id / 16384u, near);
    let q = rand1(i + 38911u);
    let r = rand1(i + 41788u);
    let k = rand1(i + 63334u);
    let h = rand1(i + 78991u);
    let j = rand1(i + 87875u);
    let u = fract(q + .047 * time + .018 * sin(time * .74 + 6.28 * q));
    var x = (u - .5) * 5.63;
    let phase = x * 2. - time * .39;
    var y = .374 * sin(phase) + .539 * (r + k - 1.) * (1. + .52 * sin(2.7 * x - time));
    var z = -.94 + .52 * cos(phase) + (j + h - 1.1) * 1.34;
    var bank = .32 * cos(phase) + .26 * sin(6.28 * r + time);
    var span = .023 + .038 * sq(h);
    if (near) {
        x = (fract(q + time * .065) - .5) * 4.48;
        y = .351 * sin(x * 1.62 - time * .39) + 1.28 * (r - .5);
        z = .29 + 1.37 * j + .2 * sin(time + h * 4.);
        span = .07 + .091 * sq(h);
        bank = .236 * cos(x * 2. - time * .39) + .12 * sin(time * 1.1 + h * 5.);
    }
    let flap = time * (4.23 + r * 3.2) + TAU * j;
    let side = select(-1., 1., s.k > .5);
    let w = s.u;
    var b: vec3f;
    if (s.w < .815) {
        let flex = sin(flap - .99 * w) * .681;
        let chord = (.327 - .26 * w) * (.69 + .31 * sin(PI * w));
        let feather = fract(w * 14.);
        b.x = .157 * sin(4.97 * w) - .047 + (s.v - .5) * chord;
        b.x -= .049 * pow(1. - s.v, 2.) * feather;
        b.z = w * side * sqrt(max(.01, 1. - sq(flex)));
        b.y = .211 * sin(PI * w) + w * flex - .049 * w + .059 * s.v;
    } else {
        b.x = (s.u - .5) * .943;
        b.y = .059 * sin(s.u * 6.) + .061 * s.v;
        b.z = (s.b - .5) * (.122 * sqrt(sin(s.u * PI)) + .243 * band(s.u, .137));
    }
    b = rotYZ(b, .121 * sin(phase * 2.));
    b = rotXZ(b, 1.09 + .25 * sin(time * .91 + q * 16.));
    b = rotXY(b, bank);
    let p = vec3f(x, y, z) + b * span;
    var c = mix(vec3f(.086, .22, .69), honey, smoothstep(-.4, .33, y + .21 * cos(phase) + .2 * j));
    c = mix(c, pearl, .44 * pow(s.u, 3.));
    if (near) {
        c = mix(gold, pearl, s.v) * (.046 + .176 * pow(s.v, 4.) + .49 * band(s.v - .985, .02));
    } else {
        c *= .048 * (.29 + .9 * s.v);
    }
    c *= 1. - smoothstep(1.93, 2.23, abs(x));
    return Sample(p, c, select(1.36, 1.58, near));
}

// ---------------------------------------------------------------- metamorphosis

fn skyline(s: Seed, t: f32) -> Sample {
    let dt = t - 84.;
    let i = s.id / 16384u;
    let row = i / 14u;
    let col = i % 14u;
    let lot = rand1(i + 33841u);
    let f = rand1(i + 4326u);
    let g = rand1(i + 54577u);
    var x = (f32(col) - 6.5) * .553 + .075 * (lot - .5);
    x += sign(x) * .217;
    var z = 1.54 - .74 * f32(row) + .08 * (f - .5);
    var height = .68 + 1.16 * pow(f, 2.) + .28 * lot;
    height *= 1. - .62 * smoothstep(-.51, 1.48, z);
    if (i == 7u + 14u * 4u || i == 5u + 14u * 4u || i == 8u + 14u * 5u) { height = 2.06 + .397 * f; }
    let w = .119 + .101 * g;
    var p: vec3f;
    var c: vec3f;
    var size = 2.08;
    if (s.k < .82) {
        var y = s.u;
        let edge = s.k < .224;
        let mast = s.k > .792;
        let wall = select(-1., 1., s.a > .5);
        let lateral = select((floor(s.v * 13.) / 12. - .5) * 1.87, select(-1., 1., s.w > .5), edge);
        if (!edge) { y = floor(y * height * 36.) / (height * 36.); }
        var setback = select(select(1., .85, y > .84), .621, y > .955);
        if (lot > .47) { setback = select(1., .88, y > .94); }
        var off = vec2f(lateral, wall) * w * setback;
        if (s.b > .48) { off = off.yx; }
        if (mast) { off *= .039; y = 1. + s.u * .158; }
        p = vec3f(x + off.x, y * height - .973, z + off.y);
        let lit = rand1(i * 7431u + u32(y * height * 36.) * 32u + u32(s.v * 13.));
        c = mix(blue, ice, .24 + .76 * lot);
        if (f > .65) { c = mix(ice, honey, .79); }
        if (g > .842) { c = vec3f(1., .076, .042); }
        if (!edge && !mast) { c *= .008 + .8 * smoothstep(.54, .94, lit); }
        if (edge) { c *= .139 + .266 * g; }
        if (mast) { c = select(ice * .087, rose * 2.1, s.u > .948); }
        if (s.k > .682 && !mast) {
            let floorY = floor(y * height * 11.) / (height * 11.);
            p.y = floorY * height - .973;
            c = mix(ice, gold, g) * .185;
        }
        if (s.k > .62 && s.k < .68) {
            p.y = height - .973;
            c = ice * .51;
        }
        c *= .34 + .66 * smoothstep(-.78, .37, p.y);
        if (z > -.5 && abs(x) < .57) { c *= .68; }
    } else if (s.k < .948) {
        let lane = floor(s.v * 14.);
        z = 2.92 - 12. * s.u;
        let line = lane - 6.5;
        x = line * .023 + .153 * sin(z * .91 + .4);
        let pulse = fract((z + dt * select(-2.35, 2.35, line > 0.)) * .57 + sin(lane * 126.));
        p = vec3f(x + .003 * s.b, -.423 + .081 * sin(z * .53) + .006 * s.h + .001 * line, z);
        c = select(ice, rose, line > 0.) * (.046 + .48 * pow(pulse, 6.));
        size = 1.96;
    } else {
        let lane = floor(s.j * 8.);
        let a = TAU * (s.v + dt * .051);
        let track = polar(a) * (1.947 + .023 * lane);
        p = vec3f(track.x, .053 + .003 * s.h + .51 * sin(a + .68), track.y - 1.21);
        c = mix(ice, honey, .78) * (.082 + 1.12 * pow(fract(a * 1.91 + lane * .19), 11.));
    }
    p.z += dt * .143;
    p = rotXZ(p, .15 * sin(.37 * dt));
    p.x -= .21 * sin(.61 * dt);
    p = rotYZ(p, -.032 - .009 * dt);
    p = rotXY(p, -.068 * sin(dt * .49));
    return Sample(p, c * mix(.145, 1., smoothstep(-5., .3, p.z)), size);
}

// A ridged domain-warped sphere. The normal follows the same displacement as the surface.
fn blobRadius(n: vec3f, t: f32) -> f32 {
    var v = n * 3.7 + vec3f(.33 * t, .69 * t, .56 * t);
    v += .61 * sin(v.zxy * 1.18 + t * .64);
    let a = dot(sin(v), cos(v.yzx));
    return .661 + .092 * a + .04 * sin(3.7 * a + t) + .018 * sin(6.8 * a - t);
}
fn chrome(n: vec3f, p: vec3f) -> vec3f {
    let v = normalize(vec3f(0., 0., 4.) - p);
    let r = reflect(-v, n);
    var c = blue * .028;
    c += mix(ice, pearl, .41) * (.13 * band(r.x + .4, .28) + .82 * band(r.x + .4, .051)) * smoothstep(-.76, .3, r.y);
    c += honey * band(r.y - .44 + .31 * r.x, .18) * .65;
    c += gold * band(r.y - .68 + .31 * r.x, .052) * 1.2;
    c += vec3f(.67, .86, 1.) * (.132 * band(r.z + .15, .33) + .91 * band(r.z + .15, .046)) * (1. - smoothstep(-.53, .41, r.y));
    c += honey * .43 * band(r.x - .51, .036);
    c += ice * .51 * band(dot(n, v), .18);
    return c * (.11 + .89 * smoothstep(-.22, .16, dot(n, v)));
}
fn mercury(s: Seed, t: f32) -> Sample {
    let time = (t - 99.) * .85;
    let d = sphere(s.u, s.v);
    var p: vec3f;
    var n: vec3f;
    var scale = 1.;
    if (s.k > .83) {
        let i = (s.id / 256u) % 74u;
        let j = rand1(5291u + i);
        var a = sphere(rand1(i + 7278u) + time * .061, rand1(i + 8004u));
        a = rotYZ(a, time * .25);
        let dist = .72 + .56 * sq(sin(j * TAU + .71 * time));
        p = a * dist * vec3f(1.34, .716, .911) + d * (.011 + .089 * pow(j, 3.));
        n = d;
        scale = .34;
    } else {
        let r = blobRadius(d, time);
        let e = .002;
        var g = vec3f(blobRadius(d + vec3f(e, 0., 0.), time), blobRadius(d + vec3f(0., e, 0.), time),
                      blobRadius(d + vec3f(0., 0., e), time));
        g = (g - r) / e;
        n = normalize(d - (g - d * dot(d, g)) / r);
        p = d * r;
        p.x *= 1.31;
    }
    return Sample(p, chrome(n, p) * scale, 1.89);
}

fn heartBody(u: f32, a: f32) -> vec3f {
    let d = polar(a);
    let w = .53 * pow(max(.00001, sin(PI * pow(u, .71))), .59);
    let x = w * d.x * (1. + .11 * sin(a * 3. + u * 6.)) - .067 + .32 * pow(u, 2.7);
    let y = .49 - 1.2 * u + .054 * d.x - .088 * band(d.x + .066, .36) * (1. - u);
    let z = w * d.y * .743 + .059 * sin(4. * u + 2. * d.x);
    return vec3f(x, y, z);
}
fn heart(s: Seed, t: f32, resonance: bool) -> Sample {
    let dt = t - 115.;
    let pulse = beat(t);
    var p: vec3f;
    var n: vec3f;
    var c: vec3f;
    let u = s.u;
    let a = TAU * s.v;
    var size = 1.78;
    if (s.k < .59) {
        p = heartBody(u, a);
        n = normalize(cross(heartBody(u + .001, a) - p, heartBody(u, a + .001) - p) + 1.e-9);
        if (dot(n, p - vec3f(.08, -.11, 0.)) < 0.) { n = -n; }
        let folds = sin(41. * a + 26. * u + 1.81 * sin(23. * u + a * 7.));
        p += n * (.003 * folds + .008 * n2(vec2f(u * 42., a * 5.)));
        let light = saturate(dot(n, vec3f(-.53, .673, .51)));
        let val = .109 + .22 * light + .27 * pow(light, 9.) + .031 * folds;
        c = mix(vec3f(.94, .028, .018), vec3f(1., .215, .063), light) * val;
        c += gold * .22 * pow(1. - abs(n.z), 3.);
        c *= .16 + .84 * smoothstep(-.15, .22, n.z);
    } else if (s.k < .807) {
        // Aorta, pulmonary artery, vena cava and branching vessels.
        var A: vec3f; var B: vec3f; var C: vec3f; var D: vec3f;
        var r: f32;
        if (s.k < .671) {
            A = vec3f(-.095, .241, .042); B = vec3f(-.218, .983, .028);
            C = vec3f(.438, .818, -.111); D = vec3f(.27, .227, -.104); r = .098;
        } else if (s.k < .721) {
            A = vec3f(-.039, .11, .26); B = vec3f(.015, .55, .34);
            C = vec3f(.235, .537, .04); D = vec3f(.488, .481, -.097); r = .074;
        } else if (s.k < .759) {
            A = vec3f(-.28, .153, .067); B = vec3f(-.435, .393, -.083);
            C = vec3f(-.32, .493, -.11); D = vec3f(-.425, .696, -.164); r = .079;
        } else {
            let v = floor(s.b * 3.) * .098;
            A = vec3f(-.069 + v, .646, -.035); B = vec3f(-.115 + v * 1.14, .77, -.03);
            C = vec3f(-.104 + v * 1.52, .82, -.06); D = vec3f(-.131 + v * 1.65, .86 - .39 * v, -.051); r = .025;
        }
        p = pipeAt(A, B, C, D, u, a, r * (1. + .096 * sin(9. * u) + .17 * pow(u, 12.)), &n);
        c = mix(rose, honey, .115 + .56 * pow(saturate(dot(n, vec3f(-.6, .6, .52))), 3.)) * .217;
        if (s.k > .671 && s.k < .759) { c = mix(c, blue * .4, .69); }
        c += gold * .23 * band(u - .985, .013);
        c *= .28 + .72 * smoothstep(-.11, .4, n.z);
    } else {
        let branch = floor(s.v * 26.);
        let f = rand1(u32(branch) + 431u);
        let isMain = branch < 5.;
        let q = select(.13 + .48 * f + .286 * u, u * .8 + .093, isMain);
        var angle = 1.19 + .71 * q + .142 * sin(8. * q);
        if (isMain) {
            angle += floor(branch * .61) * 1.89;
        } else {
            angle += select(-1., 1., s.v * 26. - branch > .5) * u * (.42 + f) + .042 * sin(12. * u + branch);
        }
        let thickness = select(.006, .014, isMain);
        p = heartBody(q, angle) + sphere(s.a, s.w) * thickness;
        p.z += .019;
        c = mix(rose, honey, .17 + .47 * s.b + .27 * band(fract(dt * .6667 - q) - .5, .097)) * select(.26, .15, isMain);
        size = 1.64;
    }
    p -= vec3f(.044, .052, 0.);
    p *= 1. + vec3f(.065, .042, .086) * pulse;
    p = rotXZ(p, .59 * sin(.36 * dt));
    p = rotXY(p, .128 + .048 * sin(dt));
    c *= .92 + .55 * pulse;
    if (resonance && s.j < .44) {
        let phase = fract((t - 120.) / 1.5 - .11 + floor(s.a * 2.) * .5);
        let angle = TAU * s.b;
        let ring = polar(angle) * (.26 + phase * 2.43 + .042 * sin(angle * 9. + t * 2.) + .22 * pow(s.u, 3.));
        p = vec3f(ring, (s.v - .5) * (.11 + .12 * phase) + .22 * sin(angle * 4. + t * 3.));
        p = rotYZ(p, .91 * sin(.51 * dt));
        p = rotXY(p, .27 * dt);
        c = mix(gold, rose, s.h) * (.37 + .66 * pow(s.w, 6.)) * sq(sin(PI * phase)) * (1. - s.u);
    }
    return Sample(p, c, size);
}

fn scene(index: i32, s: Seed, t: f32) -> Sample {
    switch index {
        case 1: { return galaxy(s, t); }
        case 2: { return iris(s, t); }
        case 3: { return ocean(s, t); }
        case 4: { return whale(s, t); }
        case 5: { return flight(s, t); }
        case 6: { return skyline(s, t); }
        case 7: { return mercury(s, t); }
        case 8: { return heart(s, t, false); }
        case 9: { return heart(s, t, true); }
        default: { return origin(s); }
    }
}

fn choreograph(s: Seed) -> Sample {
    let a = i32(P.stage.x);
    let b = i32(P.stage.y);
    let raw = P.stage.z;
    let t = P.stage.w;
    let src = scene(a, s, t);
    if (raw <= 0.) { return src; }
    let dst = scene(b, s, t);
    let m = smoothstep(0., 1., raw);
    if (a == 8) { return Sample(mix(src.p, dst.p, m), mix(src.c, dst.c, m), mix(src.size, dst.size, m)); }
    if (a == 0 || b == 0) {
        // A spiral launch and a hotter, imploding reprise of the same motif.
        var q = src;
        var w = 1. - raw;
        if (a == 0) { q = dst; w = raw; }
        let f = smoothstep(.21 * s.w, .77 + .22 * s.h, w);
        let turn = (1. - f) * select(-8.6, 5.9, a == 0);
        q.p = rotXZ(q.p, turn);
        q.p = rotXY(q.p, turn * (.8 + .19 * s.a));
        q.p = rotYZ(q.p, sin(PI * f) * .63);
        let stretch = sin(f * PI);
        q.p = q.p * f + sphere(s.u, s.v) * (.26 * stretch * s.j);
        q.c = mix(gold * .117, q.c, f) * min(1., f * f * 1.61);
        q.size *= smoothstep(.02, .22, f);
        if (s.h > f * 5.) { q.size = 0.; }
        return q;
    }
    // The midpoint is a moving bundle of luminous threads. Grains in a given
    // strand travel together, with each strand releasing at a different time.
    let lane = floor(s.v * 63.);
    let j = rand1(u32(lane) + 1302u);
    let l = rand1(u32(lane) + 822u);
    let phase = .5 + .33 * sin(2.74 * src.p.x + 1.54 * src.p.y + s.a) + .17 * sin(3.1 * src.p.z + s.b);
    let enter = smoothstep(.137 * phase, .44 + .131 * j, raw);
    let leave = smoothstep(.437 + .11 * l, .869 + .131 * phase, raw);
    var path: vec3f;
    var q = s.u * TAU + .53 * t;
    let radius = .494 + .681 * j;
    if (a == 1 || a == 6) {
        q += 1.91 * j + .6 * l;
        let circle = polar(q) * (radius + .091 * sin(q * 3. + t + 4. * l));
        path = vec3f(circle.x, circle.y * .724, .39 * sin(q * 2. + l * 6. + t));
        path = rotXY(path, .34 * sin(t * .92));
    } else if (a == 2 || a == 4 || a == 7) {
        let x = (s.u - .5) * 4.6;
        q = x * 2.32 + 1.56 * t + 1.8 * j;
        path = vec3f(x, .39 * sin(q) + .53 * (l - .5), .66 * cos(q) + .61 * (j - .51));
        path.y += .177 * sin(path.x * 1.6 + t * 1.7);
        path = rotXY(path, select(-.21, .301, a == 4));
    } else {
        q += 3. * s.u + .78 * l + .81 * j;
        path = vec3f(radius * cos(q), 1.72 * (s.u - .5), radius * sin(q));
        path = rotXY(path, .48 * sin(t * 1.68));
    }
    let curl = sin(path.yzx * 3. + t * .63) - cos(path.zxy * 3. + t * .49);
    path += .097 * curl + sphere(s.h, s.k) * (.024 + .274 * pow(s.w, 5.));
    let p = mix(mix(src.p, path, enter), dst.p, leave);
    let threadColor = mix(ice, gold, smoothstep(.28, .68, j)) * (.04 + .2 * pow(s.b, 4.));
    let c = mix(mix(src.c, threadColor, enter), dst.c, leave);
    return Sample(p, c, mix(src.size, dst.size, m));
}

// ---------------------------------------------------------------- render

@compute @workgroup_size(256)
fn evolve(@builtin(global_invocation_id) gid: vec3u) {
    let id = gid.x;
    if (id >= COUNT) { return; }
    let s = seedFor(id);
    let t = P.stage.w;
    let life = smoothstep(.85, 5.6, min(t, 150. - t) * .88);
    var q: Sample;
    if (id % 43u == 1u) {
        // Nearby dust and distant stars share the camera and interaction field.
        q.p = sphere(s.u, s.v) * (1.4 + 3.3 * s.w);
        q.p = rotXZ(q.p, .016 * t);
        q.p = rotXY(q.p, .026 * t);
        q.c = mix(ice, honey, s.j) * (.025 + 2.36 * pow(s.h, 13.)) * life;
        q.c *= .73 + .27 * sin(s.a * 16. + t * (.6 + s.w));
        q.size = 1.33 + 2.3 * pow(s.h, 5.);
    } else {
        q = choreograph(s);
    }
    var p = q.p;
    p = rotXZ(p, P.view.x);
    p = rotYZ(p, P.view.y);
    let focal = 4.08 * P.view.z * min(1., P.screen.z / 1.55);
    if (P.hand.w > 0.) {
        var v: Spring;
        if (P.hand.w > 1.5) {
            v.offset = vec4f(0.);
            v.velocity = vec4f(0.);
        } else {
            v = springs[id];
        }
        let dt = P.view.w;
        let d = p.xy + v.offset.xy - P.hand.xy * (4. - p.z - v.offset.z) / focal;
        let force = P.hand.z * exp(-dot(d, d) * 11.);
        let acceleration = vec3f(d + vec2f(-d.y, d.x) * .61, s.k - .43) * force * 97.;
        v.velocity = vec4f((v.velocity.xyz + (acceleration - 12. * v.offset.xyz) * dt) * exp(-3.11 * dt), 0.);
        v.offset = vec4f(v.offset.xyz + v.velocity.xyz * dt, 0.);
        springs[id] = v;
        p += v.offset.xyz;
        q.c += abs(force) * honey * .48;
    }
    let d = 4. - p.z;
    var clip = p.xy * focal / max(d, .075);
    clip.x /= P.screen.z;
    let bokeh = saturate((1.51 - d) * .83);
    let diameter = q.size * clamp(4. / max(d, .43), .64, 2.15) * (1. + 3.3 * bokeh);
    var size = max(1.18, diameter * P.screen.w);
    let energy = sq(diameter * P.screen.w / size);
    let sparkle = .71 + .48 * s.w + 2.49 * pow(s.b, 27.);
    q.c *= energy * sparkle / (1. + 32. * bokeh * bokeh);
    if (d < .19 || abs(clip.x) > 1.07 || abs(clip.y) > 1.07 || q.size < .1 || max(q.c.r, max(q.c.g, q.c.b)) < .001) {
        clip = vec2f(-3.);
        size = 0.;
    }
    grains[id].positionSize = vec4f(clip, clamp(d * .045, .001, .999), size);
    grains[id].light = vec4f(q.c, 1.);
}

// Metal draws each grain as a point sprite. WebGPU points are one pixel, so
// each grain is an instanced quad of the same pixel size.
struct ParticleVarying {
    @builtin(position) position: vec4f,
    @location(0) light: vec3f,
    @location(1) coord: vec2f,
}
@vertex
fn grainVertex(@builtin(vertex_index) vid: u32, @builtin(instance_index) iid: u32) -> ParticleVarying {
    let g = grainsIn[iid];
    var out: ParticleVarying;
    let corner = vec2f(f32(vid & 1u) * 2. - 1., f32((vid >> 1u) & 1u) * 2. - 1.);
    let size = g.positionSize.w;
    if (size <= 0.) {
        out.position = vec4f(-3., -3., 0., 1.);
        out.light = vec3f(0.);
        out.coord = vec2f(0.);
        return out;
    }
    out.position = vec4f(g.positionSize.xy + corner * size / P.screen.xy, g.positionSize.z, 1.);
    out.light = g.light.rgb;
    out.coord = corner;
    return out;
}
@fragment
fn grainFragment(in: ParticleVarying) -> @location(0) vec4f {
    let f = saturate(1. - dot(in.coord, in.coord));
    return vec4f(in.light * (f * f), f * f);
}

struct Canvas {
    @builtin(position) position: vec4f,
    @location(0) uv: vec2f,
}
@vertex
fn fullscreen(@builtin(vertex_index) vid: u32) -> Canvas {
    let uv = vec2f(f32((vid << 1u) & 2u), f32(vid & 2u));
    return Canvas(vec4f(uv * vec2f(2., -2.) + vec2f(-1., 1.), 0., 1.), uv);
}

@fragment
fn down(in: Canvas) -> @location(0) vec4f {
    let uv = in.uv;
    let halfStep = .71 / vec2f(textureDimensions(tex0));
    let diag = halfStep * vec2f(-1., 1.);
    var res = 4. * textureSample(tex0, linearTap, uv);
    res += textureSample(tex0, linearTap, uv - halfStep) + textureSample(tex0, linearTap, uv + halfStep);
    res += textureSample(tex0, linearTap, uv - diag) + textureSample(tex0, linearTap, uv + diag);
    return res * .125;
}
@fragment
fn up(in: Canvas) -> @location(0) vec4f {
    let uv = in.uv;
    let d = .73 / vec2f(textureDimensions(tex0));
    let x = vec2f(d.x, 0.);
    let y = vec2f(0., d.y);
    var c = textureSample(tex0, linearTap, uv + x) + textureSample(tex0, linearTap, uv - x);
    c += textureSample(tex0, linearTap, uv + y) + textureSample(tex0, linearTap, uv - y);
    return c * .217;
}

fn weight(i: i32) -> f32 {
    let w = ease(P.stage.z);
    return select(0., 1. - w, i32(P.stage.x) == i) + select(0., w, i32(P.stage.y) == i);
}
@fragment
fn sky(in: Canvas) -> @location(0) vec4f {
    let p = (in.uv * 2. - 1.) * vec2f(P.screen.z, -1.);
    let t = P.stage.w;
    let w3 = weight(3);
    let w4 = weight(4);
    let w5 = weight(5);
    let w6 = weight(6);
    let domain = rot(p, .27) + P.view.xy * vec2f(-.76, .76);
    let q = domain * 1.7 + vec2f(.037 * t, .021 * t);
    let fog = fbm(q + 1.36 * fbm(q + 3.7));
    let a = pow(saturate(fog), 3.);
    var c = mix(vec3f(.009, .047, .114), vec3f(.022, .041, .172), fog) * a;
    c += vec3f(.18, .034, .011) * pow(fog, 4.) * (1. - smoothstep(-.8, .4, domain.x));
    let horizon = band(p.y - .17, .46);
    let rays = fbm(vec2f(5. * domain.x / (1.7 - .6 * domain.y) + .15 * t, domain.y * .62 - .174 * t));
    c += (w3 + .179 * w6) * horizon * (vec3f(.015, .056, .145) * (.36 + fog) + gold * .07 * band(p.x - .55, .77));
    c += w3 * gold * .51 * band(length(p - vec2f(.495, .45)), .253);
    c += w4 * vec3f(.014, .21, .34) * pow(rays, 2.) * pow(.69 + .54 * domain.y, 2.);
    c += w5 * mix(vec3f(.053, .105, .34), gold, (1. - smoothstep(-.26, .94, p.y))) * (.038 + sq(fog) * .277);
    c += (weight(8) + weight(9)) * rose * .041 * band(length(p), .691);
    c *= smoothstep(.53, 4., min(t, 150. - t));
    return vec4f(c, 1.);
}
fn diffraction(p: vec2f, r: f32) -> vec3f {
    let l = length(p);
    let glow = .0034 / (l + .004) + .082 * band(l, .136);
    var flare = band(p.y, .0023) * (.075 + .61 * band(p.x, .34)) * band(p.x, 1.22);
    flare += band(p.x, .00154) * .49 * band(p.y, .111);
    return honey * (glow + flare + 11. * band(l, r)) + rose * .042 * band(l, .29);
}
// tex0: particles (HDR), tex1: bloom, tex2: atmosphere
@fragment
fn finish(in: Canvas) -> @location(0) vec4f {
    let uv = in.uv;
    let p = (uv * 2. - 1.) * vec2f(P.screen.z, -1.);
    let d = (uv - .5) * .0011 * dot(p, p);
    var c = textureSample(tex0, linearTap, uv).rgb;
    let fringeR = textureSample(tex0, linearTap, uv + d).r;
    let fringeB = textureSample(tex0, linearTap, uv - d).b;
    c.r = mix(c.r, fringeR, .23);
    c.b = mix(c.b, fringeB, .23);
    let bloom = textureSample(tex1, linearTap, uv).rgb;
    c = c * 1.28 + bloom * .296 + textureSample(tex2, linearTap, uv).rgb;
    let t = P.stage.w;
    let seed = weight(0);
    c += seed * diffraction(p, .007 + .002 * cos(t * TAU)) * 1.74;
    c += weight(1) * diffraction(rot(p, -.003), .032) * .84;
    c *= 1. - .68 * smoothstep(.46, 1.51, length((uv - .5) * vec2f(2.27, 2.)));
    c += vec3f(.00073, .00113, .00264);
    // Soft highlight rolloff with a shared film shoulder to preserve saturated lights.
    c = 1. - exp(-c * 1.05);
    c = mix(c, saturate(c * 1.28 - .008), .41);
    c = pow(saturate(c), vec3f(.48));
    let grain = fract(52.982 * fract(dot(in.position.xy + floor(t * 24.), vec2f(.06711056, .00583715))));
    c += (grain - .5) * .019;
    return vec4f(saturate(c), 1.);
}
