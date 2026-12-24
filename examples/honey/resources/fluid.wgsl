// World units are grid cells. Velocities are in cells per 1/120 s tick.
// The table is at y = 0, with two ghost layers below it for the transfer stencil.
const size = vec3u(112, 64, 88);
const origin = vec3f(56, 3, 44);
const restMass = 5.0;
const fixedPoint = 65536.0;
const eye = vec3f(0, 0.34202014, 0.93969262);
const up = vec3f(0, eye.z, -eye.y);
const drip = vec3f(11.8, 1.5, -3.8);

struct Params {
    nozzle: vec3f,
    time: f32,
    screen: vec2f,
    span: f32,
    viscosity: f32,
    first: u32,
    count: u32,
    reset: u32,
    surface: u32,
    motion: vec4f, // dipper velocity and tilt
    stir: vec4f,   // projected cursor position, enabled flag, padding
}

struct Particle {
    pos: vec3f,
    vel: vec3f,
}

struct Deposit {
    x: atomic<i32>,
    y: atomic<i32>,
    z: atomic<i32>,
    mass: atomic<i32>,
}

struct Bounds {
    front: atomic<u32>,
    back: atomic<u32>,
    bubble: atomic<u32>,
    pad: u32,
}

@group(0) @binding(0) var<uniform> frame: Params;
@group(0) @binding(1) var<storage, read_write> particles: array<Particle>;
@group(0) @binding(2) var<storage, read_write> deposits: array<Deposit>;
@group(0) @binding(3) var<storage, read_write> grid: array<vec4f>;
@group(0) @binding(4) var<storage, read_write> bounds: array<Bounds>;
@group(0) @binding(5) var densityOut: texture_storage_3d<rgba8unorm, write>;

@group(0) @binding(6) var volume: texture_3d<f32>;
@group(0) @binding(7) var linearSampler: sampler;
// The same buffer as bounds, read after the atomic updates have finished.
@group(0) @binding(8) var<storage, read> ranges: array<vec4u>;

fn sampleField(p: vec3f) -> f32 {
    return textureSampleLevel(volume, linearSampler, p / vec3f(size), 0).r;
}

fn hash(n: u32) -> f32 {
    var a = n * 747796405u + 2891336453u;
    a = ((a >> ((a >> 28u) + 4u)) ^ a) * 277803737u;
    return f32((a >> 22u) ^ a) * (1.0 / 4294967296.0);
}

fn polar(angle: f32) -> vec2f {
    return vec2f(cos(angle), sin(angle));
}

fn tilt(p: vec3f, angle: f32) -> vec3f {
    let c = polar(angle);
    return vec3f(c * p.x + vec2f(-c.y, c.x) * p.y, p.z);
}

// Start mid-pour. Distribute the particles throughout two shallow domes and a
// tapering jet. They participate in the same solve as new honey from tick one.
fn initial(id: u32) -> Particle {
    let angle = hash(id) * 6.2831853;
    let r = hash(id + 70000u);
    let h = hash(id + 140000u);
    if (id >= 61200u) {
        let d = 32.0 * h;
        let speed = sqrt(0.068 + 0.006 * d);
        let bend = vec2f(0.19, 0.09) * d * d / 32.0;
        let xz = polar(angle) * sqrt(3.35 * r / speed) - bend;
        let velocity = vec3f(-0.002 * d, -speed, -0.001 * d);
        return Particle(frame.nozzle + vec3f(xz.x, -d, xz.y), velocity);
    }
    let mound = id >= 52000u;
    let height = pow(h, 1.0 / 3.0);
    let radius = select(31.0 + 1.5 * sin(3.0 * angle) + 1.1 * cos(5.0 * angle), 12.0, mound);
    let xz = polar(angle) * radius * sqrt(1.0 - height * height);
    let y = r * height * select(5.4, 6.0, mound);
    let offset = select(vec3f(0), vec3f(-5, 5, -2), mound);
    return Particle(offset + vec3f(xz.x, y + 0.15, xz.y), vec3f(0));
}

// Quadratic B-spline weights for the three nearest nodes along each axis.
fn weights(f: vec3f) -> array<vec3f, 3> {
    let a = 1.5 - f;
    let b = f - 1.0;
    let c = f - 0.5;
    return array<vec3f, 3>(0.5 * a * a, 0.75 - b * b, 0.5 * c * c);
}

