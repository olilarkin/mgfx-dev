// Orthographic studio camera. The compute pass supplies a density volume and
// the nearest and furthest occupied grid nodes around each camera ray.
@group(0) @binding(9) var<storage, read> tracers: array<Particle>;

@vertex
fn fullscreen(@builtin(vertex_index) id: u32) -> @builtin(position) vec4f {
    return vec4f(f32((id << 1u) & 2u) * 2.0 - 1.0, f32(id & 2u) * 2.0 - 1.0, 0, 1);
}

fn sq(x: f32) -> f32 { return x * x; }

fn noise(p: vec2f) -> f32 {
    let i = vec2i(floor(p));
    let f = smoothstep(vec2f(0), vec2f(1), fract(p));
    let n = u32(i.x) + u32(i.y) * 7919u;
    return mix(mix(hash(n), hash(n + 1u), f.x), mix(hash(n + 7919u), hash(n + 7920u), f.x), f.y);
}

// Cubic reconstruction with eight trilinear taps. Use it near the interface
// only, to avoid showing individual cells in the reflected strip lights.
fn density(p: vec3f) -> f32 {
    let q = p + origin;
    let f = fract(q);
    let a = (1.0 - f) * (1.0 - f) * (1.0 - f) / 6.0;
    let b = (4.0 - 6.0 * f * f + 3.0 * f * f * f) / 6.0;
    let d = f * f * f / 6.0;
    let c = 1.0 - a - b - d;
    let w = a + b;
    let lo = floor(q) + 0.5 - a / w;
    let hi = floor(q) + 1.5 + d / (c + d);
    return mix(
        mix(mix(sampleField(hi), sampleField(vec3f(lo.x, hi.yz)), w.x),
            mix(sampleField(vec3f(hi.x, lo.y, hi.z)), sampleField(vec3f(lo.xy, hi.z)), w.x), w.y),
        mix(mix(sampleField(vec3f(hi.xy, lo.z)), sampleField(vec3f(lo.x, hi.y, lo.z)), w.x),
            mix(sampleField(vec3f(hi.x, lo.yz)), sampleField(lo), w.x), w.y), w.z);
}

fn normal(p: vec3f) -> vec3f {
    let h = vec3f(0.52, 0, 0);
    let g = vec3f(density(p - h.xyz) - density(p + h.xyz),
                  density(p - h.yxz) - density(p + h.yxz),
                  density(p - h.yzx) - density(p + h.yzx));
    return normalize(g + 0.00001 * eye);
}

fn trace(s: vec2f, ro: vec3f) -> f32 {
    let extent = rayBounds(s);
    let end = max(93.0 - f32(extent.y), -ro.y / eye.y);
    let iso = 0.267;
    var t = f32(extent.x) - 93.0;
    for (var i = 0; i < 105 && t >= end; i++) {
        let p = ro + eye * t;
        if (sampleField(p + origin + 0.5) > 0.12 && density(p) >= iso) {
            var near = t + 1.0;
            var far = t;
            for (var j = 0; j < 6; j++) {
                let mid = 0.5 * (near + far);
                if (density(ro + eye * mid) > iso) { far = mid; } else { near = mid; }
            }
            return (near + far) * 0.5;
        }
        if (t <= end) { break; }
        t = max(end, t - 1.0);
    }
    return -1000.0;
}

const gold = vec3f(1.0, 0.61, 0.095);
const lamp = vec3f(1.0, 0.94, 0.76);

// Rectangular studio lights, expressed in reflection space.
fn panel(d: vec3f, axis: vec3f, width: f32, height: f32, blur: f32) -> f32 {
    let right = normalize(vec3f(axis.z, 0.0, -axis.x));
    let x = abs(dot(right, d));
    let y = abs(dot(cross(axis, right), d));
    return smoothstep(0.0, 0.25, dot(d, axis)) *
           (1.0 - smoothstep(width, width + blur, x)) *
           (1.0 - smoothstep(height, height + blur, y));
}

