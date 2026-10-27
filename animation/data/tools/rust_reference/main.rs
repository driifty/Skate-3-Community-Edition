//! Offline reference for the C++ animation data module (animation/data).
//! Runs the unchanged Skate 3 Rust skate-data APIs (AnimationBanks,
//! AnimationFrames::from_banks, AnimationMetadata) on the owned stock banks and
//! writes, for skate3_anim_data_tests --rust-parity:
//!   FRAMES.bin   every clip (clip_names order) and every named pose of both
//!                banks as raw decoded SQT words (little-endian binary);
//!   METADATA.txt per bank record: clip metadata and tree() result, raw bits.
//! Usage: anim-data-reference ASSET_ROOT NEW_FRAMES.bin NEW_METADATA.txt
use skate_data::{
    abin::RecordData,
    animation_banks::AnimationBanks,
    animation_frames::AnimationFrames,
    animation_metadata::TreeMetadata,
};
use std::{
    collections::BTreeSet,
    fmt::Write as _,
    io::{BufWriter, Write},
    path::Path,
};

struct Out<W: Write>(W);
impl<W: Write> Out<W> {
    fn bytes(&mut self, b: &[u8]) { self.0.write_all(b).expect("write"); }
    fn u8(&mut self, v: u8) { self.bytes(&[v]); }
    fn u32(&mut self, v: u32) { self.bytes(&v.to_le_bytes()); }
    fn i32(&mut self, v: i32) { self.bytes(&v.to_le_bytes()); }
    fn u64(&mut self, v: u64) { self.bytes(&v.to_le_bytes()); }
    fn str(&mut self, s: &str) { self.u32(s.len() as u32); self.bytes(s.as_bytes()); }
}

fn w(v: u32) -> String { format!("{v:08x}") }

