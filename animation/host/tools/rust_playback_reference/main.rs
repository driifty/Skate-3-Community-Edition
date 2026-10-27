//! Reference runner for skate3_anim_playback_scenario (animation/host). Uses the
//! unchanged Skate 3 Rust skate-core playback trees, transitions, clocks and pose
//! maths and skate-data banks. Three thin skate-game pieces that crate keeps
//! private (and behind Bevy) are copied verbatim in spirit: tree_builder.rs,
//! MotionAnimation::play/advance/apply_parameters/prune, animation_pose.rs evaluate.
//! Usage: rust-playback-reference ASSET_ROOT SCENARIO.txt [--sampling decoded|vbr]
use skate_core::animation::{
    clip_clock::AdvanceResult,
    output::Sqt,
    output::attributes::{AttributeName, MotionGraphAttribute},
    phase_blend::PhaseBlend,
    playback::TransitionSettings,
    playback_attributes::AttributeMirror,
    playback_clip::{ClipAttribute, PlaybackClip},
    playback_parameters::SettableAttribute,
    playback_transition::PlaybackTransition,
    playback_tree::{Evaluation, PlaybackTree, PoseCommand},
    pose_add, pose_blend, pose_mirror,
    pose_sample::{sample_key, sample_key_vbr, select_frames},
    pose_trajectory::{self, LoopTransform},
    skeleton_input::name::encode,
};
use skate_data::{
    animation_banks::AnimationBanks,
    animation_frames::{AnimationFrames, ClipFrames},
    animation_metadata::{AnimationMetadata, TreeMetadata},
};
use std::sync::Arc;

fn build(m: &AnimationMetadata, name: &str, construction: &[(AttributeName, AttributeName)], parents: &mut Vec<String>) -> PlaybackTree {
    let key = name.to_ascii_uppercase();
    assert!(!parents.contains(&key), "cyclic tree {key}");
    parents.push(key);
    let result = match m.tree(name).unwrap() {
        TreeMetadata::Clip(s) => PlaybackTree::Clip {
            name: s.name.clone(),
            clip: PlaybackClip::new(f32::from_bits(s.frames_bits), f32::from_bits(s.fps_bits), f32::from_bits(s.base_speed_bits), s.flags_word,
                s.attributes.iter().map(|a| ClipAttribute { name: encode(a.name.as_bytes()), kind: a.type_id, begin: f32::from_bits(a.begin_bits), end: f32::from_bits(a.end_bits), payload: a.payload_words.clone() }).collect()),
        },
        TreeMetadata::BlendSpace(s) => {
            use skate_core::animation::playback_tree::blend_space::{BlendSpace, Simplex};
            PlaybackTree::BlendSpace(BlendSpace::new(
                s.parameters.iter().map(|p| encode(p.as_bytes())).collect(),
                s.children.iter().map(|c| build(m, c, construction, parents)).collect(),
                s.simplexes.iter().map(|x| Simplex { children: x.children.clone(),
                    vertices: x.vertex_bits.iter().map(|v| v.iter().map(|&v| f32::from_bits(v)).collect()).collect(),
                    normals: x.normal_bits.iter().map(|v| v.iter().map(|&v| f32::from_bits(v)).collect()).collect(),
                    scales: x.scale_bits.iter().map(|&v| f32::from_bits(v)).collect() }).collect()).unwrap())
        }
        TreeMetadata::PhaseBlend(s) => PlaybackTree::PhaseBlend(PhaseBlend::new(encode(s.parameter.as_bytes()),
            s.children.iter().map(|c| build(m, c, construction, parents)).collect()).unwrap()),
        TreeMetadata::SelectionSpace(s) => {
            use skate_core::animation::playback_tree::selection_space::{Candidate, Parameter, SelectionSpace};
            PlaybackTree::SelectionSpace(SelectionSpace::new(
                s.parameters.iter().map(|p| Parameter { name: encode(p.name.as_bytes()), mode: p.mode, weight: f32::from_bits(p.weight_bits), minimum: f32::from_bits(p.minimum_bits), maximum: f32::from_bits(p.maximum_bits) }).collect(),
                s.candidates.iter().map(|c| Candidate { name: c.child.clone(), values: c.value_bits.iter().map(|v| f32::from_bits(*v)).collect(), tree: build(m, &c.child, construction, parents) }).collect()).unwrap())
        }
        TreeMetadata::Selector(s) => {
            let value = construction.iter().find(|(n, _)| *n == encode(s.parameter.as_bytes())).map(|(_, v)| *v);
            let child = s.values.iter().position(|k| Some(encode(k.as_bytes())) == value).map(|i| s.children[i].as_str()).unwrap_or(&s.default);
            build(m, child, construction, parents)
        }
    };
    parents.pop();
    result
}

