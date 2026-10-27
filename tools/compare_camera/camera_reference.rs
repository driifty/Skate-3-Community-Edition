// Rust reference harness: runs skate-core's CameraMan (read-only dependency) on the shared scenario and prints the camera frame
// per tick. Usage: camera-reference SCENARIO.txt OUT.txt
use skate_core::camera::*;
use skate_core::point_graph::PointGraph;
use std::collections::{BTreeMap, HashMap};

const RADIANS: f32 = f32::from_bits(0x3c8efa35);
const STEP: f32 = f32::from_bits(0x3c888889);

struct Data { set: HashMap<String, Vec<u32>>, shots: BTreeMap<String, ShotDefinition>, scenarios: Vec<(String, Vec<Vec<f32>>)> }

fn hex(v: &str) -> Vec<u32> { v.split(',').filter(|s| !s.is_empty()).map(|s| u32::from_str_radix(s, 16).unwrap()).collect() }

impl Data {
    fn f(&self, class: &str, key: &str, field: &str) -> f32 {
        f32::from_bits(self.set.get(&format!("{class}/{key}/{field}")).unwrap_or_else(|| panic!("missing {class}/{key}/{field}"))[0])
    }
    fn words16(&self, class: &str, key: &str, field: &str) -> [f32; 16] {
        let w = self.set.get(&format!("{class}/{key}/{field}")).unwrap_or_else(|| panic!("missing {class}/{key}/{field}"));
        core::array::from_fn(|i| f32::from_bits(w[i]))
    }
    fn curve(&self, class: &str, key: &str, field: &str) -> PointGraph<8> {
        let v = self.words16(class, key, field);
        PointGraph { x: core::array::from_fn(|i| v[i]), y: core::array::from_fn(|i| v[i + 8]) }
    }
}

struct Shots(BTreeMap<String, ShotDefinition>);
impl ShotDatabase for Shots {
    fn load(&self, name: &str) -> Result<ShotDefinition, String> { self.0.get(&name.to_ascii_lowercase()).cloned().ok_or_else(|| format!("missing shot {name}")) }
}

fn parse(path: &str) -> Data {
    let text = std::fs::read_to_string(path).unwrap();
    let mut set = HashMap::new();
    let mut raw_shots: Vec<(String, HashMap<String, String>)> = Vec::new();
    let mut scenarios: Vec<(String, Vec<Vec<f32>>)> = Vec::new();
    for line in text.lines() {
        let mut it = line.split_whitespace();
        match it.next() {
            Some("SET") => { let k = it.next().unwrap().to_string(); set.insert(k, hex(it.next().unwrap())); }
            Some("SHOT") => {
                let name = it.next().unwrap().to_string();
                let m = it.filter_map(|t| t.split_once('=')).map(|(k, v)| (k.to_string(), v.to_string())).collect();
                raw_shots.push((name, m));
            }
            Some("SCN") => scenarios.push((it.next().unwrap().to_string(), Vec::new())),
            Some("T") => scenarios.last_mut().unwrap().1.push(it.map(|t| t.parse::<f32>().unwrap()).collect()),
            _ => {}
        }
    }
    let mut shots = BTreeMap::new();
    for (name, m) in &raw_shots {
        let w = |k: &str| -> Vec<u32> { hex(m.get(k).unwrap_or_else(|| panic!("shot {name} missing {k}"))) };
        let float = |k: &str| f32::from_bits(w(k)[0]);
        let word = |k: &str| w(k)[0];
        let boolean = |k: &str| u8::from(w(k)[0] & 0xff != 0);
        let child = |k: &str| -> Option<String> {
            m.get(k).and_then(|v| v.strip_prefix("REF:")).filter(|v| !v.is_empty()).map(|v| v.to_ascii_lowercase())
        };
        let shot = Shot {
            distance: float("PositionDistance"), lens_length: float("FramingLensLength"),
            smoothing: [float("SmoothingDirection"), float("SmoothingElevation"), float("SmoothingYaw"), float("SmoothingPitch")],
            reference_weights: [float("ReferenceWeightHead"), float("ReferenceWeightHips"), float("ReferenceWeightGrind"), float("ReferenceWeightCOM"),
                float("ReferenceWeightBoard"), float("ReferenceWeightTrajectory"), float("ReferenceWeightAnchor"), float("ReferenceWeightFeet"),
                float("ReferenceWeightDampedCOM"), float("Hash_D70C95EDC16A7DFC")],
            board_offset: float("ReferenceBoardOffset"), position_heading: float("PositionHeading") * RADIANS, position_elevation: float("PositionElevation") * RADIANS,
            framing: [float("FramingRoll") * RADIANS, float("FramingYaw") * RADIANS, float("FramingPitch") * RADIANS],
            follow_subject_in_air: boolean("OptionFollowSubjectInAir"), mirror_for_stance: boolean("OptionMirrorForStance"),
            snap_to_reference_point: boolean("OptionSnapToReferencePoint"), use_previous_shot: boolean("OptionUsePreviousShot"),
            use_drop_predictor: boolean("OptionUseDropPredictor"), use_free_camera_stick: boolean("OptionUseFreeCamStick"),
            avoidance_override: if m.contains_key("OptionAvoidanceOverride") { boolean("OptionAvoidanceOverride") } else { 0 },
            blur: float("FXBlurShot"), transition_blur: float("FXBlurTransition"), subject_opacity: float("FXSubjectOpacity"),
            collision_hint: word("OptionCollisionType"), anchor: word("OptionAnchor"), compass_north: word("OptionCompassNorth"),
            world_heading: float("WorldHeading") * RADIANS, ..Shot::new()
        };
        let def = ShotDefinition {
            name: name.to_ascii_lowercase(), shot_type: word("ShotType"), shot, transition_time: float("TransitionTime"), transition_units: word("TransitionTimeUnits"),
            children: [child("BlendShot1"), child("BlendShot2"), child("BlendShot3")],
            blend_points: [float("BlendPoint1"), float("BlendPoint2"), float("BlendPoint3")],
            blend_value: float("BlendValue"), blend_type: word("BlendType"), blend_smoothing: float("SmoothingBlendValue"),
        };
        shots.insert(def.name.clone(), def);
    }
    Data { set, shots, scenarios }
}

