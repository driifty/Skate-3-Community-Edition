//! Differential harness for animation/input (C++ skate3_anim_input).
//! Drives the UNCHANGED Rust reference input pipeline: skate-core input/* and
//! the four skate-game input/gesture_*.rs files (staged byte-identically by
//! stage.py, sha256 recorded). Prints a per-tick trace the C++ test compares
//! line by line. Usage:
//!   input-reference probe ASSET_ROOT
//!   input-reference run ASSET_ROOT SCENARIOS.txt > rust-trace.txt
#![allow(dead_code)]
mod input {
    pub(crate) mod gesture_catalog;
    mod gesture_mapping_data;
    pub(crate) mod gesture_mapping;
    pub(crate) mod gesture_input;
}

use input::{gesture_catalog::Group, gesture_input::GestureInput, gesture_mapping};
use skate_core::graph::intents::IntentMap;
use skate_core::input::{
    angle, animation_packet, anticipation_intentions, body_flip_signal,
    controller::{DerivedControllerInput, MagnitudeHeldSettings},
    gameplay_gestures,
    gameplay_map::GameplayActions,
    graph_intents::{self, CreateMgIntent, IntentMutation},
    grind_intentions,
    history::{DEVICE_SLOTS, HistoryRecord, PadHistory},
    manual_intentions, offboard_intentions,
    pad::Pad,
    riding_intentions::{self, PushPreferences, RidingIntent},
    set_turning, trick_intentions, turn_conditioner,
    turn_remap::TurnRemap,
    wipeout_intentions,
    xbox::{self, XboxState},
};
use skate_core::point_graph::PointGraph;
use std::fmt::Write as _;
use std::io::Write as _;
use std::path::Path;

const GROUPS: [&str; 7] = ["Square", "Nose", "Tail", "90Nose", "90Tail", "N90Nose", "N90Tail"];

fn hex(v: f32) -> String {
    format!("{:08x}", v.to_bits())
}

/// IntentMap exposes no iteration; its derived Debug prints the BTreeMap
/// `{[k0, .., k5]: value, ..}` in key order. Values round-trip exactly.
fn map_entries(map: &IntentMap) -> Vec<([u32; 6], f32)> {
    let text = format!("{map:?}");
    let mut out = Vec::new();
    let mut rest = text.as_str();
    while let Some(open) = rest.find('[') {
        let close = open + rest[open..].find(']').unwrap();
        let key: Vec<u32> = rest[open + 1..close].split(", ").map(|s| s.parse().unwrap()).collect();
        let after = rest[close + 1..].strip_prefix(": ").unwrap();
        let end = after.find([',', '}']).unwrap();
        let value: f32 = after[..end].trim().parse().unwrap();
        out.push((key.try_into().unwrap(), value));
        rest = &after[end..];
    }
    out
}

fn map_line(prefix: &str, map: &IntentMap) -> String {
    let mut line = prefix.to_string();
    for (key, value) in map_entries(map) {
        write!(line, " {:x}.{:x}.{:x}.{:x}.{:x}.{:x}={}", key[0], key[1], key[2], key[3], key[4], key[5], hex(value)).unwrap();
    }
    line
}

struct Scenario {
    difficulty: u32,
    actor_flags: u32,
    physical_state: u32,
    caps_204: u32,
    air: bool,
    state_502: bool,
    state_104: bool,
    preferences: PushPreferences,
    dt: f32,
    threshold: f32,
    reverse_wipeout: bool,
    mirrored: bool,
    analog: Option<offboard_intentions::AnalogObservation>,
    ticks: Vec<XboxState>,
}