fn index(p: vec3u) -> u32 {
    return p.x + size.x * (p.y + size.y * p.z);
}

@compute @workgroup_size(128)
fn scatter(@builtin(global_invocation_id) gid: vec3u) {
    let id = gid.x;
    let n = (id - frame.first) % arrayLength(&particles);
    var p = particles[id];
    if (frame.reset != 0u) {
        p = initial(id);
    } else if (n < frame.count) {
        // Recycle the oldest slice. The golden angle distributes a small number
        // of new samples evenly over the opening, even when the flow changes.
        // A smaller bead periodically lets go from the next groove.
        let phase = fract((frame.time + 3.0) / 4.8);
        let bead = 21.0 * smoothstep(0.0, 0.026, phase) * (1.0 - smoothstep(0.043, 0.083, phase));
        let side = n < u32(bead);
        let slice = select(n - u32(bead), n, side);
        let angle = 2.3999632 * f32(n) + frame.time * 214.0;
        let xz = polar(angle) * sqrt((f32(slice) + 0.5) * 0.245);
        let offset = select(vec3f(0), tilt(drip, frame.motion.w), side);
        let pos = frame.nozzle + vec3f(xz.x, 0, xz.y) + offset;
        p = Particle(pos, vec3f(0, -0.26, 0) + frame.motion.xyz);
    }
    particles[id] = p;
    // One trapped bubble per 97 particles. Keep the frontmost one in each
    // projected tile, with its depth in the high bits and its id in the low 16.
    if (frame.surface != 0u && id % 97u == 0u) {
        let j = tile(vec2f(p.pos.x, dot(p.pos, up)));
        let depth = u32((96.0 + dot(p.pos, eye)) * 256.0);
        atomicMax(&bounds[j].bubble, (depth << 16u) | id);
    }

    let pos = p.pos + origin;
    let base = vec3u(pos - 0.5);
    let w = weights(pos - vec3f(base));
    for (var z = 0u; z < 3u; z++) {
        for (var y = 0u; y < 3u; y++) {
            for (var x = 0u; x < 3u; x++) {
                let i = index(base + vec3u(x, y, z));
                let mass = w[x].x * w[y].y * w[z].z * fixedPoint;
                let q = vec4i(round(vec4f(p.vel, 1) * mass));
                atomicAdd(&deposits[i].x, q.x);
                atomicAdd(&deposits[i].y, q.y);
                atomicAdd(&deposits[i].z, q.z);
                atomicAdd(&deposits[i].mass, q.w);
            }
        }
    }
}

// Project occupied nodes to two-cell tiles to bound the fragment shader's march.
fn tile(s: vec2f) -> u32 {
    let xy = vec2u(clamp(floor(s * 0.5) + vec2f(32, 12), vec2f(0), vec2f(63, 47)));
    return xy.x + 64u * xy.y;
}

fn rayBounds(s: vec2f) -> vec2u {
    return max(max(ranges[tile(s + vec2f(1, 1))].xy, ranges[tile(s + vec2f(1, -1))].xy),
               max(ranges[tile(s + vec2f(-1, 1))].xy, ranges[tile(s - vec2f(1, 1))].xy));
}

@compute @workgroup_size(128)
fn solve(@builtin(global_invocation_id) gid: vec3u) {
    let i = gid.x;
    let xyz = vec3u(i % size.x, (i / size.x) % size.y, i / (size.x * size.y));
    let pos = vec3f(xyz) - origin;
    let mass = f32(atomicLoad(&deposits[i].mass));
    let rho = mass / (fixedPoint * restMass);
    if (frame.surface != 0u) {
        textureStore(densityOut, xyz, vec4f(rho * 0.65, 0, 0, 1));
        if (rho > 0.04) {
            let j = tile(vec2f(pos.x, dot(pos, up)));
            let depth = dot(pos, eye);
            atomicMax(&bounds[j].front, u32(96.0 + depth));
            atomicMax(&bounds[j].back, u32(96.0 - depth));
        }
    }
    if (mass == 0.0) {
        grid[i] = vec4f(0);
        return;
    }
    let v = vec3f(f32(atomicLoad(&deposits[i].x)), f32(atomicLoad(&deposits[i].y)),
                  f32(atomicLoad(&deposits[i].z))) / mass;
    // Weakly compressible liquid. A small negative pressure just inside
    // the free surface supplies cohesion without pulling on empty cells.
    let pressure = clamp(0.23 * (rho - 1.0), -0.010, 0.29) * smoothstep(0.08, 0.64, rho);
    grid[i] = vec4f(v, pressure);
}