fn settings(d: &Data) -> (ManagerSettings, CompassSettings) {
    let angle = |key: &str| AngleTrackingSettings {
        speed_clamp_degrees: d.f("camera_tracker", key, "SpeedClamp"), acceleration_min_degrees: d.f("camera_tracker", key, "AccelerationClampMin"),
        acceleration_max_degrees: d.f("camera_tracker", key, "AccelerationClampMax"), delta_umbra_degrees: d.f("camera_tracker", key, "DeltaUmbra"),
        delta_penumbra_degrees: d.f("camera_tracker", key, "DeltaPenumbra"),
    };
    let rig = RigSettings {
        heading: angle("heading"), elevation: angle("elevation"),
        anchor: AnchorTrackingSettings {
            latch_curve: d.curve("camera_lag_profile", "push", "Curve"), input_curve: d.curve("camera_lag_profile", "pump", "Curve"),
            speed_clamp: d.f("camera", "subject_tracker", "SubjectTrackerMaxSpeed"), acceleration_clamp: d.f("camera", "subject_tracker", "SubjectTrackerMaxAcceleration"),
            latch_scale: d.f("camera_lag_profile", "push", "MaxSmoothing"), input_threshold: d.f("camera", "dynamics", "PumpingMinAcceleration"),
            input_scale: d.f("camera_lag_profile", "pump", "MaxSmoothing"),
        },
        avoidance: AvoidanceSettings {
            horizon: d.f("camera", "dynamics", "AvoidanceLookahead"), heading_smoothing: d.f("camera", "dynamics", "AvoidanceHeadingSmoothing"),
            elevation_smoothing: d.f("camera", "dynamics", "AvoidanceElevationSmoothing"), ease_out_time: d.f("camera", "dynamics", "AvoidanceEaseOut"),
            radius_padding: 0.1,
        },
        positioning: RigPositioningSettings {
            normal: DistanceTrackingSettings { speed_clamp: d.f("camera_tracker", "distance", "SpeedClamp"), smoothing: d.f("camera_tracker", "distance", "SmoothingConstant"), acceleration_clamp: d.f("camera_tracker", "distance", "AccelerationClampMax") },
            alternate: DistanceTrackingSettings { speed_clamp: d.f("camera_tracker", "distance", "FastSpeedClamp"), smoothing: d.f("camera_tracker", "distance", "Hash_E2D9D0FAAB8CB7F3"), acceleration_clamp: d.f("camera_tracker", "distance", "FastAccelerationClampMax") },
            minimum_distance: d.f("camera_positioner", "default", "MinDistance"), alternate_minimum_distance: d.f("camera_positioner", "default", "MinDistanceDuringWipeout"),
        },
        collision_hold_duration: d.f("camera", "dynamics", "CollisionInterpolationDuration"),
        normalization_threshold: [f32::from_bits(0x358637bd); 4],
    };
    let tracker = |key: &str| OrientationTrackerSettings {
        acceleration_min_degrees: d.f("camera_tracker", key, "AccelerationClampMin"), acceleration_max_degrees: d.f("camera_tracker", key, "AccelerationClampMax"),
        smoothing_min: d.f("camera_tracker", key, "SmoothingMin"), delta_umbra_degrees: d.f("camera_tracker", key, "DeltaUmbra"), delta_penumbra_degrees: d.f("camera_tracker", key, "DeltaPenumbra"),
    };
    let orientation = OrientationSettings {
        pan_umbra_degrees: d.f("camera", "rotation", "PanUmbra"), pan_penumbra_degrees: d.f("camera", "rotation", "PanPenumbra"),
        pan_smoothing_curve: d.curve("camera", "rotation", "PanSmoothingCurve"), pan_minimum_smoothing: d.f("camera", "rotation", "PanMinSmoothing"),
        pan: tracker("pan"), tilt: tracker("tilt"),
    };
    let matrix = |field: &str| -> [[f32; 4]; 4] { let w = d.words16("camera_shake", "default", field); core::array::from_fn(|r| core::array::from_fn(|c| w[r * 4 + c])) };
    let g = |field: &str| d.f("camera_shake", "default", field);
    let shake = ShakeSettings {
        amplitude_curve: matrix("AmplitudeCurve"), frequency_curve: matrix("FrequencyCurve"), impulse_magnitude: g("OneShotMagnitude"), impulse_minimum_velocity: g("OneShotMinVelocity"),
        impulse_maximum_velocity: g("OneShotMaxVelocity"), impulse_frequency: g("OneShotFrequency"), impulse_decay: g("OneShotDecay"), amplitude_minimum: g("AmplitudeMin"),
        amplitude_maximum: g("AmplitudeMax"), amplitude_top_speed: g("AmplitudeTopSkaterSpeed"), frequency_minimum: g("FrequencyMin"), frequency_maximum: g("FrequencyMax"),
        frequency_top_speed: g("FrequencyTopSkaterSpeed"), data_frames_per_second: g("DataFPS"), translation_multiplier: g("TranslationMultiplier"),
        rotation_multiplier: g("RotationMultiplier"), dutch_multiplier: g("DutchMultiplier"),
    };
    let ms = ManagerSettings {
        rig, orientation,
        framing: FrameSettings { maximum_pitch_degrees: d.f("camera", "dynamics", "MaxPitch"), roll_response: d.f("camera", "dynamics", "DutchInterpolationSpeed") },
        drop: DropSettings { minimum_test_distance: d.f("camera_droppredictor", "default", "MinTestDistance"), total_test_time: d.f("camera_droppredictor", "default", "TotalTestTime"),
            maximum_test_distance: d.f("camera_droppredictor", "default", "Hash_FB5A1024D47298A1"), maximum_drop_distance: d.f("camera_droppredictor", "default", "MaxDropDistance") },
        look: LookSettings { heading_offset_degrees: 0.0, heading_speed: 1.0, elevation_offset_degrees: 0.0, elevation_speed: 1.0 },
        shake, steering_threshold: d.f("camera", "dynamics", "TurningCentredDeadzone"),
    };
    let f = |field| d.f("camera_compass", "default", field);
    let cs = CompassSettings {
        heading_response: d.f("camera", "dynamics", "HeadingChangeResponseSpeed"), time_before_lineup: f("TimeBeforeAutoLineup"), lineup_speed: f("AutoLineupSpeed"),
        minimum_deadzone_speed: f("MinDeadzoneSpeed"), maximum_deadzone_speed: f("MaxDeadzoneSpeed"), maximum_deadzone_size: f("MaxDeadzoneSize"), deadzone_smoothing: f("DeadzoneSizeSmoothing"),
    };
    (ms, cs)
}