fn prune(tree: PlaybackTree) -> PlaybackTree {
    match tree {
        PlaybackTree::Transition(mut t) => if t.complete() { prune(*t.to) } else { t.from = Box::new(prune(*t.from)); t.to = Box::new(prune(*t.to)); PlaybackTree::Transition(t) },
        PlaybackTree::BlendSpace(mut t) => { t.children = t.children.into_iter().map(prune).collect(); PlaybackTree::BlendSpace(t) }
        PlaybackTree::PhaseBlend(mut t) => { t.children = t.children.into_iter().map(prune).collect(); PlaybackTree::PhaseBlend(t) }
        PlaybackTree::SelectionSpace(mut t) => { t.candidates = t.candidates.into_iter().map(|mut c| { c.tree = prune(c.tree); c }).collect(); PlaybackTree::SelectionSpace(t) }
        PlaybackTree::BindPose { motion, posture, board_backwards, mirror_modes, attribute_mirror } =>
            PlaybackTree::BindPose { motion: Box::new(prune(*motion)), posture, board_backwards, mirror_modes, attribute_mirror },
        other => other,
    }
}

fn prepare(tree: &mut PlaybackTree, a: &[SettableAttribute]) {
    match tree {
        PlaybackTree::SelectionSpace(s) => { s.select(a).unwrap(); prepare(s.current_mut().unwrap(), a); }
        PlaybackTree::BlendSpace(_) => {}
        PlaybackTree::PhaseBlend(p) => for c in &mut p.children { prepare(c, a); },
        PlaybackTree::Transition(t) => { prepare(&mut t.to, a); if t.settings.kind == 4 && !t.complete() { prepare(&mut t.from, a); } }
        PlaybackTree::BindPose { motion, .. } => prepare(motion, a),
        PlaybackTree::Clip { .. } => {}
    }
}

