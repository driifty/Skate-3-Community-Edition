//! Offline Rust differential harness for native primitive assembly-pair probes.
//! Input is a stream of fixed 100-word little-endian records; output is one
//! fixed 132-word manifold record per input pair.
use skate_core::{
    math::{Basis3, Vector3},
    physics::{
        collision::Sphere,
        world_contact::{primitive_pair_contacts, ContactPrimitive, PrimitivePairSettings},
    },
};
use std::{env, fs, io::Write, path::Path};

const INPUT_WORDS: usize = 100;
const OUTPUT_WORDS: usize = 132;
const INPUT_BYTES: usize = INPUT_WORDS * 4;
const TYPE_WORD: usize = 36;

fn f(words: &[u32], index: usize) -> f32 { f32::from_bits(words[index]) }
fn vec3(words: &[u32], index: usize) -> Vector3 {
    Vector3::new(f(words, index), f(words, index + 1), f(words, index + 2))
}
fn primitive(words: &[u32]) -> ContactPrimitive {
    match words[TYPE_WORD] {
        1 => ContactPrimitive::Sphere(Sphere {
            center: vec3(words, 0),
            radius: f(words, 32),
        }),
        4 => ContactPrimitive::RoundedBox {
            center: vec3(words, 0),
            basis: Basis3 {
                columns: std::array::from_fn(|i| {
                    let at = 4 + i * 4;
                    [f(words, at), f(words, at + 1), f(words, at + 2)]
                }),
            },
            half_extents: vec3(words, 28),
            radius: f(words, 32),
        },
        other => panic!("unsupported GP type {other}; expected sphere(1) or box(4)"),
    }
}

fn main() {
    let args: Vec<_> = env::args_os().collect();
    if args.len() != 3 {
        eprintln!("Usage: assembly-pair-reference INPUT OUTPUT");
        std::process::exit(2);
    }
    let output_path = Path::new(&args[2]);
    assert!(!output_path.exists(), "refusing existing OUTPUT");
    let bytes = fs::read(&args[1]).expect("read INPUT");
    assert_eq!(bytes.len() % INPUT_BYTES, 0, "truncated INPUT record");

    let mut output = Vec::with_capacity(bytes.len() / INPUT_BYTES * OUTPUT_WORDS * 4);
    for record in bytes.chunks_exact(INPUT_BYTES) {
        let words: Vec<u32> = record.chunks_exact(4)
            .map(|b| u32::from_le_bytes(b.try_into().unwrap())).collect();
        assert_eq!(words.len(), INPUT_WORDS);
        assert!(words[97..].iter().all(|w| *w == 0), "reserved input words must be zero");
        let a = primitive(&words[..48]);
        let b = primitive(&words[48..96]);
        let settings = PrimitivePairSettings {
            padding_a: f(&words, 96),
            padding_b: 0.0,
            additional_padding: 0.0,
            edge_cos_bend_normal_threshold: f32::from_bits(0x3F7F_BE77),
            convexity_epsilon: f32::from_bits(0x3C23_D70A),
        };
        let mut row = [0u32; OUTPUT_WORDS];
        if let Some(manifold) = primitive_pair_contacts(a, b, settings) {
            row[0] = manifold.count as u32;
            row[1] = manifold.normal.x.to_bits();
            row[2] = manifold.normal.y.to_bits();
            row[3] = manifold.normal.z.to_bits();
            for i in 0..manifold.count {
                let at = 4 + i * 8;
                let pair = manifold.points[i];
                row[at..at + 4].copy_from_slice(&[
                    pair.a.x.to_bits(), pair.a.y.to_bits(), pair.a.z.to_bits(), 0,
                ]);
                row[at + 4..at + 8].copy_from_slice(&[
                    pair.b.x.to_bits(), pair.b.y.to_bits(), pair.b.z.to_bits(), 0,
                ]);
            }
        }
        for word in row { output.extend_from_slice(&word.to_le_bytes()); }
    }

    let mut file = fs::OpenOptions::new().write(true).create_new(true)
        .open(output_path).expect("create new OUTPUT");
    file.write_all(&output).expect("write OUTPUT");
}