fn main() {
    let args: Vec<String> = std::env::args().collect();
    if args.len() != 4 {
        eprintln!("Usage: anim-data-reference ASSET_ROOT NEW_FRAMES.bin NEW_METADATA.txt");
        std::process::exit(2);
    }
    for path in &args[2..] {
        if Path::new(path).exists() { eprintln!("Refusing existing output {path}"); std::process::exit(1); }
    }
    let start = std::time::Instant::now();
    let banks = AnimationBanks::load(Path::new(&args[1])).expect("banks");
    let frames = AnimationFrames::from_banks(&banks).expect("frames");
    let bones = frames.parents.len();

    let mut out = Out(BufWriter::new(std::fs::File::create(&args[2]).expect("create frames")));
    out.bytes(b"S3ANIMFR");
    out.u32(1);
    out.u32(banks.identities.len() as u32);
    for id in &banks.identities { out.str(id); }
    out.u32(bones as u32);
    for &p in &frames.parents { out.i32(p); }
    for &m in &frames.mirror_indices { out.i32(m); }
    out.u8(frames.has_trajectory as u8);
    for name in &frames.bone_names { out.str(name); }
    let names: Vec<String> = frames.clip_names().map(String::from).collect();
    out.u32(names.len() as u32);
    let mut words = 0u64;
    for name in &names {
        let bank = frames.clip_bank(name).expect("bank");
        let clip = frames.clip(name).expect(name);
        out.str(name);
        out.u32(bank as u32);
        out.u64(clip.source_offset);
        out.u32(clip.fps_bits);
        for &v in &clip.loop_translation_bits { out.u32(v); }
        for &v in &clip.loop_rotation_bits { out.u32(v); }
        out.u8(clip.channel_animation as u8);
        assert_eq!(clip.channel_weights.len(), bones);
        for &v in &clip.channel_weights { out.u32(v); }
        out.u32(clip.frames.len() as u32);
        for frame in &clip.frames {
            assert_eq!(frame.len(), bones);
            for sample in frame { for &v in sample { out.u32(v); } }
            words += (bones * 10) as u64;
        }
    }
    let mut poses = Vec::new();
    for (bank_index, bank) in banks.banks.iter().enumerate() {
        let mut seen = BTreeSet::new();
        for record in bank.records() {
            if matches!(record.data, RecordData::Pose(_)) && seen.insert(record.header.name.clone()) {
                poses.push((bank_index, record.header.name.clone()));
            }
        }
    }
    out.u32(poses.len() as u32);
    for (bank, name) in &poses {
        let pose = frames.named_pose_in(*bank, name).expect(name);
        out.u32(*bank as u32);
        out.str(name);
        out.u64(pose.source_offset);
        assert_eq!(pose.samples.len(), bones);
        for sample in &pose.samples { for &v in sample { out.u32(v); } }
        words += (bones * 10) as u64;
    }
    out.bytes(b"END!");
    out.0.flush().expect("flush");

    let metadata = banks.metadata().expect("metadata");
    let mut text = String::from("S3ANIMMETA01\n");
    for s in metadata.sources() {
        writeln!(text, "SOURCE {} {} {}", s.source_bank, s.source_sha256, s.source_bytes).unwrap();
    }
    writeln!(text, "CLIPCOUNT {}", metadata.clip_count()).unwrap();
    for (bank_index, bank) in banks.banks.iter().enumerate() {
        for record in bank.records() {
            let h = &record.header;
            let source = metadata.source_for(&h.name).map_or("-".to_string(), |s| s.source_bank.clone());
            writeln!(text, "REC {bank_index} {:x} {} {} {source}", h.offset, h.type_id, h.name).unwrap();
            if matches!(record.data, RecordData::Clip(_)) {
                let c = metadata.clip(&h.name).expect("clip metadata");
                writeln!(text, "CLIP {} {:x} {} {} {} {} {}", c.name, c.source_offset, w(c.fps_bits),
                    w(c.frames_bits), w(c.base_speed_bits), w(c.flags_word), c.attributes.len()).unwrap();
                for a in &c.attributes {
                    let mut line = vec!["ATTR".to_string(), a.name.clone(), a.type_id.to_string(), w(a.begin_bits),
                        w(a.end_bits), format!("{:x}", a.source_offset), a.payload_words.len().to_string()];
                    line.extend(a.payload_words.iter().map(|&v| w(v)));
                    writeln!(text, "{}", line.join(" ")).unwrap();
                }
            }
            if !matches!(record.data, RecordData::Clip(_) | RecordData::Opaque) { continue; }
            match metadata.tree(&h.name) {
                Ok(TreeMetadata::Clip(c)) => writeln!(text, "TREE CLIP {} {:x}", c.name, c.source_offset).unwrap(),
                Ok(TreeMetadata::BlendSpace(b)) => {
                    let mut line = vec!["TREE".into(), "BLEND".into(), b.name.clone(), format!("{:x}", b.source_offset),
                        "P".into(), b.parameters.len().to_string()];
                    line.extend(b.parameters.iter().cloned());
                    line.push("C".into());
                    line.push(b.children.len().to_string());
                    line.extend(b.children.iter().cloned());
                    line.push("S".into());
                    line.push(b.simplexes.len().to_string());
                    writeln!(text, "{}", line.join(" ")).unwrap();
                    for s in &b.simplexes {
                        let rows = |rows: &Vec<Vec<u32>>| rows.iter()
                            .map(|r| r.iter().map(|&v| w(v)).collect::<Vec<_>>().join(","))
                            .collect::<Vec<_>>();
                        let mut line = vec!["SIMPLEX".to_string(), "K".into()];
                        line.extend(s.children.iter().map(|c| c.to_string()));
                        line.push("V".into());
                        line.extend(rows(&s.vertex_bits));
                        line.push("N".into());
                        line.extend(rows(&s.normal_bits));
                        line.push("SC".into());
                        line.extend(s.scale_bits.iter().map(|&v| w(v)));
                        writeln!(text, "{}", line.join(" ")).unwrap();
                    }
                }
                Ok(TreeMetadata::PhaseBlend(p)) => {
                    let mut line = vec!["TREE".into(), "PHASE".into(), p.name.clone(), format!("{:x}", p.source_offset),
                        p.parameter.clone(), p.children.len().to_string()];
                    line.extend(p.children.iter().cloned());
                    writeln!(text, "{}", line.join(" ")).unwrap();
                }
                Ok(TreeMetadata::Selector(s)) => {
                    let mut line = vec!["TREE".into(), "SELECTOR".into(), s.name.clone(), format!("{:x}", s.source_offset),
                        s.parameter.clone(), s.default.clone(), s.children.len().to_string()];
                    line.extend(s.children.iter().cloned());
                    line.push("VALUES".into());
                    line.extend(s.values.iter().cloned());
                    writeln!(text, "{}", line.join(" ")).unwrap();
                }
                Ok(TreeMetadata::SelectionSpace(s)) => {
                    writeln!(text, "TREE SELSPACE {} {:x} {} {}", s.name, s.source_offset, s.parameters.len(),
                        s.candidates.len()).unwrap();
                    for p in &s.parameters {
                        writeln!(text, "SP {} {} {} {} {}", p.name, p.mode, w(p.weight_bits), w(p.minimum_bits),
                            w(p.maximum_bits)).unwrap();
                    }
                    for c in &s.candidates {
                        let mut line = vec!["CAND".to_string(), c.child.clone()];
                        line.extend(c.value_bits.iter().map(|&v| w(v)));
                        writeln!(text, "{}", line.join(" ")).unwrap();
                    }
                }
                Err(e) => writeln!(text, "TREEERR {e}").unwrap(),
            }
        }
    }
    std::fs::write(&args[3], text).expect("write metadata");
    println!("Wrote {} clips, {} poses, {words} SQT words in {:.1}s", names.len(), poses.len(),
        start.elapsed().as_secs_f64());
}