fn parse_scenarios(text: &str) -> Vec<Scenario> {
    let mut lines = text.lines().filter(|l| !l.trim().is_empty());
    assert_eq!(lines.next().unwrap().trim(), "SK3INPUTSCEN 1");
    let mut out = Vec::new();
    while let Some(line) = lines.next() {
        let w: Vec<&str> = line.split_whitespace().collect();
        assert_eq!(w[0], "S");
        let u = |i: usize| u32::from_str_radix(w[i], 16).unwrap();
        let f = |i: usize| f32::from_bits(u(i));
        let words: Vec<f32> = (16..24).map(f).collect();
        let analog = match u(15) {
            0 => None,
            mode => Some(offboard_intentions::AnalogObservation {
                effective_skeleton_z: [words[0], words[1], words[2], words[3]],
                biped_correction: (mode == 2).then_some([words[4], words[5], words[6], words[7]]),
            }),
        };
        let count = u(24) as usize;
        let mut ticks = Vec::with_capacity(count);
        for _ in 0..count {
            let t: Vec<&str> = lines.next().unwrap().split_whitespace().collect();
            assert_eq!(t[0], "t");
            let i = |k: usize| i32::from_str_radix(t[k], 10).unwrap();
            ticks.push(XboxState {
                buttons: u16::from_str_radix(t[1], 16).unwrap(),
                triggers: [i(2) as u8, i(3) as u8],
                left: [i(4) as i16, i(5) as i16],
                right: [i(6) as i16, i(7) as i16],
            });
        }
        out.push(Scenario {
            difficulty: u(2),
            actor_flags: u(3),
            physical_state: u(4),
            caps_204: u(5),
            air: u(6) != 0,
            state_502: u(7) != 0,
            state_104: u(8) != 0,
            preferences: PushPreferences { automatic_push_enabled: u(9) != 0, automatic_push_right: u(10) != 0 },
            dt: f(11),
            threshold: f(12),
            reverse_wipeout: u(13) != 0,
            mirrored: u(14) != 0,
            analog,
            ticks,
        });
    }
    out
}

/// skate-game input/controllers.rs collect + publish_actions for one device.
struct PadInput {
    cache: [[HistoryRecord; DEVICE_SLOTS]; 2],
    active: usize,
    history: PadHistory,
    pads: [Pad; DEVICE_SLOTS],
}
impl PadInput {
    fn new() -> Self {
        Self {
            cache: [[HistoryRecord::new(&[]); DEVICE_SLOTS]; 2],
            active: 0,
            history: PadHistory::new(),
            pads: std::array::from_fn(|_| Pad::new()),
        }
    }
    fn tick(&mut self, state: &XboxState) -> GameplayActions {
        let next = self.active ^ 1;
        self.cache[next][0] = HistoryRecord::new(&xbox::convert(state, 0));
        for slot in 1..DEVICE_SLOTS {
            self.cache[next][slot].clear_count();
        }
        self.active = next;
        self.history.publish(&self.cache[self.active]);
        assert!(self.history.drain_to_latest(&mut self.pads));
        GameplayActions::from_pad(&self.pads[0])
    }
}

struct Lifecycle {
    active: bool,
    age: u32,
    state: gesture_mapping::State,
    mg: IntentMap,
}

