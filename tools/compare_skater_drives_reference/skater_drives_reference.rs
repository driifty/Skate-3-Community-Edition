//! Offline Rust differential harness for SkeletonDrives. Reads only private
//! S3SKEL04/S3RIG01/S3PAREN01 inputs and prints drive frames/parameters before
//! build-time frame normalization; output is reference arithmetic, not Xbox evidence.
use skate_core::math::Vector3;
use skate_core::physics::{
    drive_parameters::{RetailDriveDynamics, RetailDriveParams},
    rigid_body::RetailSimulationStep,
    skeleton_animation_record::{map_animation_parts, physics_bone_frame, AnimationPartTransform, IDENTITY},
    skeleton_body::{
        AnimationDriveSettings, BoneDriveDynamics, BoneDriveSettings, BoneSettings,
        DriveInterpolation, SkeletonBody, SkeletonBodyDefinition, SkeletonBodySettings,
        SkeletonDriveSettings, SkeletonDrives, TARGET_COUNT,
    },
};
use std::{env, fs};

const BONE_OFFSETS: [usize; 24] = [
    96, 312, 336, 456, 480, 528, 408, 216, 240, 288, 168, 0,
    24, 48, 72, 384, 504, 432, 360, 144, 264, 192, 120, 552,
];
const DRIVE_OFFSETS: [usize; 23] = [
    432, 468, 648, 684, 756, 576, 288, 324, 396, 216, 0, 36,
    72, 108, 540, 720, 612, 504, 180, 360, 252, 144, 792,
];

fn f(word: u32) -> f32 { f32::from_bits(word) }
fn source_hash(line: &str) -> &str {
    let hash = line.strip_prefix("SOURCE ").expect("missing SOURCE provenance");
    assert!(hash.len() == 64 && hash.bytes().all(|b| b.is_ascii_hexdigit()), "invalid SOURCE SHA-256");
    hash
}
fn fmt(words: &[u32]) -> String {
    words.iter().map(|w| format!("{w:08x}")).collect::<Vec<_>>().join(" ")
}
fn params(d: RetailDriveDynamics) -> [u32; 8] {
    fn p(p: RetailDriveParams) -> [u32; 4] {
        [p.spring_or_max_velocity.to_bits(), p.damping.to_bits(), p.max_strength.to_bits(), p.drive_type as u32]
    }
    let a = p(d.linear); let b = p(d.angular);
    [a[0], a[1], a[2], a[3], b[0], b[1], b[2], b[3]]
}
fn emit(stage: usize, flat_index: usize, frame: skate_core::physics::drive_frames::RetailDriveFrames,
    dynamics: RetailDriveDynamics) {
    let one = |f: skate_core::physics::drive_frames::RetailDriveFrame| -> [u32; 8] {
        [f.orientation.x.to_bits(), f.orientation.y.to_bits(), f.orientation.z.to_bits(),
         f.orientation.w.to_bits(), f.translation.x.to_bits(), f.translation.y.to_bits(),
         f.translation.z.to_bits(), 0]
    };
    let mut words = [0; 24];
    words[..8].copy_from_slice(&one(frame.body_a));
    words[8..16].copy_from_slice(&one(frame.body_b));
    words[16..24].copy_from_slice(&params(dynamics));
    println!("SKATER_DRIVE {stage} {flat_index} {}", fmt(&words));
}
fn emit_target(index: usize, body: skate_core::physics::assembly::BodySnapshot) {
    let r = body.rates;
    let q = r.orientation;
    let mut words = vec![q.x.to_bits(), q.y.to_bits(), q.z.to_bits(), q.w.to_bits(),
        r.position.x.to_bits(), r.position.y.to_bits(), r.position.z.to_bits()];
    for axis in r.basis.columns { words.extend(axis.map(f32::to_bits)); }
    words.push(body.inertia.inverse_mass.to_bits());
    words.push(body.state_flags);
    println!("SKATER_TARGET {index} {}", fmt(&words));
}

