//! Read-only export of stock ollie clip poses for the C++ deck lab: per decoded
//! frame, the skeleton centre of mass (24 physics parts, box-volume weights) and
//! the board part (part 0) transform, in animation space AFTER RIG_TPOSE add.
//! No axis flip or COM-height correction. Neutral posture, head_has_hat=false.
//! Uses the unchanged
//! Skate 3 Rust skate-data/skate-core as reference DECODERS (not TU3-verified).
//! Output S3POSE03 (private), 60 Hz samples (TU3 frame selection/blend), floats as raw hex bits:
//!   CLIP <name> <fps> <frame count>
//!   FRAME <com x y z> <board part rows: 3x3 basis then translation, 12 words>
//!   PARTS <24 mapped physical parts x 16 words: rows X, Y, Z, translation>
use skate_core::animation::output::{Sqt, compose_hierarchy_in_place, sqt_to_matrix};
use skate_core::math::Vector3;
use skate_core::animation::pose_add;
use skate_core::animation::pose_sample::{sample_key_vbr, select_frames};
use skate_core::physics::skeleton_animation_record::{SkeletonAnimationMasses, map_animation_parts, physics_bone_frame};
use skate_data::animation_banks::AnimationBanks;
use skate_data::animation_frames::AnimationFrames;
use skate_data::collections::Collections;
use skate_data::physics_skeleton::PhysicsSkeleton;
use std::fmt::Write;
fn main() {
    let args: Vec<String> = std::env::args().collect();
    if args.len() < 4 { eprintln!("Usage: ollie-pose-export ASSET_ROOT NEW_OUT CLIP..."); std::process::exit(2); }
    if std::path::Path::new(&args[2]).exists() { eprintln!("Refusing existing output"); std::process::exit(1); }
    let root = std::path::Path::new(&args[1]);
    let banks = AnimationBanks::load(root).unwrap();
    let frames = AnimationFrames::from_banks(&banks).unwrap();
    if args[3] == "--list" { // clip names containing a filter word (args[4..])
        for name in frames.clip_names() { if args[4..].iter().any(|f| name.contains(f.as_str())) { println!("{name}"); } }
        return;
    }
    let data = Collections::load(root).unwrap();
    let skeleton = PhysicsSkeleton::load(&root.join("private/stock/physics-skeletons.json"), &frames.source_sha256, "PHYS_TPOSE").unwrap();
    assert_eq!(skeleton.bones.len(), 24);
    assert!(skeleton.bones[0].name.eq_ignore_ascii_case("Skateboard_Root"),"part0 must be the board");
    let lookup = |name: &str| frames.bone_names.iter().position(|n| n.eq_ignore_ascii_case(name)).expect("bone");
    let mut bone_indices = [0usize; 24];
    let mut physics_frames = [[[0f32; 4]; 4]; 24];
    let mut sizes = [Vector3::ZERO; 24];
    let mut shapes = [0u32; 24];
    for (part, bone) in skeleton.bones.iter().enumerate() {
        bone_indices[part] = lookup(&bone.name);
        let translation = std::array::from_fn(|i| f32::from_bits(bone.words[16 + i]));
        physics_frames[part] = physics_bone_frame(bone.rotation(), translation);
        let [x, y, z] = bone.size();
        sizes[part] = Vector3::new(x, y, z);
        shapes[part] = data.words::<6>("physics_skeleton_bones", "default", &format!("PART_{}", bone.name)).unwrap()[3];
    }
    // EXPLICIT: stock skater without a hat (head_has_hat=false).
    let masses = SkeletonAnimationMasses::from_bone_data(sizes, shapes, false);
    let bind = frames.named_pose("RIG_TPOSE").expect("required AddBindPose RIG_TPOSE");
    assert_eq!(bind.samples.len(), frames.parents.len());
    let mut out = format!("S3POSE03\nREFERENCE RIG_TPOSE\nSOURCE {}\n",frames.source_sha256);
    for name in &args[3..] {
        let clip = frames.clip(name).unwrap();
        // 60 Hz samples through TU3 frame selection 82D20788 (blend enabled,
        // zero truncation) and VBR two-key interpolation 82D1DE08, as ported in
        // skate-core pose_sample; one sample per fixed physics tick.
        let fps = f32::from_bits(clip.fps_bits);
        let count = clip.frames.len();
        let samples = (((count - 1) as f32 / fps) * 60.0).floor() as usize + 1;
        writeln!(out, "CLIP {} {:08x} {}", name, 60f32.to_bits(), samples).unwrap();
        let to_sqt = |w: &[u32; 10]| { let v = w.map(f32::from_bits);
            Sqt { scale: [v[0], v[1], v[2], 1.0], rotation: [v[3], v[4], v[5], v[6]], translation: [v[7], v[8], v[9], 1.0] } };
        for k in 0..samples {
            let selection = select_frames(k as f32 / 60.0, fps, count, true, 0.0).unwrap();
            let pose: Vec<Sqt> = (0..clip.frames[0].len()).map(|b| sample_key_vbr(to_sqt(&clip.frames[selection.first][b]),
                to_sqt(&clip.frames[selection.second][b]), selection)).collect();
            let mut globals: Vec<_> = pose.into_iter().zip(&bind.samples).map(|(motion,w)| {
                let v=w.map(f32::from_bits);
                let reference=Sqt { scale:[v[0],v[1],v[2],1.0],rotation:[v[3],v[4],v[5],v[6]],translation:[v[7],v[8],v[9],1.0] };
                sqt_to_matrix(pose_add::add(motion,reference,true))
            }).collect();
            compose_hierarchy_in_place(globals.len() as i32, &frames.parents, 0, &mut globals).unwrap();
            let parts = map_animation_parts(&globals, &bone_indices, &physics_frames).unwrap();
            let mut com = [0f32; 4];
            for (part, weight) in parts.iter().zip(masses.fractional) { for lane in 0..4 { com[lane] = part[3][lane].mul_add(weight, com[lane]); } }
            let b = parts[0];
            let words: Vec<String> = [com[0], com[1], com[2], b[0][0], b[0][1], b[0][2], b[1][0], b[1][1], b[1][2], b[2][0], b[2][1], b[2][2], b[3][0], b[3][1], b[3][2]]
                .iter().map(|v| format!("{:08x}", v.to_bits())).collect();
            writeln!(out, "FRAME {}", words.join(" ")).unwrap();
            let parts_words: Vec<String> = parts.iter().flat_map(|m| m.iter().flatten()).map(|v| format!("{:08x}", v.to_bits())).collect();
            writeln!(out, "PARTS {}", parts_words.join(" ")).unwrap();
        }
    }
    std::fs::write(&args[2], out).unwrap();
    println!("Exported {} clips", args.len() - 3);
}