fn run(root: &Path, scenarios_path: &Path) -> Result<(), String> {
    let scenarios = parse_scenarios(&std::fs::read_to_string(scenarios_path).map_err(|e| e.to_string())?);
    let stdout = std::io::stdout();
    let mut out = std::io::BufWriter::new(stdout.lock());
    for (index, scenario) in scenarios.iter().enumerate() {
        let mut gestures = GestureInput::load(root)?;
        let mut pad = PadInput::new();
        let mut controller = DerivedControllerInput::from_words([0; 26]);
        controller.initialize();
        let groups: Vec<Group> = GROUPS.iter().map(|g| Group::parse(g).unwrap()).collect();
        let mut lifecycles: Vec<Lifecycle> = groups
            .iter()
            .map(|_| Lifecycle { active: false, age: 0, state: gesture_mapping::State::default(), mg: IntentMap::new() })
            .collect();
        for (tick, state) in scenario.ticks.iter().enumerate() {
            let mut actions = pad.tick(state);
            controller.update(
                &mut actions,
                scenario.dt,
                scenario.state_502,
                scenario.state_104,
                &MagnitudeHeldSettings { attribute: Some(scenario.threshold), missing_attribute_value: 0.0 },
            );
            // skate-game physics/controls.rs PlayerControls::update order.
            let mut intents: Vec<RidingIntent> =
                riding_intentions::produce(&controller, scenario.actor_flags, scenario.preferences);
            intents.extend(manual_intentions::produce(&controller, scenario.actor_flags));
            intents.extend(gameplay_gestures::produce(&controller));
            intents.extend(
                wipeout_intentions::produce(&controller, scenario.actor_flags, scenario.caps_204).into_iter().map(
                    |mut intent| {
                        if scenario.reverse_wipeout && intent.name == "WipeoutControlX" {
                            intent.value = -intent.value;
                        }
                        intent
                    },
                ),
            );
            intents.extend(anticipation_intentions::produce(&controller));
            intents.extend(
                trick_intentions::produce(&controller)
                    .into_iter()
                    .map(|i| RidingIntent { name: i.name, value: i.value }),
            );
            let mut ag = IntentMap::new();
            let mut published: Vec<(String, f32)> = Vec::new();
            for intent in &intents {
                ag.insert(intent.name, intent.value);
                published.push((intent.name.to_string(), intent.value));
            }
            // publish_gestures: axes from Derived words 7..10.
            let words = controller.words();
            let axes = [[words[7], words[8]], [words[9], words[10]]].map(|p| p.map(f32::from_bits));
            published.extend(gestures.publish(
                axes,
                scenario.difficulty,
                scenario.actor_flags,
                scenario.physical_state,
                &mut ag,
            ));
            // physics/animation_phase.rs: grind, analog, discrete.
            for i in grind_intentions::produce(&controller) {
                ag.insert(i.name, i.value);
                published.push((i.name.to_string(), i.value));
            }
            if let Some(observation) = scenario.analog {
                for i in offboard_intentions::produce_analog(&controller, observation) {
                    ag.insert(i.name, i.value);
                    published.push((i.name.to_string(), i.value));
                }
            }
            for i in offboard_intentions::produce_discrete(&controller, scenario.actor_flags, scenario.air) {
                ag.insert(i.name, i.value);
                published.push((i.name.to_string(), i.value));
            }
            writeln!(out, "T {index} {tick}").unwrap();
            let mut line = "C".to_string();
            for w in controller.words() {
                write!(line, " {w:08x}").unwrap();
            }
            writeln!(out, "{line}").unwrap();
            let mut line = "P".to_string();
            for (name, value) in &published {
                write!(line, " {name}={}", hex(*value)).unwrap();
            }
            writeln!(out, "{line}").unwrap();
            writeln!(out, "{}", map_line("M", &ag)).unwrap();
            let mut line = "S".to_string();
            for (g, group) in groups.iter().enumerate() {
                let has = group.has_intent(|name| ag.contains_key(name));
                let normal = gesture_mapping::select(*group, &ag, false).unwrap_or("-");
                let mirrored = gesture_mapping::select(*group, &ag, true).unwrap_or("-");
                write!(line, " {g}:{}:{normal}:{mirrored}", u8::from(has)).unwrap();
            }
            writeln!(out, "{line}").unwrap();
            for (g, group) in groups.iter().enumerate() {
                let l = &mut lifecycles[g];
                if !l.active && group.has_intent(|name| ag.contains_key(name)) {
                    l.state = gesture_mapping::State::default();
                    l.state.begin(*group, None, &ag, &mut l.mg, scenario.mirrored);
                    l.state.update(&mut l.mg);
                    l.active = true;
                    l.age = 0;
                } else if l.active {
                    l.age += 1;
                    if l.age < 8 {
                        l.state.update(&mut l.mg);
                    } else {
                        l.state.end(&mut l.mg);
                        l.active = false;
                    }
                }
                writeln!(out, "{}", map_line(&format!("X {g}"), &l.mg)).unwrap();
            }
        }
    }
    kernels(&mut out);
    Ok(())
}

// ---- deterministic kernel corpus (identical generator in the C++ test) ----
struct Rng(u32);
impl Rng {
    fn next(&mut self) -> u32 {
        self.0 ^= self.0 << 13;
        self.0 ^= self.0 >> 17;
        self.0 ^= self.0 << 5;
        self.0
    }
    fn unit(&mut self) -> f32 {
        (self.next() >> 8) as f32 / 16777216.0
    }
    fn range(&mut self, lo: f32, hi: f32) -> f32 {
        let u = self.unit();
        lo + u * (hi - lo)
    }
    fn below(&mut self, n: u32) -> u32 {
        self.next() % n
    }
    fn graph<const N: usize>(&mut self, lo: f32, hi: f32, ylo: f32, yhi: f32) -> PointGraph<N> {
        let mut x = [0.0f32; N];
        let mut acc = lo;
        for slot in x.iter_mut() {
            // Occasional repeated keys exercise the width <= 0 branch.
            if self.below(6) != 0 {
                acc += self.range(0.0, (hi - lo) / N as f32);
            }
            *slot = acc;
        }
        let y = std::array::from_fn(|_| self.range(ylo, yhi));
        PointGraph { x, y }
    }
}

