// Harness suffix: all physics/ sources are staged unchanged by the existing tool.
use std::{env,fs};
fn run()->Result<(),Box<dyn std::error::Error>>{
    let args:Vec<_>=env::args_os().collect();if args.len()!=3{return Err("Usage: reference INPUT NEW_OUTPUT".into());}
    if fs::metadata(&args[2]).is_ok(){return Err("Refusing existing output".into());}
    let bytes=fs::read(&args[1])?;if bytes.len()<12||&bytes[..8]!=b"SK3CAP01"{return Err("Bad capsule corpus".into());}
    let count=u32::from_be_bytes(bytes[8..12].try_into()?);if count>65536||bytes.len()!=12+count as usize*213*4{return Err("Bad length".into());}
    let mut output=Vec::new();
    for raw in bytes[12..].chunks_exact(213*4){
        let w:Vec<_>=raw.chunks_exact(4).map(|x|u32::from_be_bytes(x.try_into().unwrap())).collect();
        let gp:[u32;48]=w[..48].try_into()?;let direction:[u32;4]=w[48..52].try_into()?;
        if w[212]!=0x34000000{return Err("Reference uses fixed CRT normal threshold".into());}
        let mut feature:[u32;144]=w[52..196].try_into()?;let mut scratch:[u32;16]=w[196..212].try_into()?;
        physics::world_contact::capsule_maximum_feature(&gp,direction,&mut feature,&mut scratch);
        for x in feature.into_iter().chain(scratch){output.extend(x.to_be_bytes());}
        for batch in [false,true]{
            let mut interval=[0u32;12];
            if batch {physics::world_contact::project_directions(&gp,physics::world_contact::PrimitiveKind::Capsule,&[direction],std::slice::from_mut(&mut interval));}
            else {physics::world_contact::project_direction(&gp,physics::world_contact::PrimitiveKind::Capsule,direction,&mut interval);}
            for x in &interval[..8]{output.extend(x.to_be_bytes());}
        }
    }
    fs::write(&args[2],output)?;Ok(())
}
fn main(){if let Err(e)=run(){eprintln!("{e}");std::process::exit(1);}}