// The stock trajectory request (skate-game trajectory.rs) over the shared world; gravity applies when the evaluator asks for acceleration.
struct NoPath { ready: bool, time: f32 }
impl TrajectoryCollisionRequest for NoPath {
    fn submit(&mut self, path: PredictionPath, _: u32, acceleration_flag: u8) {
        let query = TrajectoryQuery {
            position: path.position, velocity: path.velocity,
            gravity: if acceleration_flag != 0 { [0.0, -9.8, 0.0, 0.0] } else { [0.0; 4] },
            duration: path.horizon, radius: path.radius, start_error: 1.0, end_error: 1.0,
        };
        self.ready = false;
        self.time = query.collision_time(|s, e, _| Ok::<_, String>(world_hit(s, e).map(|h| h.1))).unwrap();
        self.ready = true;
    }
    fn is_ready(&mut self) -> bool { self.ready }
    fn collision_time(&mut self) -> f32 { self.time }
}
struct NoMoving;
impl MovingObstacleProvider for NoMoving { fn collect(&mut self, _: [f32; 4], _: [f32; 4], _: f32, _: &mut [PathObstacle; 50]) -> usize { 0 } }
// The shared test world (the C++ comparer implements the same function): a floor at -0.1 m that drops to -4.1 m beyond z = 40 (floor chosen by the
// line end z) and a half wall at z = -43 that exists only for x <= -0.4 and y > -1. The nearest crossing of a line wins; radius is ignored.
fn world_hit(a: [f32; 4], b: [f32; 4]) -> Option<(f32, [f32; 4], [f32; 4])> {
    let mut best: Option<(f32, [f32; 4], [f32; 4])> = None;
    let lerp = |f: f32| -> [f32; 4] { core::array::from_fn(|i| a[i] + (b[i] - a[i]) * f) };
    let floor = if b[2] >= 40.0 { -4.1 } else { -0.1 };
    if a[1] > floor && b[1] < floor {
        let f = (a[1] - floor) / (a[1] - b[1]);
        best = Some((f, lerp(f), [0.0, 1.0, 0.0, 0.0]));
    }
    if (a[2] + 43.0) * (b[2] + 43.0) < 0.0 {
        let f = (a[2] + 43.0) / (a[2] - b[2]);
        let p = lerp(f);
        if p[0] <= -0.4 && p[1] > -1.0 && best.map_or(true, |(g, _, _)| f < g) {
            best = Some((f, p, [0.0, 0.0, if a[2] < -43.0 { -1.0 } else { 1.0 }, 0.0]));
        }
    }
    best
}
struct NoCollision { last: [FatLine; 6] }
fn floor_hit(line: &FatLine) -> FatLineResult {
    match world_hit(line.start, line.end) {
        Some((fraction, position, normal)) => FatLineResult { position, normal, fraction, hit: 1, surface: 0 },
        None => FatLineResult { position: [0.0; 4], normal: [0.0; 4], fraction: 1.0, hit: 0, surface: 0 },
    }
}
impl PositionerCollisionProvider for NoCollision {
    fn submit(&mut self, lines: [FatLine; 6], _: u32) { self.last = lines; }
    fn results(&mut self) -> [FatLineResult; 6] { core::array::from_fn(|i| floor_hit(&self.last[i])) }
}
impl DropCollisionProvider for NoCollision {
    fn query(&mut self, lines: [FatLine; 10], _: u32) -> Result<[FatLineResult; 10], String> { Ok(core::array::from_fn(|i| floor_hit(&lines[i]))) }
}