fn lights(d: vec3f, blur: f32) -> vec3f {
    let key = panel(d, normalize(vec3f(-1, 0.23, 0.45)), 0.079, 0.67, blur);
    let stripe = panel(d, normalize(vec3f(-1, 0.21, 0.76)), 0.013, 0.61, blur);
    let fill = panel(d, normalize(vec3f(1, 0.18, -0.35)), 0.041, 0.64, blur);
    let top = panel(d, normalize(vec3f(-0.24, 1, -0.68)), 0.54, 0.065, blur);
    let rim = panel(d, normalize(vec3f(-0.3, 0.13, -1)), 0.59, 0.035, blur);
    return lamp * (key + 0.55 * stripe + top + 0.73 * fill) + gold * rim * 0.63;
}

fn honey(p: vec3f, n: vec3f) -> vec3f {
    let reflected = reflect(-eye, n);
    let ray = refract(-eye, n, 1.0 / 1.49);
    let facing = clamp(dot(eye, n), 0.0, 1.0);
    let fresnel = pow(1.0 - facing, 4.0);
    // Integrate optical depth along the refracted ray. Where it leaves the
    // honey, a second refraction focuses the backlight into amber bands.
    var q = p + ray * 0.65;
    for (var i = 0; i < 24; i++) {
        if (q.y <= 0.0 || sampleField(q + origin + 0.5) < 0.252) { break; }
        q += ray;
    }
    let sun = normalize(vec3f(-0.49, 0.23, -1));
    var exitRay = reflect(ray, vec3f(0, 1, 0));
    if (q.y > 0.0) {
        let a = sampleField(q + origin + 0.5);
        let b = sampleField(q - ray + origin + 0.5);
        q -= ray * clamp((0.252 - a) / max(0.0001, b - a), 0.0, 1.0);
        exitRay = refract(ray, -normal(q), 1.49);
    } else {
        q -= ray * (q.y / ray.y);
    }
    let path = length(p - q);
    let trans = exp(-vec3f(0.046, 0.129, 0.43) * path);
    let caustic = pow(max(0.0, dot(exitRay, sun)), 10.0);
    let glint = pow(max(0.0, dot(exitRay, normalize(vec3f(0.8, -0.3, -1)))), 24.0);
    let glow = exp(-sq((exitRay.x - 0.16) / 0.28)) * smoothstep(-0.96, -0.58, exitRay.y);
    var col = vec3f(0.125, 0.03, 0.006) + trans * vec3f(1, 0.80, 0.16) *
              (0.20 + caustic * 1.15 + glint + 0.54 * glow * smoothstep(0.05, 0.38, -exitRay.y));
    // The far side of the pool catches the window light. The near side
    // reflects the dark tabletop and a low strip of warm light.
    let bounce = exp(-sq((reflected.y - 0.19) * 6.7)) *
                 smoothstep(0.4, 1.0, dot(reflected, sun));
    col += gold * (0.37 * bounce + 0.12 * smoothstep(-0.7, 0.35, n.y));
    col += gold * 0.56 * exp(-sq((facing - 0.44) * 7.0)) * trans;
    col += vec3f(1, 0.52, 0.035) * 0.29 * exp(-sq((p.y - 1.05) / 0.65));
    col *= 0.4 + 0.6 * smoothstep(0.0, 0.87, p.y);
    col = mix(col, vec3f(0.12, 0.047, 0.02), fresnel);
    col += lights(reflected, 0.039) * (0.75 + 0.48 * fresnel);
    col += lights(reflected, 0.2) * 0.13;
    return col;
}

// Air inclusions move with the simulation, providing a scale cue in the stream.
fn bubbles(s: vec2f, p: vec3f, color: vec3f) -> vec3f {
    var col = color;
    for (var i = 0u; i < 4u; i++) {
        let delta = vec2f(f32(i % 2u), f32(i / 2u)) * 2.0 - 1.0;
        let bubble = ranges[tile(s + delta)].z;
        if (bubble == 0u) { continue; }
        let id = bubble & 65535u;
        let particle = tracers[id];
        let d = p - (particle.pos - particle.vel);
        let depth = dot(d, eye);
        let r = 0.075 + 0.18 * pow(hash(id), 4.0);
        let q = vec2f(d.x, dot(d, up)) / r;
        let dist = length(q);
        let aa = 0.65 * frame.span / (frame.screen.y * r);
        let opacity = (1.0 - smoothstep(1.0 - aa, 1.0 + aa, dist)) *
                      exp(-0.21 * abs(depth)) * smoothstep(-0.15, 0.36, depth);
        let spec = exp(-sq(length(q - vec2f(-0.38, 0.45)) * 2.6));
        let rim = smoothstep(0.37, 0.88, dist);
        let tint = mix(col, vec3f(0.16, 0.04, 0.004), 0.65 * rim);
        let shine = lamp * (spec * 1.6 + max(-q.y, 0.0) * 0.8);
        col = mix(col, tint + shine, opacity);
    }
    return col;
}

