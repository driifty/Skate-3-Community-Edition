//! Offline checker: unchanged Skate 3 Rust `SkeletonBody::new` (Reset 82BD9990)
//! on the private S3SKEL02 profile and S3RIG01 rig pose, at the same test spawn
//! as skate3_skater_spawn_tests --stock. Prints SKATER_SPAWN lines in the same
//! word order (quaternion, position, basis rows, inertia cache). Not Xbox evidence.
use skate_core::math::Vector3;
use skate_core::physics::rigid_body::RetailSimulationStep;
use skate_core::physics::skeleton_animation_record::{map_animation_parts, physics_bone_frame};
use skate_core::physics::skeleton_body::{BoneSettings, SkeletonBody, SkeletonBodyDefinition, SkeletonBodySettings};
use std::{env, fs};
const OFFSETS: [usize; 24] = [96, 312, 336, 456, 480, 528, 408, 216, 240, 288, 168, 0,
    24, 48, 72, 384, 504, 432, 360, 144, 264, 192, 120, 552];
fn main() {
    let args: Vec<_> = env::args_os().collect();
    if args.len() != 3 { eprintln!("Usage: skate3-skater-spawn-reference PROFILE RIG"); std::process::exit(2); }
    let b = fs::read(&args[1]).expect("read profile");
    assert!(&b[..8] == b"S3SKEL02");
    let w: Vec<u32> = b[8..].chunks_exact(4).map(|x| u32::from_le_bytes(x.try_into().unwrap())).collect();
    let bone = |i: usize| &w[1 + i * 36 + 8..1 + i * 36 + 36];
    let base = 1 + 24 * 36;
    let skel = &w[base..base + 56];
    let bones_layout = &w[base + 56..base + 200];
    let scalars = &w[base + 56 + 144 + 110 + 207 + 8..];
    let f = |x: u32| f32::from_bits(x);
    let sizes: [Vector3; 24] = std::array::from_fn(|i| { let r = bone(i); Vector3::new(f(r[8]), f(r[9]), f(r[10])) });
    let settings: [BoneSettings; 24] = std::array::from_fn(|i| {
        let d = &bones_layout[OFFSETS[i] / 4..OFFSETS[i] / 4 + 6];
        BoneSettings { mass_factor: f(d[0]), ragdoll_mass_factor: f(d[1]), has_collision: d[2] >> 24 != 0,
            use_root_drive: (d[2] >> 16) & 255 != 0, volume_type: d[3], volume_scalar: f(d[4]), num_parents: d[5] }
    });
    let body = SkeletonBodySettings { density: f(skel[180 / 4]), root_radius: f(skel[152 / 4]),
        root_half_length: f(skel[156 / 4]), capsule_radius_scalar: f(scalars[0]),
        capsule_length_scalar: f(skel[220 / 4]), ragdoll_inverse_mass_factor: f(scalars[1]),
        inertia_multiply_type: scalars[2], inertia_factor: f(scalars[3]) };
    let def = SkeletonBodyDefinition::new(sizes, settings, body, None).expect("definition");
    let physics: [[[f32; 4]; 4]; 24] = std::array::from_fn(|i| { let r = bone(i);
        physics_bone_frame([f(r[12]), f(r[13]), f(r[14]), f(r[15])], [f(r[16]), f(r[17]), f(r[18]), f(r[19])]) });
    let text = fs::read_to_string(&args[2]).expect("read rig");
    let mut lines = text.lines();
    assert_eq!(lines.next(), Some("S3RIG01"));
    assert_eq!(lines.next(), Some("REFERENCE RIG_TPOSE"));
    lines.next();
    let mut rig = vec![[[0f32; 4]; 4]; 24];
    for line in lines {
        let t: Vec<&str> = line.split_whitespace().collect();
        let part: usize = t[1].parse().unwrap();
        for k in 0..16 { rig[part][k / 4][k % 4] = f(u32::from_str_radix(t[4 + k], 16).unwrap()); }
    }
    let indices: [usize; 24] = std::array::from_fn(|i| i);
    let mapped = map_animation_parts(&rig, &indices, &physics).unwrap();
    let spawn = [[0.0, 0.0, -1.0, 0.0], [0.0, 1.0, 0.0, 0.0], [1.0, 0.0, 0.0, 0.0], [1.0, 0.5, -2.0, 1.0]];
    let simulation = RetailSimulationStep::fixed_60_hz(0, 0.0, Vector3::new(0.0, 0.0, 0.0));
    let s = SkeletonBody::new(def, &mapped, spawn, simulation);
    for (i, b) in s.bodies().iter().enumerate() {
        let r = &b.rates; let q = r.orientation; let c = r.basis.columns; let m = r.world_inverse_inertia.columns;
        let words = [q.x, q.y, q.z, q.w, r.position.x, r.position.y, r.position.z,
            c[0][0], c[0][1], c[0][2], c[1][0], c[1][1], c[1][2], c[2][0], c[2][1], c[2][2],
            m[0][0], m[0][1], m[0][2], b.inertia.inverse_mass, m[2][2], m[1][1], m[1][2]];
        let hex: Vec<String> = words.iter().map(|v| format!("{:08x}", v.to_bits())).collect();
        println!("SKATER_SPAWN {i} {}", hex.join(" "));
    }
}
