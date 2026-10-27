// Rust reference for the camera fat-line triangle query: skate-core's triangle_segment on seeded random cases.
// Usage: sweep-reference OUT.txt [CASES]   line: hit fraction px py pz nx ny nz | v0 v1 v2 start direction radius (hex f32 words)
use skate_core::math::Vector3;
use skate_core::physics::triangle_query::{TriangleLineHit, triangle_segment};

struct Lcg(u64);
impl Lcg {
    fn next(&mut self) -> f32 {
        self.0 = self.0.wrapping_mul(6364136223846793005).wrapping_add(1442695040888963407);
        ((self.0 >> 40) as f32) / 16777216.0
    }
    fn range(&mut self, lo: f32, hi: f32) -> f32 { lo + (hi - lo) * self.next() }
    fn vec(&mut self, scale: f32) -> Vector3 { Vector3::new(self.range(-scale, scale), self.range(-scale, scale), self.range(-scale, scale)) }
}
fn words(v: Vector3) -> String { format!("{:08x} {:08x} {:08x}", v.x.to_bits(), v.y.to_bits(), v.z.to_bits()) }

fn main() {
    let args: Vec<String> = std::env::args().collect();
    let cases: usize = args.get(2).and_then(|v| v.parse().ok()).unwrap_or(40000);
    let mut rng = Lcg(0x5eed_1234_abcd_9876);
    let mut out = String::new();
    for i in 0..cases {
        let a = rng.vec(3.0);
        let b = Vector3::new(a.x + rng.range(-3.0, 3.0), a.y + rng.range(-3.0, 3.0), a.z + rng.range(-3.0, 3.0));
        let c = Vector3::new(a.x + rng.range(-3.0, 3.0), a.y + rng.range(-3.0, 3.0), a.z + rng.range(-3.0, 3.0));
        let centroid = Vector3::new((a.x + b.x + c.x) / 3.0, (a.y + b.y + c.y) / 3.0, (a.z + b.z + c.z) / 3.0);
        let start = Vector3::new(centroid.x + rng.range(-2.5, 2.5), centroid.y + rng.range(-2.5, 2.5), centroid.z + rng.range(-2.5, 2.5));
        let toward = rng.range(0.4, 2.5);
        let noise = rng.vec(0.8);
        let direction = Vector3::new((centroid.x - start.x) * toward + noise.x, (centroid.y - start.y) * toward + noise.y, (centroid.z - start.z) * toward + noise.z);
        let radius = if i % 4 == 0 { 0.0 } else { rng.range(0.0, 0.6) };
        let mut hit = TriangleLineHit { position: Vector3::ZERO, normal: Vector3::ZERO, fraction: 0.0, volume_parameter: [0.0; 3] };
        let got = triangle_segment(&mut hit, start, direction, [a, b, c], radius, 0.0);
        out += &format!("{} {:08x} {} {} | {} {} {} {} {} {:08x}\n", u8::from(got), hit.fraction.to_bits(), words(hit.position), words(hit.normal),
            words(a), words(b), words(c), words(start), words(direction), radius.to_bits());
    }
    std::fs::write(&args[1], out).unwrap();
}