// A turned wooden dipper, with rounded ribs and a coat of honey caught
// in the grooves. Local x follows the handle.
const axis = normalize(vec3f(0.85, 0.39, -0.36));
const across = normalize(cross(axis, vec3f(0, 1, 0)));
const vertical = cross(across, axis);

fn local(p: vec3f) -> vec3f {
    let d = p - vec3f(5.5, 12.2, -2.0);
    return vec3f(dot(d, axis), dot(d, vertical), dot(d, across));
}

fn smoothMin(a: f32, b: f32, k: f32) -> f32 {
    return min(a, b) - sq(max(k - abs(a - b), 0.0)) * 0.25 / k;
}

fn rib(q: vec2f, i: f32) -> f32 {
    let radius = 11.9 - i * i * 0.61;
    return length(vec2f(q.x - 5.6 * i, max(q.y - radius + 1.95, 0.0))) - 1.95;
}

fn dipper(p: vec3f) -> f32 {
    let q = local(p);
    let r = length(q.yz);
    let start = clamp(floor(q.x / 5.6), -2.0, 1.0);
    let profile = vec2f(q.x, r);
    let ribs = min(rib(profile, start), rib(profile, start + 1.0));
    let wet = 1.0 - smoothstep(-9.0, 4.0, q.y);
    let coat = length(vec2f(q.x - clamp(q.x, -6.7, 6.7), r)) - 8.15 - wet * 3.47;
    let head = smoothMin(ribs, coat, 1.25);
    let stick = length(vec2f(min(q.x - 11.0, 0.0), r)) - 2.25 - 0.012 * max(q.x, 0.0);
    let b = p - drip;
    let bulb = length((p - vec3f(0, 1.85, 0.6)) * vec3f(1, 0.84, 1)) - 4.1;
    let drop = length((b - vec3f(0, 0.36, 0)) * vec3f(1, 0.68, 1)) - 1.94;
    return smoothMin(smoothMin(head, stick, 0.8), min(bulb, drop), 3.5);
}

fn wood(p: vec3f) -> vec3f {
    let h = vec3f(0.04, 0, 0);
    let gradient = vec3f(dipper(p + h.xyz) - dipper(p - h.xyz),
                         dipper(p + h.yxz) - dipper(p - h.yxz),
                         dipper(p + h.yzx) - dipper(p - h.yzx));
    let n = tilt(normalize(gradient), frame.motion.w);
    let q = local(p);
    let r = length(q.yz);
    let stripe = noise(q.xy * vec2f(0.25, 3.0) + 0.55 * noise(q.xy * 0.34));
    let ring = sin(10.0 * length(q.yz + vec2f(4.3, -1.2)) + 1.5 * stripe + q.x * 0.7);
    let grain = 0.87 + 0.16 * stripe + 0.048 * ring + 0.11 * noise(q.xy * vec2f(1.4, 19));
    let light = max(0.0, dot(n, normalize(vec3f(-0.5, 0.8, 0.38))));
    let raw = vec3f(0.99, 0.68, 0.38) * grain * (0.46 + 0.54 * light);
    let wet = (1.0 - smoothstep(11.5, 14.5, q.x)) * (1.0 - smoothstep(-3.0, 9.0, q.y) * 0.84);
    let groove = smoothstep(1.6, 2.7, abs(q.x - 5.6 * clamp(round(q.x / 5.6), -2.0, 2.0))) *
                 smoothstep(-13.5, -9.5, q.x) * (1.0 - smoothstep(10.8, 13.4, q.x));
    let edge = 1.0 - clamp(dot(n, eye), 0.0, 1.0);
    let film = smoothstep(0.0, 7.0, -q.y);
    var syrup = mix(vec3f(0.38, 0.113, 0.012), vec3f(1, 0.6, 0.08), light) *
                (1.0 - 0.6 * groove) + gold * 0.15 * smoothstep(9.5, 12.0, r);
    let flare = exp(-sq((edge - 0.51) / 0.22));
    syrup += film * gold * (0.16 + 0.61 * flare);
    syrup *= 1.0 - 0.65 * pow(edge, 3.0);
    var col = mix(raw, syrup, wet);
    col += lights(reflect(-eye, n), 0.066) * wet * 0.83;
    col += lights(reflect(-eye, n), 0.21) * 0.14;
    return col;
}

