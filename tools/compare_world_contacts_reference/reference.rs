//! Harness only; all seven recovered arithmetic/producer/retention sources are unchanged.
#![allow(dead_code)]
mod math {
    #[derive(Clone,Copy,Debug,PartialEq)] pub struct Vector3 {pub x:f32,pub y:f32,pub z:f32}
    impl Vector3 {pub fn new(x:f32,y:f32,z:f32)->Self{Self{x,y,z}}}
}
mod physics {
    pub mod native_arithmetic; pub mod reciprocal_sqrt; pub mod contact;
    mod contact_layout; pub mod world_contact;
    pub fn encode(c:contact::RetailContact)->[u32;64]{contact_layout::encode(c)}
}
use std::{env,fs,io::Write};
use math::Vector3;
use physics::contact::{RetailContactBodyState as Body,RetailContactInput as Input};
use physics::world_contact::ContactBuffer;
fn read<const N:usize>(bytes:&[u8],at:&mut usize)->[u32;N]{std::array::from_fn(|_|{let x=u32::from_be_bytes(bytes[*at..*at+4].try_into().unwrap());*at+=4;x})}
fn vec(words:&[u32],offset:usize)->Vector3{Vector3::new(f32::from_bits(words[offset]),f32::from_bits(words[offset+1]),f32::from_bits(words[offset+2]))}
fn body(w:[u32;44],id:u32)->Body{Body{contact_body_id:id,center_of_mass:vec(&w,4),reaction_id:w[7],inverse_inertia_full:vec(&w,28),inverse_mass:f32::from_bits(w[31]),inverse_inertia_split:vec(&w,32),state:w[35],force_acceleration:vec(&w,36),kinetic_energy:f32::from_bits(w[39]),torque_acceleration:vec(&w,40),cool_down:w[43],linear_velocity:vec(&w,8),angular_velocity:vec(&w,12)}}
fn main()->Result<(),Box<dyn std::error::Error>>{
    let args:Vec<_>=env::args_os().collect();if args.len()!=3{return Err("Usage: reference INPUT NEW_OUTPUT".into());}
    let bytes=fs::read(&args[1])?;if &bytes[..8]!=b"SK3WCR01"{return Err("Bad corpus".into());}
    let mut at=8;let [count]=read(&bytes,&mut at);if bytes.len()!=12+count as usize*3314*4{return Err("Bad corpus length".into());}
    let mut out=fs::OpenOptions::new().write(true).create_new(true).open(&args[2])?;
    let mut write=|words:&[u32]|->Result<(),std::io::Error>{for x in words{out.write_all(&x.to_be_bytes())?;}Ok(())};
    for _ in 0..count{
        let s:[u32;8]=read(&bytes,&mut at);let records=std::array::from_fn(|_|read(&bytes,&mut at));
        let mut buffer=ContactBuffer{count:s[0],flushed:s[1],capacity:s[2],dropped:s[3],distance_squared_threshold:f32::from_bits(s[4]),allow_flush:s[5] as u8,deferred_reduction:s[6] as u8,full:s[7] as u8,records};
        let a:[u32;4]=read(&bytes,&mut at);let b:[u32;4]=read(&bytes,&mut at);let n:[u32;4]=read(&bytes,&mut at);
        let ba=body(read(&bytes,&mut at),read::<1>(&bytes,&mut at)[0]);let bb=body(read(&bytes,&mut at),read::<1>(&bytes,&mut at)[0]);
        let m:[u32;4]=read(&bytes,&mut at);
        let generated=physics::encode(physics::contact::generate_contact(Input{position_on_a:vec(&a,0),position_on_b:vec(&b,0),normal:vec(&n,0),static_friction:f32::from_bits(m[0]),dynamic_friction:f32::from_bits(m[1]),restitution:f32::from_bits(m[2]),tag:m[3]},ba,bb));
        let duplicate=buffer.count>0&&buffer.last_is_duplicate();if duplicate{buffer.count-=1;}
        let mut flushed=Vec::new();let mut sink=|r:&[[u32;64]]|flushed.extend_from_slice(r);
        let slot=buffer.allocate(&mut sink);if let Some(index)=slot{buffer.records[index]=generated;}
        buffer.flush(&mut sink);
        write(&[duplicate as u32,slot.map_or(u32::MAX,|x|x as u32),buffer.count,buffer.flushed,buffer.capacity,buffer.dropped,buffer.distance_squared_threshold.to_bits(),buffer.allow_flush as u32,buffer.deferred_reduction as u32,buffer.full as u32,flushed.len() as u32])?;
        write(&generated)?;for r in buffer.records{write(&r)?;}flushed.resize(51,[0;64]);for r in flushed{write(&r)?;}
    }
    Ok(())
}