@compute @workgroup_size(128)
fn advect(@builtin(global_invocation_id) gid: vec3u) {
    let p = particles[gid.x];
    let pos = p.pos + origin;
    let base = vec3u(pos - 0.5);
    let f = pos - vec3f(base);
    let w = weights(f);
    var mean = vec3f(0);
    var gradient = vec3f(0);
    for (var z = 0u; z < 3u; z++) {
        for (var y = 0u; y < 3u; y++) {
            for (var x = 0u; x < 3u; x++) {
                let d = vec3u(x, y, z);
                let node = grid[index(base + d)] * (w[x].x * w[y].y * w[z].z);
                mean += node.xyz;
                gradient += node.w * (vec3f(d) - f);
            }
        }
    }
    // PIC velocity averaging diffuses momentum. The colder settings exchange
    // more momentum with neighbours and lose more speed against the table.
    let cold = 0.5 * (frame.viscosity - 1.0);
    var v = mix(p.vel, mean, mix(0.44, 1.0, sqrt(cold))) - 4.0 * gradient;
    v.y -= 0.003;
    v *= 1.0 - cold * cold * 0.01;
    // Honey still in contact with the moving tool follows its surface.
    if (frame.count > 0u && distance(p.pos, frame.nozzle) < 5.0) {
        let grip = smoothstep(-3.0, 0.0, p.pos.y - frame.nozzle.y);
        v = mix(v, frame.motion.xyz + vec3f(0, -0.26, 0), grip);
    }
    let slip = mix(0.86, 0.12, cold);
    let drag = mix(slip, 1.0, smoothstep(0.0, 2.0 + 6.0 * cold, p.pos.y));
    v = vec3f(v.x * drag, v.y, v.z * drag);
    if (frame.stir.z > 0.0) {
        // Intersect the pointer ray with the pool at its typical mid-height.
        // Entraining honey around this vertical axis carves out a whirlpool.
        let center = vec2f(frame.stir.x, (3.0 * up.y - frame.stir.y) / eye.y);
        let d = p.pos.xz - center;
        let strength = (1.0 - smoothstep(1.0, 15.0, length(d))) *
                       (1.0 - smoothstep(5.0, 12.0, p.pos.y));
        v = mix(v, vec3f(-d.y, -1.2, d.x) * 0.085, 0.34 * strength);
    }
    v *= min(1.0, 0.9 / max(0.001, length(v)));
    let next = p.pos + v;
    let inside = clamp(next, vec3f(-53, 0.12, -41), vec3f(53, 58, 41));
    particles[gid.x] = Particle(inside, select(vec3f(0), v, next == inside));
}

// Filter only the display volume. Leaving the pressure grid sharp preserves
// small folds in the simulation. Each trilinear tap covers up to eight nodes.
@compute @workgroup_size(128)
fn smoothSurface(@builtin(global_invocation_id) gid: vec3u) {
    let i = gid.x;
    let xyz = vec3u(i % size.x, (i / size.x) % size.y, i / (size.x * size.y));
    let p = vec3f(xyz) - origin;
    let s = vec2f(p.x, dot(p, up));
    let range = rayBounds(s);
    let depth = dot(p, eye);
    var sum = 0.0;
    if (depth < f32(range.x) - 91.0 && depth > 91.0 - f32(range.y)) {
        for (var z = -1; z <= 1; z++) {
            for (var y = -1; y <= 1; y++) {
                for (var x = -1; x <= 1; x++) {
                    let delta = vec3f(f32(x), f32(y), f32(z));
                    var q = p + delta * 1.34;
                    // Reflect the density below the tabletop so it meets the
                    // plane cleanly instead of floating just above it.
                    q.y = max(0.45, abs(q.y));
                    let w = vec3f(0.46) - abs(delta) * 0.19;
                    sum += w.x * w.y * w.z * sampleField(q + origin + 0.5);
                }
            }
        }
    }
    textureStore(densityOut, xyz, vec4f(sum, 0, 0, 1));
}