fn background(s: vec2f) -> vec3f {
    let glow = exp(-sq((s.x + 33.0) / 43.0) - sq((s.y - 19.0) / 27.0));
    var col = vec3f(0.078, 0.033, 0.016) + vec3f(0.47, 0.23, 0.052) * glow;
    for (var i = 0u; i < 3u; i++) {
        let cell = (s + vec2f(f32(i) * 23.0, 0.0)) / (22.0 + 11.0 * f32(i));
        let id = vec2i(floor(cell));
        let seed = u32(id.x) + u32(id.y) * 1579u + i * 471u;
        let off = vec2f(hash(seed), hash(seed + 1u)) * 0.48 + 0.26;
        let d = length(fract(cell) - off);
        let radius = 0.045 + hash(seed + 7u) * 0.13;
        col += gold * (1.0 - smoothstep(radius - 0.05, radius + 0.04, d)) *
               pow(hash(seed + 5u), 3.0) * (0.22 + 0.42 * glow);
    }
    let ground = vec2f(s.x, -s.y / eye.y);
    let stripe = exp(-sq((s.x + 18.0) / 32.0));
    let shadow = smoothstep(24.0, 40.0, length(ground));
    let grain = noise(ground * vec2f(0.18, 1.73)) + 0.5 * noise(ground * vec2f(2.7, 8.9));
    let floorColor = vec3f(0.063, 0.034, 0.026) + vec3f(0.42, 0.205, 0.075) *
                     (stripe + 0.13) * (0.8 + 0.23 * grain) * exp(-sq((s.y - 9.0) / 17.0));
    var table = floorColor * (0.38 + 0.62 * shadow);
    if (abs(ground.x) < 56.0 && abs(ground.y) < 66.0) {
        // A rough, grazing reflection of the volume and a contact shadow.
        let base = vec3f(ground.x, 0, ground.y) + origin + 0.5;
        let contact = sampleField(base);
        var reflected = 0.0;
        for (var i = 1; i <= 9; i++) {
            let d = f32(i) * 2.0;
            let tap = base + vec3f(0, eye.y, -eye.z) * d;
            reflected += sampleField(tap) * exp(-0.11 * d);
        }
        table += vec3f(0.21, 0.081, 0.007) * reflected * (0.45 + grain);
        table *= 1.0 - 0.86 * smoothstep(0.054, 0.27, contact);
    }
    return mix(table, col, smoothstep(5.0, 25.0, s.y));
}

@fragment
fn shade(@builtin(position) coord: vec4f) -> @location(0) vec4f {
    let s = (coord.xy - frame.screen * 0.5) * vec2f(1, -1) * (frame.span / frame.screen.y) +
            vec2f(0, 27);
    let ro = vec3f(s.x, 0, 0) + up * s.y;
    let front = trace(s, ro);
    var col = background(s);

    let start = tilt(ro - frame.nozzle, -frame.motion.w);
    let dir = tilt(eye, -frame.motion.w);
    var t = 64.0;
    var hit = false;
    for (var i = 0; i < 55 && t > max(front, -64.0); i++) {
        let dist = dipper(start + dir * t);
        if (dist < 0.012) {
            hit = true;
            break;
        }
        t -= dist * 0.86;
    }
    if (hit) {
        col = wood(start + dir * t);
    } else if (front > -100.0) {
        let p = ro + eye * front;
        col = bubbles(s, p, honey(p, normal(p)));
    }
    // Keep a soft shoulder on the highlights, especially the reflected sun.
    let excess = max(col - 0.82, vec3f(0));
    col = min(col, vec3f(0.82)) + 0.18 * (1.0 - exp(-excess / 0.18));
    let vignette = dot((s - vec2f(0, 27)) / 105.0, (s - vec2f(0, 27)) / 105.0);
    col *= 1.0 - min(0.65, 0.5 * vignette);
    col += (hash(u32(coord.x) + u32(coord.y) * 12347u) - 0.5) * 0.014;
    return vec4f(col, 1);
}
