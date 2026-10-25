use skate_core::physics::{mass::*,drive_frames::*,joint_records::*,drive_parameters::*,truck_frames::*};
use std::{env,fs};
fn main(){
    let args:Vec<_>=env::args_os().collect();let input=fs::read(&args[1]).unwrap();assert_eq!(input.len()%108,0);let mut out=Vec::<u32>::new();
    for row in input.chunks_exact(108){let w:Vec<u32>=row.chunks_exact(4).map(|x|u32::from_le_bytes(x.try_into().unwrap())).collect();let f=|i|f32::from_bits(w[i]);
        let joints=joint_records(RetailJointSettings{truck_twist_limit_degrees:f(6),truck_twist_angle_degrees:f(7),wheel_swing_limit_degrees:f(8)});
        for j in joints{out.extend([j.definition_body_0.index() as u32,j.definition_body_1.index() as u32]);out.extend(j.parameters.words);out.extend(j.frames.words);}
        let poses=authored_body_transforms(AuthoredTransformInputs{deck_mid_length:f(0),wheel_x_distance:f(1),truck_z_position_front:f(2),truck_z_position_back:f(3),truck_y_position:f(4)});
        let wheel=wheel_mass_properties(WheelMassSettings{radius:f(9),mass:f(10),mass_factor:f(11)}).dynamics;
        let truck=truck_mass_properties(TruckMassSettings{wheel_radius:f(9),wheel_x_distance:f(1),mass_factor:f(11),radius_scalar:f(13),half_height_scalar:f(14),mass:f(12)}).dynamics;
        for (i,pose) in poses.into_iter().enumerate(){for axis in pose.basis.columns{out.extend([axis[0],axis[1],axis[2],0.].map(f32::to_bits));}out.extend([pose.translation.x,pose.translation.y,pose.translation.z,0.].map(f32::to_bits));let q=retail_quaternion_from_basis(pose.basis);out.extend([q.x,q.y,q.z,q.w].map(f32::to_bits));
            if i<6{let m=if i<4{wheel}else{truck};out.extend([m.inverse_tensor.x,m.inverse_tensor.y,m.inverse_tensor.z,0.,m.inverse_mass,m.spherical,m.maximum_linear_velocity,m.maximum_angular_velocity,m.linear_drag,m.angular_drag].map(f32::to_bits));}else{out.extend([0u32;10]);}}
        let base=calculate_truck_transforms(RetailTruckTransformInputs{deck_mid_length:f(0),truck_z_position_front:f(2),truck_z_position_back:f(3),truck_y_position:f(4),truck_rotation_axis_angle_degrees:f(5)});
        let frames=steering_drive_frames(base,[0.,0.]);let params=retail_truck_drive_dynamics(RetailTruckDriveSettings{use_linear_drives:w[16]!=0,use_hard_linear_drives:w[17]!=0,angular_displacement:f(18),angular_damping:f(19),angular_strength:f(20)});
        for (i,frame) in frames.into_iter().enumerate(){out.extend([4+i as u32,6]);for p in [params.linear,params.angular]{out.extend([p.spring_or_max_velocity.to_bits(),p.damping.to_bits(),p.max_strength.to_bits(),p.drive_type as u32]);}let raw:RetailDriveFramesRaw=frame.into();for p in [raw.body_a,raw.body_b]{out.extend(p.quaternion_lanes);out.extend(p.translation_lanes);}}
    }
    let bytes:Vec<u8>=out.into_iter().flat_map(u32::to_le_bytes).collect();fs::write(&args[2],bytes).unwrap();
}