fn v4(t: &[f32], i: usize) -> [f32; 4] { [t[i], t[i + 1], t[i + 2], 0.0] }

struct Choice { state: &'static str, shot: &'static str, incoming: f32, outgoing: f32 }
fn choose(m: &CameraMan, s: &ManagerSubject, preparing: bool, manual: bool) -> Choice {
    let air_time = s.valid_trajectory_duration();
    let f = &m.rig.fields;
    let on_ground = f.height_mode == 0;
    let grinding = f.height_mode == 2;
    let was_grinding = f.previous_height_mode == 2;
    let reentry = m.state.flags & 0x10 != 0;
    let launch = m.state.launch_incline * 57.29578;
    if air_time > 0.1 && !on_ground && !grinding {
        if m.state.landing_height_delta < -400000.0 { return Choice { state: "Air.PredictorBugFix", shot: "low_ollie", incoming: -1.0, outgoing: 0.3 }; }
        if !was_grinding && air_time > 2.0 { return Choice { state: "Air.MegaParkAirBugFix", shot: "bl_air", incoming: -1.0, outgoing: 0.5 }; }
        if !reentry && launch > 60.0 && air_time < 1.35 { return Choice { state: "Air.Air_Up", shot: "bl_air", incoming: -1.0, outgoing: 0.5 }; }
        if launch > 60.0 { return Choice { state: "Air.Air_Up_High", shot: "bl_air", incoming: -1.0, outgoing: 0.5 }; }
        if !reentry && m.state.apex_height_ratio < 0.47 && m.state.apex_height < 1.0 && m.state.landing_height_delta > -0.5 { return Choice { state: "Air.LowOllie", shot: "low_ollie", incoming: 1.0, outgoing: 0.3 }; }
        return Choice { state: "Air.DefaultAir", shot: "bl_air", incoming: -1.0, outgoing: 0.5 };
    }
    if manual && launch < 45.0 { return Choice { state: "Ground.Manual", shot: "bl_manual", incoming: 2.0, outgoing: -1.0 }; }
    if preparing && launch < 30.0 { return Choice { state: "Ground.OllieAnticipation", shot: "bl_chase", incoming: -1.0, outgoing: -1.0 }; }
    let n = s.rig.transform[2];
    let speed = (f.velocity[0] * n[0] + f.velocity[1] * n[1]) + f.velocity[2] * n[2];
    if m.state.centred_time < 0.3 && speed > 1.0 { return Choice { state: "Ground.Turning", shot: "bl_turning", incoming: -1.0, outgoing: -1.0 }; }
    let name = m.shots.current().name.as_str();
    if (name == "bl_air" || name == "air_small") && s.rig.in_ground_physics == 0 && s.rig.off_board == 0 { return Choice { state: "Ground.PotentialLand", shot: "air_small", incoming: -1.0, outgoing: -1.0 }; }
    Choice { state: "Ground.Forwards", shot: "bl_chase", incoming: -1.0, outgoing: -1.0 }
}