fn kernels(out: &mut impl std::io::Write) {
    let mut r = Rng(0x1234_5678);
    // native atan (82473B98 scalar lane) and trigonometry sin.
    let specials = [0.0f32, -0.0, 1.0, -1.0, 1e-5, -1e-5, 1e30, -1e30, f32::INFINITY, f32::NEG_INFINITY, 3e38, 0.268];
    for v in specials {
        writeln!(out, "KA {} {}", hex(v), hex(angle::atan(v))).unwrap();
    }
    for _ in 0..4000 {
        let v = r.range(-20.0, 20.0);
        writeln!(out, "KA {} {}", hex(v), hex(angle::atan(v))).unwrap();
        let a = r.range(-60.0, 60.0);
        writeln!(out, "KS {} {}", hex(a), hex(skate_core::trigonometry::sin(a))).unwrap();
    }
    // Point graphs.
    for _ in 0..500 {
        let g: PointGraph<8> = r.graph(-1.0, 3.0, -2.0, 2.0);
        let mut line = "KP".to_string();
        for _ in 0..8 {
            let v = r.range(-1.5, 3.5);
            write!(line, " {}", hex(g.evaluate(v))).unwrap();
        }
        writeln!(out, "{line}").unwrap();
    }
    // Xbox conversion 8296D5F8.
    for k in 0..4000 {
        let pick = |r: &mut Rng| -> i16 {
            match r.below(5) {
                0 => [i16::MIN, i16::MAX, 0, -1, 1][r.below(5) as usize],
                _ => (r.next() >> 16) as u16 as i16,
            }
        };
        let state = XboxState {
            buttons: (r.next() >> 16) as u16,
            triggers: [(r.next() >> 24) as u8, (r.next() >> 24) as u8],
            left: [pick(&mut r), pick(&mut r)],
            right: [pick(&mut r), pick(&mut r)],
        };
        let byte13 = (k % 7 == 0) as u8;
        let mut line = "KX".to_string();
        for v in xbox::convert(&state, byte13) {
            write!(line, " {}", hex(v)).unwrap();
        }
        writeln!(out, "{line}").unwrap();
    }
    // Pad publication 82966F30 with varying counts.
    let mut pad = Pad::new();
    for _ in 0..2000 {
        let n = r.below(30) as usize;
        let values: Vec<f32> = (0..n).map(|_| if r.below(3) == 0 { r.range(0.0, 1.0) } else { r.below(2) as f32 }).collect();
        pad.update(&values);
        let mut line = format!("KD {}", pad.count());
        for rec in pad.records() {
            write!(line, " {:x}.{:x}.{:x}.{:x}", rec[0], rec[1], rec[2], rec[3]).unwrap();
        }
        writeln!(out, "{line}").unwrap();
    }
    // Off-board analog movement.
    for _ in 0..4000 {
        let mut words = [0u32; 26];
        words[7] = r.range(-1.0, 1.0).to_bits();
        words[8] = r.range(-1.0, 1.0).to_bits();
        let forward = [r.range(-2.0, 2.0), r.range(-2.0, 2.0), r.range(-2.0, 2.0), r.range(-1.0, 1.0)];
        let correction = [r.range(-1.0, 1.0), r.range(-1.0, 1.0), r.range(-1.0, 1.0), 0.0];
        let has = r.below(2) == 0;
        let o = offboard_intentions::produce_analog(
            &DerivedControllerInput::from_words(words),
            offboard_intentions::AnalogObservation {
                effective_skeleton_z: forward,
                biped_correction: has.then_some(correction),
            },
        );
        writeln!(out, "KO {} {} {} {}", hex(o[0].value), hex(o[1].value), hex(o[2].value), hex(o[3].value)).unwrap();
    }
    // CreateMGIntentFromAGIntent filters and lifecycle.
    for _ in 0..4000 {
        let value = r.range(-4.0, 4.0);
        let filters = [r.below(10), r.below(10), r.below(10), r.below(10)];
        let stance = match r.below(3) {
            0 => None,
            _ => Some((r.below(2) == 0, r.below(2) == 0)),
        };
        let handler = CreateMgIntent {
            on_update: r.below(2) == 0,
            default_value: (r.below(2) == 0).then_some(r.range(-1.0, 1.0)),
            scale: r.range(-2.0, 2.0),
            filters,
        };
        let mut created = r.below(2) == 0;
        let action = (r.below(2) == 0).then_some(value);
        let m = |x: IntentMutation| match x {
            IntentMutation::None => "n".to_string(),
            IntentMutation::Remove => "r".to_string(),
            IntentMutation::Set(v) => hex(v),
        };
        let a = m(handler.enter(&mut created, action, stance));
        let b = m(handler.update(&mut created, action, stance));
        let c = m(handler.update(&mut created, action, stance));
        writeln!(out, "KF {} {a} {b} {c}", hex(graph_intents::filter_chain(value, filters, stance))).unwrap();
    }
    // BodyFlippingSignal.
    for _ in 0..200 {
        let settings = body_flip_signal::Settings { gesture_window: r.range(0.0, 0.5), takeoff_window: r.range(0.0, 0.5) };
        let mut state = body_flip_signal::State::default();
        state.begin(settings);
        let mut line = "KB".to_string();
        for _ in 0..24 {
            let present = [r.below(4) == 0, r.below(4) == 0];
            let category = r.below(4);
            let dt = r.range(0.0, 0.1);
            match state.update(present, category, dt, settings) {
                Some(i) => write!(line, " {i}").unwrap(),
                None => line.push_str(" -"),
            }
        }
        writeln!(out, "{line}").unwrap();
    }
    // SetTurning remap 82BB4248.
    let remap = |r: &mut Rng| TurnRemap {
        magnitude: r.graph(0.0, 3.2, 0.0, 1.5),
        angle: r.graph(0.0, 3.2, -1.0, 4.0),
        angle_offset: r.range(-1.0, 1.0),
    };
    for _ in 0..500 {
        let m = remap(&mut r);
        let mut line = "KR".to_string();
        for _ in 0..8 {
            let input = [r.range(-1.5, 1.5), r.range(-1.5, 1.5)];
            for v in m.apply(input) {
                write!(line, " {}", hex(v)).unwrap();
            }
        }
        writeln!(out, "{line}").unwrap();
    }
    // Steering conditioner 82DEFF38.
    for _ in 0..50 {
        let settings = turn_conditioner::Settings {
            filter_coefficients: std::array::from_fn(|_| std::array::from_fn(|_| r.range(0.0, 1.0))),
            input_curve: r.graph(0.0, 1.0, -1.0, 1.0),
            quickness_curve: r.graph(0.0, 1.0, -0.5, 1.5),
            speed_curve: r.graph(0.0, 20.0, 0.0, 1.0),
            smoothing_curve: r.graph(0.0, 1.0, 0.0, 1.0),
            parameters: std::array::from_fn(|_| r.range(0.05, 2.0)),
        };
        let mut state = turn_conditioner::State { history: [0.0; 8], filters: [[0.0; 9]; 3] };
        for step in 0..64 {
            if step == 40 {
                state.reset_history();
            }
            let input = turn_conditioner::Input {
                body_160: r.range(0.0, 20.0),
                body_176: r.range(0.0, 1.0),
                bundle_36_field_160: r.range(-3.0, 3.0),
                bundle_32_field_264: r.range(-1.0, 1.0),
                animation_152: r.below(2) as u8,
                animation_156: r.below(2) as u8,
            };
            let o = turn_conditioner::update(&mut state, input, &settings);
            let mut line = "KT".to_string();
            for v in o.iter().chain(state.history.iter()).chain(state.filters.iter().flatten()) {
                write!(line, " {}", hex(*v)).unwrap();
            }
            writeln!(out, "{line}").unwrap();
        }
    }
    // SetTurning update 82BB3830.
    for _ in 0..50 {
        let settings = set_turning::Settings {
            remaps: [remap(&mut r), remap(&mut r)],
            speed_tuck: r.graph(0.0, 10.0, 0.0, 1.0),
            blend: r.graph(0.0, 1.0, 0.0, 1.0),
            speed_threshold: r.range(0.0, 5.0),
            maximum_delta: r.range(0.0, 0.5),
            override_turn: r.range(-1.0, 1.0),
        };
        let mut state = set_turning::State { elapsed: 0.0, smoothed: 0.0, mode: 0 };
        state.enter();
        let mut latch = set_turning::SlideLatch::default();
        for _ in 0..32 {
            // Drive the latch only through its public owners.
            match r.below(8) {
                0 => latch.set_candidate_enabled(r.below(2) == 0),
                1 => latch.set_start(r.below(2) == 0, r.below(2) == 0),
                2 => latch.set_end(r.below(2) == 0, r.below(2) == 0),
                3 => latch.begin_slide(r.below(2) == 0),
                4 => latch.grab(r.below(2) == 0),
                5 => latch.reset(),
                _ => latch.advance_elapsed(r.below(2) == 0, r.range(0.0, 0.1)),
            }
            let physical = set_turning::Physical {
                field_32: r.range(-1.0, 1.0),
                field_36: r.range(-1.0, 1.0),
                field_52: r.range(0.0, 1.0),
                field_56: r.range(-1.0, 1.0),
                field_60: r.range(0.0, 1.0),
                body_168: r.range(-10.0, 10.0),
            };
            let stance = (r.below(2) == 0, r.below(2) == 0);
            let dt = r.range(0.0, 0.05);
            let opt = |r: &mut Rng| (r.below(2) == 0).then_some(r.range(-1.0, 1.0));
            let intents = set_turning::Intents { fakie_turn: opt(&mut r), mode_0_slide: opt(&mut r), mode_1_slide: opt(&mut r) };
            let mut line = "KU".to_string();
            set_turning::update(&mut state, &mut latch, physical, stance, dt, &settings, intents, |a, v| {
                write!(line, " {}={}", a as u8, hex(v)).unwrap();
            });
            write!(line, " | {} {} {} {} {}", hex(state.elapsed), hex(state.smoothed), state.mode,
                u8::from(latch.captured_fakie()), u8::from(latch.should_leave(true))).unwrap();
            for right in [false, true] {
                write!(line, " {}.{}.{}", hex(latch.elapsed(right)), u8::from(latch.start(right)), u8::from(latch.end(right))).unwrap();
            }
            writeln!(out, "{line}").unwrap();
        }
    }
    // AnimOutPhysIn publication 82DB5BE0.
    for _ in 0..500 {
        let b = |r: &mut Rng| (r.next() >> 24) as u8;
        let source = animation_packet::AnimationPacketFields {
            stance_byte: b(&mut r),
            timestep: r.range(0.0, 1.0),
            scalar_10388: r.range(-1.0, 1.0),
            flags_10375_10496_10784: [b(&mut r), b(&mut r), b(&mut r)],
            vector_10480: std::array::from_fn(|_| r.next()),
            matrix_10704: std::array::from_fn(|_| std::array::from_fn(|_| r.next())),
            byte_10768: b(&mut r),
            truck_tightness: r.range(0.0, 1.0),
            scalar_10792: r.range(-1.0, 1.0),
            flag_10371: b(&mut r),
        };
        let mut o = animation_packet::ProcessedPacketFields {
            flags_2468: r.next(),
            flags_2476: r.next(),
            timestep: 0.0,
            scalar_2668: 0.0,
            vector_1520: [0; 4],
            matrix_1536: [[0; 4]; 4],
            byte_1600: 0,
            truck_tightness: 0.0,
            scalar_2764: 0.0,
        };
        animation_packet::publish(&source, &mut o);
        writeln!(out, "KK {:08x} {:08x} {} {} {:08x} {:08x} {} {} {}", o.flags_2468, o.flags_2476, hex(o.timestep),
            hex(o.scalar_2668), o.vector_1520[3], o.matrix_1536[3][2], o.byte_1600, hex(o.truck_tightness),
            hex(o.scalar_2764)).unwrap();
    }
}

fn probe(root: &Path) -> Result<(), String> {
    let data = skate_data::collections::Collections::load(root)?;
    for key in ["left_stick", "right_stick"] {
        let field = data.field("recognizer", key, "NumTicksPatternNotInRangeBeforeCulling")?;
        println!("recognizer {key} {} {}", field.type_name, field.data);
    }
    let threshold = data.float("inputlistener", "default", "StickMagnitudeMinToCountHeld")?;
    println!("StickMagnitudeMinToCountHeld {:08x} {threshold}", threshold.to_bits());
    Ok(())
}

fn main() {
    let args: Vec<String> = std::env::args().collect();
    let result = match args.get(1).map(String::as_str) {
        Some("probe") if args.len() == 3 => probe(Path::new(&args[2])),
        Some("run") if args.len() == 4 => run(Path::new(&args[2]), Path::new(&args[3])),
        _ => Err("usage: input-reference probe ASSET_ROOT | run ASSET_ROOT SCENARIOS".into()),
    };
    if let Err(error) = result {
        eprintln!("{error}");
        std::process::exit(1);
    }
}