fn main() {
    let args: Vec<_> = env::args_os().collect();
    if args.len() != 4 {
        eprintln!("Usage: skater-drives-reference PROFILE S3RIG01 S3PAREN01");
        std::process::exit(2);
    }
    let profile_bytes = fs::read(&args[1]).expect("read profile");
    assert!(profile_bytes.len() >= 8 && &profile_bytes[..8] == b"S3SKEL04", "expected S3SKEL04");
    assert_eq!((profile_bytes.len() - 8) % 4, 0, "misaligned profile payload");
    let w: Vec<u32> = profile_bytes[8..].chunks_exact(4)
        .map(|x| u32::from_le_bytes(x.try_into().unwrap())).collect();
    let profile_names: [String; 24] = std::array::from_fn(|i| {
        let start = 8 + 4 + i * 144;
        let raw = std::str::from_utf8(&profile_bytes[start..start + 32]).expect("profile bone name UTF-8");
        raw.trim_end_matches('\0').to_owned()
    });
    let bone = |i: usize| &w[1 + i * 36 + 8..1 + i * 36 + 36];
    let base = 1 + 24 * 36;
    let skel = &w[base..base + 56];
    let bones_layout = &w[base + 56..base + 200];
    let drives_layout = &w[base + 310..base + 517];
    let drive_attrs = &w[base + 531..base + 552];
    assert_eq!(w.len(), base + 552, "unexpected S3SKEL04 payload length");

    let sizes: [Vector3; 24] = std::array::from_fn(|i| {
        let b = bone(i); Vector3::new(f(b[8]), f(b[9]), f(b[10]))
    });
    let bone_settings: [BoneSettings; 24] = std::array::from_fn(|i| {
        let d = &bones_layout[BONE_OFFSETS[i] / 4..BONE_OFFSETS[i] / 4 + 6];
        BoneSettings { mass_factor: f(d[0]), ragdoll_mass_factor: f(d[1]),
            has_collision: d[2] >> 24 != 0, use_root_drive: (d[2] >> 16) & 255 != 0,
            volume_type: d[3], volume_scalar: f(d[4]), num_parents: d[5] }
    });
    let scalar_base = base + 56 + 144 + 110 + 207 + 8;
    let external = &w[scalar_base..scalar_base + 4];
    let body_settings = SkeletonBodySettings {
        density: f(skel[180 / 4]), root_radius: f(skel[152 / 4]),
        root_half_length: f(skel[156 / 4]), capsule_radius_scalar: f(external[0]),
        capsule_length_scalar: f(skel[220 / 4]), ragdoll_inverse_mass_factor: f(external[1]),
        inertia_multiply_type: external[2], inertia_factor: f(external[3]),
    };
    let definition = SkeletonBodyDefinition::new(sizes, bone_settings, body_settings, None)
        .expect("skeleton body definition");

    let mut rig = [[[0.0f32; 4]; 4]; 24];
    let rig_text = fs::read_to_string(&args[2]).expect("read rig");
    let mut lines = rig_text.lines();
    assert_eq!(lines.next(), Some("S3RIG01"));
    assert_eq!(lines.next(), Some("REFERENCE RIG_TPOSE"));
    let rig_source = source_hash(lines.next().unwrap_or(""));
    let mut rig_seen = [false; 24];
    for line in lines {
        let t: Vec<_> = line.split_whitespace().collect();
        if t.is_empty() { continue; }
        assert_eq!(t.len(), 20, "malformed rig PART record");
        assert_eq!(t[0], "PART");
        let part: usize = t[1].parse().unwrap();
        assert!(part < 24 && !rig_seen[part], "duplicate or invalid rig PART");
        rig_seen[part] = true;
        assert_eq!(t[2], profile_names[part], "rig bone name differs from profile");
        for k in 0..16 { rig[part][k / 4][k % 4] = f(u32::from_str_radix(t[4 + k], 16).unwrap()); }
    }
    assert!(rig_seen.iter().all(|v| *v), "missing rig PART record");
    let mut parents = [None; 24];
    let mut parent_seen = [false; 24];
    let parent_text = fs::read_to_string(&args[3]).expect("read parents");
    let mut lines = parent_text.lines();
    assert_eq!(lines.next(), Some("S3PAREN01"));
    let parent_source = source_hash(lines.next().unwrap_or(""));
    assert_eq!(rig_source, parent_source, "rig/parent SOURCE hash mismatch");
    for line in lines {
        let t: Vec<_> = line.split_whitespace().collect();
        if t.is_empty() { continue; }
        assert_eq!(t.len(), 4, "malformed parent PART record");
        assert_eq!(t[0], "PART");
        let part: usize = t[1].parse().unwrap();
        assert!(part < 24 && !parent_seen[part]);
        parent_seen[part] = true;
        assert_eq!(t[2], profile_names[part], "parent bone name differs from profile");
        let p: i32 = t[3].parse().unwrap();
        assert!((-1..24).contains(&p), "parent index outside skeleton");
        if p >= 0 { parents[part] = Some(p as usize); }
    }
    assert!(parent_seen.iter().all(|v| *v), "missing physical parent record");
    assert!(parents[0].is_none() && parents[23].is_none(), "drive roots 0 and 23 must have no parent");
    assert!((1..23).all(|part| parents[part].is_some()), "drive child is missing a parent");
    for start in 0..24 {
        let mut seen_path = [false; 24];
        let mut part = Some(start);
        while let Some(current) = part {
            assert!(!seen_path[current], "cyclic physical parent hierarchy");
            seen_path[current] = true;
            part = parents[current];
        }
    }

    let physics: [[[f32; 4]; 4]; 24] = std::array::from_fn(|i| {
        let b = bone(i);
        physics_bone_frame(std::array::from_fn(|k| f(b[12 + k])),
            std::array::from_fn(|k| f(b[16 + k])))
    });
    let indices = std::array::from_fn(|i| i);
    let mapped = map_animation_parts(&rig, &indices, &physics).expect("map authored rig pose");
    // Use the engine's affine identity verbatim; its translation W lane is 0.
    let identity: AnimationPartTransform = IDENTITY;
    let simulation = RetailSimulationStep::fixed_60_hz(0, 0.0, Vector3::ZERO);
    let body = SkeletonBody::new(definition, &mapped, identity, simulation);

    let local_words = &w[base + 517..base + 521];
    let root_words = &w[base + 521..base + 525];
    let animation = |a: &[u32]| AnimationDriveSettings {
        linear_strength: f(a[0]), linear_displacement: f(a[1]),
        angular_strength: f(a[2]), angular_displacement: f(a[3]),
    };
    let transition = |offset: usize| DriveInterpolation {
        spring: [f(drive_attrs[offset]), f(drive_attrs[offset + 1])],
        strength: [f(drive_attrs[offset + 2]), f(drive_attrs[offset + 3])],
        damping: [f(drive_attrs[offset + 4]), f(drive_attrs[offset + 5])],
    };
    let bone_drive = BoneDriveSettings {
        animation: [animation(local_words), animation(root_words)],
        collision_soft_displacement: f(drive_attrs[1]), collision_soft_strength: f(drive_attrs[2]),
        ragdoll_soft_displacement: f(drive_attrs[3]), ragdoll_soft_strength: f(drive_attrs[4]),
        transition_linear: transition(5), transition_angular: transition(11),
        transition_calls: f(drive_attrs[17]),
    };
    let mut collision_strength = [[0.0f32; 2]; 24];
    for part in 1..24 {
        let d = &drives_layout[DRIVE_OFFSETS[part - 1] / 4..];
        collision_strength[part] = [f(d[5]) * f(drive_attrs[0]), f(d[6]) * f(drive_attrs[0])];
    }
    let settings = SkeletonDriveSettings {
        bone: bone_drive, enabled: drive_attrs[18] >> 24 != 0,
        strength: [f(drive_attrs[19]), f(drive_attrs[20])], collision_strength,
    };
    let mut drives = SkeletonDrives::new(&rig, &mapped, &parents, body.animation_to_world,
        identity, simulation, settings).expect("skeleton drives");

    let dump_stage = |stage: usize, drives: &mut SkeletonDrives| {
        for target in 0..TARGET_COUNT {
            emit(stage, target, drives.targets.frames[target], drives.targets.dynamics[target]);
            if stage == 0 { emit_target(target, drives.targets.bodies[target]); }
        }
        for part in 1..23 {
            let b = drives.bones[part].as_ref().expect("eligible bone");
            for channel in 0..2 {
                let flat_index = 4 + 2 * (part - 1) + channel;
                emit(stage, flat_index, b.frames[channel], b.dynamics.channels[channel]);
            }
        }
    };
    dump_stage(0, &mut drives);
    drives.update(&mapped, false, 1.0);
    dump_stage(1, &mut drives);
    drives.update(&mapped, true, 0.25);
    dump_stage(2, &mut drives);

    for mode in 0..=5 {
        let mut dynamics = BoneDriveDynamics::default();
        dynamics.mode = mode;
        for call in 0..6 {
            let channel = call % 2;
            let strength = if channel == 0 { 0.75 } else { 0.25 };
            dynamics.enable(channel, strength, bone_drive);
            let active = u32::from(dynamics.transition_active);
            println!("SKATER_DYNAMICS {mode} {call} {:08x} {:08x} {}",
                dynamics.transition_counter.to_bits(), active, fmt(&params(dynamics.channels[channel])));
        }
    }
}