fn main() {
    let args: Vec<String> = std::env::args().collect();
    let data = parse(&args[1]);
    let (ms, cs) = settings(&data);
    let db = Shots(data.shots.clone());
    let load = |name: &str| -> ShakeSamples {
        let text = std::fs::read_to_string(format!("private/stock/data/camera/{name}")).unwrap();
        let mut tokens = text.split_whitespace();
        let count: usize = tokens.next().unwrap().parse().unwrap();
        let rows: Vec<[f32; 8]> = (0..count).map(|_| core::array::from_fn(|_| tokens.next().unwrap().parse::<f32>().unwrap())).collect();
        ShakeSamples::from_rows(&rows).unwrap()
    };
    let (samples, samples2) = (load("1.shk"), load("2.shk"));
    let mut out = String::new();
    for (name, ticks) in &data.scenarios {
        out += &format!("SCN {name} {}\n", ticks.len());
        let mut manager = CameraMan::new();
        let mut pose = SubjectPosePublisher::new();
        let mut anchors = Anchors::new();
        let mut compass = Compass::new();
        let mut last_state = String::new();
        let mut requests = [NoPath { ready: false, time: -1.0 }, NoPath { ready: false, time: -1.0 }, NoPath { ready: false, time: -1.0 }];
        let mut moving = NoMoving;
        let line = FatLine { start: [0.0; 4], end: [0.0; 4], radius: 0.0 };
        let mut collision = NoCollision { last: [line; 6] };
        for (index, t) in ticks.iter().enumerate() {
            let reset = t[72] != 0.0 || index == 0;
            let mut transform = [[0.0; 4]; 4];
            transform[0] = v4(t, 3); transform[1] = v4(t, 6); transform[2] = v4(t, 9); transform[3] = v4(t, 0);
            let com = v4(t, 24); let damped = v4(t, 27); let hips = v4(t, 30); let head = v4(t, 33);
            let up = v4(t, 18); let velocity = v4(t, 12);
            let wiping = t[68] != 0.0;
            let trajectory = t[45] != 0.0;
            let mut root = transform; root[3] = v4(t, 42);
            let published = pose.publish(SubjectPoseInputs { physical_transform: transform, skeleton_root: root, center_of_mass: com, reckoned_center_of_mass: damped, wiping_out: wiping, state_flag_75: false });
            let mut subject = ManagerSubject {
                rig: Subject {
                    transform: published.transform, skeleton_root: root, hips_position: hips, last_valid_ground_up: v4(t, 21), reference_positions: [[0.0; 4]; 10], context: 0,
                    pumping_acceleration: t[73], state_height_32: 0.0, in_ground_physics: u8::from(t[67] != 0.0), grinding: 0, trajectory_valid: u8::from(trajectory), wiping_out: u8::from(wiping),
                    physically_pushing: u8::from(t[69] != 0.0), at_pushable_speed: u8::from(t[70] != 0.0), off_board: u8::from(t[71] != 0.0), air_flag_452: 0, state_flag_81: 0,
                    broken_bone_slowmo: 0, subject_flag_328: 0,
                },
                anchors: Anchors::new().entries, compass: [0.0; 9], board_offset_direction: up, ground_normal: v4(t, 21),
                launch_position: v4(t, 46), launch_normal: v4(t, 49), landing_position: v4(t, 52), landing_normal: v4(t, 55), apex_position: v4(t, 58), direction_424: [0.0; 4],
                look: [0.0; 2], steering: [t[74], t[75], t[76], t[77]], trajectory_time: t[64], trajectory_duration: t[65], apex_time: t[66], value_512: 0.0, value_516: 0.0,
                reset: u8::from(reset), flag_556: 0, stance_560: 0, stance_592: u8::from(t[78] != 0.0), flag_652: 0, shake_variant: 0, special_effect: 0, flag_684: 0,
            };
            anchors.update(AnchorInputs { board_position: transform[3], board_velocity: velocity, board_acceleration: v4(t, 15), board_offset_direction: up, center_of_mass: com,
                damped_center_of_mass: published.damped_center_of_mass, skeleton_root_up: root[1], grind_point: [0.0; 4], grinding: false, reset });
            subject.anchors = anchors.entries;
            let reference = ReferencePointInputs { head, hips, left_foot: v4(t, 36), right_foot: v4(t, 39), board: root[3], centre_of_mass: com,
                damped_centre_of_mass: published.damped_center_of_mass, grind_position: [0.0; 4], tracked_anchor: manager.rig.anchor.position, incline_normal: manager.state.incline_normal, grinding: 0 };
            subject.rig.reference_positions = reference.positions();
            let selected = if manager.shots.current().name.is_empty() { 5 } else { manager.shots.current().shot.compass_north };
            let pose_in = CompassPoseInputs { skeleton_direction: root[2], look_target: [0.0; 4], board_velocity: velocity, trajectory_direction: v4(t, 61), state_103: false };
            let ci = pose_in.bind(&subject, manager.frame.position, selected);
            subject.compass = compass.update(if reset { 0.0 } else { STEP }, ci, cs);
            manager.prepare(&subject, ms);
            let c = choose(&manager, &subject, t[79] != 0.0, t[80] != 0.0);
            if c.state != last_state {
                last_state = c.state.to_string();
                manager.set_shot(c.shot, false, &subject, &db).unwrap();
                manager.shots.apply_graph_transition(c.incoming, c.outgoing);
            }
            let frame = manager.update(STEP, &mut subject, ms, [&samples, &samples2], &mut requests, &mut moving, &mut collision).unwrap();
            if std::env::var_os("CAMERA_DEBUG").is_some() && index < 14 { let f = &manager.rig.fields; eprintln!("t{index} drop_e {:.4} drop_d {:.4} pos_h {:.4} pos_e {:.4} pos_d {:.4} elev_off {:.4} off {:?} anchor_t {:?} elev_target {:.4} add_elev {:.4} avoid_elev {:.4} ew {:.3} hw {:.3} h516 {:#x} h517 {:#x} pos_flags {:#x} mode {} refh {:.3} elev_pos {:.4} avail {:.3} dist {:.3}", manager.drop.elevation, manager.drop.distance_offset, manager.rig.positioner.heading, manager.rig.positioner.elevation, manager.rig.positioner.distance, f.elevation_offset, manager.rig.positioner.offset, manager.rig.anchor.position, f.elevation_target, f.additional_elevation, f.avoidance_elevation, f.elevation_weight, f.heading_weight, f.flags_516, f.flags_517, manager.rig.positioner.flags, f.height_mode, f.reference_height, manager.rig.elevation.0.position, manager.rig.positioner.available_distance, f.distance); }
            let b = frame.basis.columns;
            out += &format!("{} {} {:.6} {:.6} {:.6} {:.6} {:.6} {:.6} {:.6} {:.6} {:.6} {:.6} {:.6} {:.6} {:.5} {}\n", index, manager.shots.current().name,
                frame.position[0], frame.position[1], frame.position[2], b[2][0], b[2][1], b[2][2], b[1][0], b[1][1], b[1][2], b[0][0], b[0][1], b[0][2],
                frame.field_of_view_degrees, c.state);
        }
    }
    std::fs::write(&args[2], out).unwrap();
}