fn sqt(w: [u32; 10]) -> Sqt {
    let [sx, sy, sz, x, y, z, ww, tx, ty, tz] = w.map(f32::from_bits);
    Sqt { scale: [sx, sy, sz, 1.0], rotation: [x, y, z, ww], translation: [tx, ty, tz, 1.0] }
}
fn sample_bone(c: &ClipFrames, t: f32, b: usize, vbr: bool) -> Sqt {
    let s = select_frames(t, f32::from_bits(c.fps_bits), c.frames.len(), true, 0.0).unwrap();
    let (f, g) = (sqt(c.frames[s.first][b]), sqt(c.frames[s.second][b]));
    let mut x = if vbr { sample_key_vbr(f, g, s) } else { sample_key(f, g, s) };
    x.translation[3] = f32::from_bits(c.channel_weights[b]);
    x
}
fn evaluate(fr: &AnimationFrames, commands: &[PoseCommand], vbr: bool) -> Vec<Sqt> {
    let mut stack: Vec<Vec<Sqt>> = Vec::new();
    for c in commands {
        match c {
            PoseCommand::Pose { name } => stack.push(fr.named_pose(name).unwrap().samples.iter().copied().map(sqt).collect()),
            PoseCommand::Add { motion_is_a } => {
                let other = stack.pop().unwrap();
                let motion = stack.last_mut().unwrap();
                for (m, o) in motion.iter_mut().zip(other) { *m = if *motion_is_a { pose_add::add(*m, o, true) } else { pose_add::add(o, *m, false) }; }
            }
            PoseCommand::Mirror { trajectory_mode } => pose_mirror::mirror(stack.last_mut().unwrap(), &fr.parents, &fr.mirror_indices, *trajectory_mode).unwrap(),
            PoseCommand::Clip { name, time, previous_time, loops } => {
                let clip = fr.clip(name).unwrap();
                let mut pose: Vec<Sqt> = (0..clip.frames[0].len()).map(|b| sample_bone(clip, *time, b, vbr)).collect();
                if fr.has_trajectory {
                    let prev = sample_bone(clip, *previous_time, 0, vbr);
                    pose[0] = pose_trajectory::delta(pose[0], prev, (*loops != 0).then_some(LoopTransform {
                        rotation: clip.loop_rotation_bits.map(f32::from_bits), translation: clip.loop_translation_bits.map(f32::from_bits) }));
                }
                stack.push(pose);
            }
            PoseCommand::WeightedBlend { weights } => {
                let start = stack.len() - weights.len();
                let pose = pose_blend::weighted(&stack[start..], weights).unwrap();
                stack.truncate(start); stack.push(pose);
            }
            PoseCommand::Blend { weight } | PoseCommand::ChannelBlend { weight, .. } => {
                let second = stack.pop().unwrap();
                let first = stack.last_mut().unwrap();
                for (a, b) in first.iter_mut().zip(second) {
                    *a = match c { PoseCommand::ChannelBlend { use_channels_from_weights, .. } => pose_blend::channel_blend_sample(*a, b, *weight, *use_channels_from_weights), _ => pose_blend::blend_sample(*a, b, *weight) };
                }
            }
        }
    }
    assert_eq!(stack.len(), 1);
    stack.pop().unwrap()
}

