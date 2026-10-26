//! Unchanged Rust SkeletonJoints comparison; private S3SKEL03/S3RIG01/S3PAREN01.
use skate_core::physics::{skeleton_body::{JointBone,JointSettings,SkeletonJointSettings,SkeletonJoints},skeleton_animation_record::physics_bone_frame};
use std::{env,fs};
const OFFSETS:[usize;22]=[240,20,320,360,280,40,180,220,140,0,60,80,100,380,340,300,260,420,200,160,120,400];
fn main(){
 let args:Vec<_>=env::args().collect();assert_eq!(args.len(),4);
 let data=fs::read(&args[1]).unwrap();assert_eq!(&data[..8],b"S3SKEL03");
 let w:Vec<u32>=data[8..].chunks_exact(4).map(|b|u32::from_le_bytes(b.try_into().unwrap())).collect();
 let bone=|i:usize|&w[1+i*36+8..1+i*36+36];let base=1+24*36;
 let skel=&w[base..base+56];let settings=&w[base+200..base+310];let modes=&w[base+529..];let f=f32::from_bits;
 let mut initial=[[[0.0f32;4];4];24];
 for line in fs::read_to_string(&args[2]).unwrap().lines().skip(3){let t:Vec<_>=line.split_whitespace().collect();let i:usize=t[1].parse().unwrap();for k in 0..16{initial[i][k/4][k%4]=f(u32::from_str_radix(t[4+k],16).unwrap());}}
 let mut parents=[None;24];for line in fs::read_to_string(&args[3]).unwrap().lines().skip(2){let t:Vec<_>=line.split_whitespace().collect();let i:usize=t[1].parse().unwrap();let p:i32=t[3].parse().unwrap();if p>=0{parents[i]=Some(p as usize);}}
 let bones=std::array::from_fn(|i|{let b=bone(i);JointBone{parent_orientation:std::array::from_fn(|k|f(b[k])),joint_orientation:std::array::from_fn(|k|f(b[4+k])),volume_frame:physics_bone_frame(std::array::from_fn(|k|f(b[12+k])),std::array::from_fn(|k|f(b[16+k]))),swing_limit:f(b[21]),twist_limit:f(b[20])}});
 let config=std::array::from_fn(|i|{let s=&settings[OFFSETS[i]/4..];JointSettings{ball_joint:s[0]>>24!=0,swing_angle:f(s[1]),twist_angle:f(s[2]),swing_ragdoll:f(s[3]),twist_ragdoll:f(s[4])}});
 let global=SkeletonJointSettings{displacement_limit:std::array::from_fn(|k|f(skel[4+k])),twist_displacement_limit:f(skel[28]),swing_displacement_limit:f(skel[34]),enforce_swing_free:modes[0]>>24!=0,enforce_twist_free:modes[1]>>24!=0};
 let joints=SkeletonJoints::new(&initial,&parents,&bones,&config,global).unwrap();
 for (i,j) in joints.records.iter().enumerate(){print!("SKATER_JOINT {} {} {}",i,j.parent,j.child);for word in j.parameters.words.iter().chain(j.frames.words.iter()){print!(" {:08x}",word);}println!();}
}
