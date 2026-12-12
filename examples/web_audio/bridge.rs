use web_audio_api::{
    context::{BaseAudioContext, OfflineAudioContext},
    node::{AudioNode, AudioScheduledSourceNode, GainNode, OscillatorNode},
};

enum Node {
    Osc(OscillatorNode),
    Gain(GainNode),
}

impl Node {
    fn audio(&self) -> &dyn AudioNode {
        match self {
            Self::Osc(n) => n,
            Self::Gain(n) => n,
        }
    }
}

pub struct Graph {
    nodes: Vec<Node>,
    ctx: OfflineAudioContext,
}

#[no_mangle]
pub extern "C" fn wa_create(rate: f32) -> *mut Graph {
    // The host supplies the length of each pull. No full offline buffer is allocated.
    let ctx = OfflineAudioContext::new(1, 128, rate);
    Box::into_raw(Box::new(Graph { nodes: Vec::new(), ctx }))
}

#[no_mangle]
pub unsafe extern "C" fn wa_destroy(graph: *mut Graph) {
    drop(Box::from_raw(graph));
}

#[no_mangle]
pub extern "C" fn wa_node(g: &mut Graph, oscillator: bool) -> u32 {
    g.nodes.push(if oscillator {
        Node::Osc(g.ctx.create_oscillator())
    } else {
        Node::Gain(g.ctx.create_gain())
    });
    g.nodes.len() as u32
}

#[no_mangle]
pub extern "C" fn wa_connect(g: &mut Graph, src: u32, dst: u32) -> bool {
    let Some(node) = g.nodes.get(src.wrapping_sub(1) as usize) else { return false };
    if dst == 0 {
        node.audio().connect(&g.ctx.destination());
    } else if let Some(Node::Gain(gain)) = g.nodes.get((dst - 1) as usize) {
        node.audio().connect(gain);
    } else {
        return false;
    }
    true
}

#[no_mangle]
pub extern "C" fn wa_param(g: &mut Graph, id: u32, value: f32, time: f64, ramp: bool) -> bool {
    let param = match g.nodes.get(id.wrapping_sub(1) as usize) {
        Some(Node::Osc(n)) => n.frequency(),
        Some(Node::Gain(n)) => n.gain(),
        None => return false,
    };
    if ramp {
        param.linear_ramp_to_value_at_time(value, time);
    } else {
        param.set_value_at_time(value, time);
    }
    true
}

#[no_mangle]
pub extern "C" fn wa_schedule(g: &mut Graph, id: u32, time: f64, start: bool) -> bool {
    let Some(Node::Osc(n)) = g.nodes.get_mut(id.wrapping_sub(1) as usize) else { return false };
    if start { n.start_at(time); } else { n.stop_at(time); }
    true
}

#[no_mangle]
pub unsafe extern "C" fn wa_render(g: &mut Graph, mono: *mut f32, frames: u32) -> bool {
    // The host guarantees a writable, non-aliasing span for this call.
    g.ctx.mgfx_render(std::slice::from_raw_parts_mut(mono, frames as usize));
    true
}