fn main() {
    let args: Vec<String> = std::env::args().collect();
    let banks = AnimationBanks::load(std::path::Path::new(&args[1])).unwrap();
    let frames = AnimationFrames::from_banks(&banks).unwrap();
    let metadata = banks.metadata().unwrap();
    let vbr = args.len() >= 5 && args[3] == "--sampling" && args[4] == "vbr";
    let mirror = Arc::new(AttributeMirror(frames.bone_names.iter().enumerate().map(|(i, n)| {
        let t = match frames.mirror_indices[i] { -1 => n, j => &frames.bone_names[j as usize] };
        (encode(n.as_bytes()), encode(t.as_bytes()))
    }).collect()));
    let mut flags = 0u32;
    let mut current: Option<PlaybackTree> = None;
    let mut settable: Vec<SettableAttribute> = Vec::new();
    let dt = 1.0f32 / 60.0;
    let mut tick = 0u64;
    for line in std::fs::read_to_string(&args[2]).unwrap().lines() {
        let w: Vec<&str> = line.split_whitespace().collect();
        if w.is_empty() || w[0].starts_with('#') { continue; }
        match w[0] {
            "flags" => flags = u32::from_str_radix(w[1], 16).unwrap(),
            "play" => {
                let transition = TransitionSettings { kind: w[2].parse().unwrap(), seconds: w[3].parse().unwrap(), under: w[4].parse().unwrap(), matching: w[5].parse().unwrap(), use_channels_from_weights: false };
                let speed: f32 = w[6].parse().unwrap();
                let start: f32 = w.get(7).map_or(0.0, |s| s.parse().unwrap());
                if transition.kind == 1 { current = None; }
                let motion = build(&metadata, w[1], &[], &mut Vec::new());
                let mut modes = Vec::new();
                if flags & 0x40000000 != 0 { modes.push(2); }
                if flags & 0x00400000 != 0 { modes.push(u32::from(flags & 0x00200000 == 0) + 1); }
                flags &= !0x00600000;
                let mut tree = PlaybackTree::BindPose { motion: Box::new(motion), posture: None, board_backwards: flags & 0x80000000 != 0, mirror_modes: modes, attribute_mirror: mirror.clone() };
                tree.set_speed(speed);
                let prior = current.take();
                if start > 0.0 && (transition.kind == 1 || prior.is_some()) { tree.set_time(start); }
                current = Some(match prior {
                    Some(mut from) => if transition.under != 0 {
                        if let PlaybackTree::Transition(t) = &mut from {
                            let to = std::mem::replace(&mut t.to, Box::new(tree.clone()));
                            t.to = Box::new(PlaybackTree::Transition(PlaybackTransition::new(*to, tree, transition)));
                            from
                        } else { PlaybackTree::Transition(PlaybackTransition::new(from, tree, transition)) }
                    } else { PlaybackTree::Transition(PlaybackTransition::new(from, tree, transition)) },
                    None => tree,
                });
                println!("PLAY {} 1", w[1]);
            }
            "param" => {
                let a = SettableAttribute { name: encode(w[1].as_bytes()), value: w[2].parse().unwrap(), normalized: w[3] != "0", sequence_id: -1 };
                if let Some(e) = settable.iter_mut().find(|e| e.name == a.name && e.sequence_id == a.sequence_id) { *e = a; } else { settable.push(a); }
            }
            "tick" => {
                let count: u32 = w[1].parse().unwrap();
                let cull = f32::from_bits(u32::from_str_radix(w.get(2).copied().unwrap_or("3dcccccd"), 16).unwrap());
                for _ in 0..count {
                    if let Some(t) = &mut current { prepare(t, &settable); t.set_attributes(&settable).unwrap(); }
                    settable.clear();
                    current = current.take().map(prune);
                    let mut property = AdvanceResult { crossed_end: false, overshoot: -1.0, remaining_before_wrap: -1.0 };
                    if let Some(t) = &mut current { t.advance(dt, 0.0, &mut property); }
                    let attrs = current.as_ref().unwrap().attributes(15).unwrap();
                    let mut commands = Vec::new();
                    current.as_mut().unwrap().evaluate(Evaluation { cull_threshold: cull, update_history: true }, true, &mut commands).unwrap();
                    let pose = evaluate(&frames, &commands, vbr);
                    let mut s = format!("TICK {tick}");
                    for c in &commands {
                        s += &match c {
                            PoseCommand::Clip { name, previous_time, time, loops } => format!(" C:{name}:{:08x}:{:08x}:{loops}", previous_time.to_bits(), time.to_bits()),
                            PoseCommand::Blend { weight } => format!(" B:{:08x}", weight.to_bits()),
                            PoseCommand::ChannelBlend { weight, use_channels_from_weights } => format!(" CB:{:08x}:{}", weight.to_bits(), u8::from(*use_channels_from_weights)),
                            PoseCommand::WeightedBlend { weights } => format!(" W{}", weights.iter().map(|w| format!(":{:08x}", w.to_bits())).collect::<String>()),
                            PoseCommand::Pose { name } => format!(" P:{name}"),
                            PoseCommand::Add { motion_is_a } => format!(" A:{}", u8::from(*motion_is_a)),
                            PoseCommand::Mirror { trajectory_mode } => format!(" M:{trajectory_mode}"),
                        };
                    }
                    println!("{s}");
                    let mut p = String::from("POSE");
                    for x in &pose { for lane in [x.scale, x.rotation, x.translation] { for v in lane { p += &format!(" {:08x}", v.to_bits()); } } }
                    println!("{p}");
                    let mut a = String::from("ATTR");
                    for at in &attrs {
                        a += &format!(" {:08x}{:08x}:{}:{}:{:08x}:{:08x}", at.name.0[0], at.name.0[1], at.kind, at.status, at.begin_time.to_bits(), at.end_time.to_bits());
                        for v in at.payload.0.iter().flatten() { a += &format!(":{v:08x}"); }
                    }
                    println!("{a}");
                    tick += 1;
                }
            }
            other => panic!("unknown op {other}"),
        }
    }
    let _ = MotionGraphAttribute { name: encode(b""), value: 0.0 };
}
