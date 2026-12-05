// ==== Realistic Mod ==== Krinsher's tunables (realistic_tuning.hpp): every slider and switch of the Tunables group of his Cheat Engine
// table "Reflipped" that this port has a value for. Names: his. Stock: the TU3 data's / code's own value (his number when it matches;
// where his table has no number, or the port's value is a curve or a set of numbers, the stock is 1 and the slider multiplies them).
// What each one is in the port and where it acts: research/modding/REALISTIC_MOD.md "Krinsher's tunables" (main.cpp
// `realistic_apply`, ground_riding, the grind runtime, the wipeout owner, the off-board owner, the graph skater, the camera rig).
// Easy (the target mode): a value the modes differ in is Easy's.
//
// X(id, tab, section, his name, toggle, stock, min, max, step, physics, hint)
#pragma once
#define SKATE3_REALISTIC_TUNABLES(X) \
    /* ---- Pop & Plants: his On board / Pop height, Footplant, Hippy jump */ \
    X(general_pop, "Pop & Plants", "Pop height", "General pop height", false, -2.f, -6.f, -0.5f, 0.1f, true, "The pop's own strength (the ollie's sqrt(-2 g h)): more negative pops higher.") \
    X(high_pop, "Pop & Plants", "Pop height", "High pop height", false, 1.71f, 1.f, 3.5f, 0.01f, true, "How high a full ollie aims your body's centre over the ground (m).") \
    X(low_pop, "Pop & Plants", "Pop height", "Low pop height", false, 1.71f, 1.f, 3.5f, 0.01f, true, "How high a soft ollie aims your body (m). In Easy it is the same as High.") \
    X(manual_pop, "Pop & Plants", "Pop height", "Manual pop height", false, 1.53f, 1.f, 3.5f, 0.01f, true, "How high an ollie out of a manual aims your body (m).") \
    X(lip_pop_out, "Pop & Plants", "Pop height", "Board/Lip pop out", false, 2.61f, 0.f, 8.f, 0.05f, true, "How fast you pop out of a boardslide or lipslide (m/s).") \
    X(grind_pop_out, "Pop & Plants", "Pop height", "Grind/blunt pop out", false, 2.5f, 0.f, 8.f, 0.05f, true, "How fast you pop out of a 50-50, 5-0 or blunt (m/s).") \
    X(tip_pop_out, "Pop & Plants", "Pop height", "Tail/Nose pop out", false, 2.61f, 0.f, 8.f, 0.05f, true, "How fast you pop out of a nose or tail slide (m/s).") \
    X(side_ollie, "Pop & Plants", "Pop height", "Side Ollie Force", false, 0.2f, 0.f, 2.f, 0.01f, true, "How far the left stick pushes an ollie sideways.") \
    X(footplant_damage, "Pop & Plants", "Footplant", "Footplant Damage", false, 10.f, 2.f, 40.f, 0.5f, true, "How fast you may drop while foot-planted before you bail (m/s).") \
    X(footplant_forever, "Pop & Plants", "Footplant", "Footplant Forever", false, 2.f, 0.f, 10.f, 0.1f, true, "How hard the planted foot pushes your body out when the plant lets go (m/s).") \
    X(nocomply_speed, "Pop & Plants", "Footplant", "Footplant/No Comply Speed", false, 1.92f, 0.f, 8.f, 0.02f, true, "The least forward speed a no comply or boneless leaves with (m/s).") \
    X(nocomply_pop, "Pop & Plants", "Footplant", "No Comply Pop", false, 3.f, 0.f, 10.f, 0.1f, true, "How fast a no comply or boneless pops up (m/s).") \
    X(hippy_damage, "Pop & Plants", "Hippy jump", "Hippy Jump Fall Damage", false, 11.5f, 2.f, 40.f, 0.5f, true, "How fast you may land back on the board before you bail (m/s).") \
    X(hippy_height, "Pop & Plants", "Hippy jump", "Hippy Jump Height", false, 19.6f, 2.f, 60.f, 0.2f, true, "How high a hippy jump goes (the 2 g of its launch).") \
    /* ---- Grind: his On board / Grind */ \
    X(grind_friction_1, "Grind", "", "Grind friction 1", false, 1.f, 0.f, 3.f, 0.05f, true, "How quickly a grind's drag builds up the longer you grind (x the game's curve).") \
    X(grind_friction_2, "Grind", "", "Grind friction 2", false, 1.f, 0.f, 3.f, 0.05f, true, "How hard every grind and slide drags (x the game's strengths).") \
    X(pinch, "Grind", "", "Pinch amount", false, 40.f, 0.f, 200.f, 1.f, true, "How hard the board is held into the rail as you drop onto it.") \
    X(center_5050, "Grind", "", "5050 Center Force", false, 800.f, 0.f, 4000.f, 25.f, true, "How hard a 50-50 pulls itself to the rail's centre (5-0s and backslashes in step).") \
    X(exit_grind_height, "Grind", "", "Exit Grind Manually Height", false, 125.f, 0.f, 500.f, 5.f, true, "The lift when you steer off a grind without popping.") \
    X(fs_grind_spin, "Grind", "", "FS Grind Spin speed", false, 0.5f, 0.f, 2.f, 0.01f, true, "How fast your body turns frontside on a rail.") \
    X(bs_grind_spin, "Grind", "", "BS Grind Spin speed", false, 0.5f, 0.f, 2.f, 0.01f, true, "How fast your body turns backside on a rail.") \
    X(bs_spin_after_grind, "Grind", "", "BS Spin speed after grind", false, 1.f, 0.f, 3.f, 0.05f, true, "How fast a backside spin turns in the air after a grind (x the game's).") \
    X(lock_in, "Grind", "", "Grind/Slide Lock-In force", false, 10.f, 0.f, 100.f, 1.f, true, "How hard a board or lip slide pulls itself back onto the rail.") \
    X(foot_pressure, "Grind", "", "Foot pressure force", false, 600.f, 0.f, 3000.f, 25.f, true, "How hard your feet press the trucks into the rail on a 50-50 or 5-0.") \
    /* ---- Riding: his Ground Frictions and the rest of On board */ \
    X(friction_slow, "Riding", "Ground frictions", "General friction slow", false, 1.f, 0.f, 3.f, 0.05f, true, "The rolling drag below 5 m/s (x the ground's own).") \
    X(friction_medium, "Riding", "Ground frictions", "General friction medium", false, 1.f, 0.f, 3.f, 0.05f, true, "The rolling drag at 5 m/s and over (x the ground's own).") \
    X(ditch_slow, "Riding", "Ground frictions", "Ditch friction slow", false, 1.f, 0.f, 3.f, 0.05f, true, "The rolling drag on steep ground (ditches, banks, ramps) below 5 m/s.") \
    X(ditch_medium, "Riding", "Ground frictions", "Ditch friction medium", false, 1.f, 0.f, 3.f, 0.05f, true, "The rolling drag on steep ground at 5 m/s and over.") \
    X(pump_force, "Riding", "On board", "Auto/Manual Pumping force", false, 1.f, 0.f, 4.f, 0.05f, true, "How much speed pumping gives, yours and the automatic one (x the game's).") \
    X(fall_damage, "Riding", "On board", "Fall damage", false, 11.2f, 2.f, 40.f, 0.1f, true, "How fast you may land into the ground before you bail (m/s).") \
    X(push_force, "Riding", "On board", "Push force", false, 1.5f, 0.f, 6.f, 0.05f, true, "The speed one push adds (m/s; Push Strength multiplies it).") \
    X(push_top_speed, "Riding", "On board", "Push top speed", false, 8.5f, 2.f, 30.f, 0.1f, true, "The speed pushing stops adding to (m/s; Top Speed multiplies it).") \
    X(spin_speed, "Riding", "On board", "Spin speed", false, 1.f, 0.f, 3.f, 0.05f, true, "How fast the left stick spins you in the air (x; Air Spin Speed too).") \
    X(landing_helper, "Riding", "On board", "Landing helper", false, 0.01f, 0.f, 0.2f, 0.005f, true, "How fast your body turns itself to land back on the board.") \
    X(flip_speed, "Riding", "On board", "Back/Frontflips speed", false, 5.f, -10.f, 20.f, 0.1f, true, "How fast a back or front flip of your body can turn (rad/s). Below 0 (his Realistic: -4) every body flip turns at that one speed.") \
    X(ramp_magnet, "Riding", "On board", "Ramp/Grind Magnet", false, 0.0174533f, 0.f, 0.07f, 0.0005f, true, "How wide the cones are that find a ramp or rail to land on.") \
    X(vert_force, "Riding", "On board", "General Vert/Pump Force", false, 0.25f, 0.f, 2.f, 0.01f, true, "How strongly speed is kept through ramps and transitions.") \
    X(vert_gravity, "Riding", "On board", "General Vert/Pump Gravity", false, 9.8f, 0.f, 30.f, 0.1f, true, "How much a slope speeds you up or slows you down.") \
    /* ---- Gravity: his Gravity */ \
    X(gravity, "Gravity", "", "Gravity", false, -9.8f, -30.f, -1.f, 0.1f, true, "The world's pull on you and the board (the Gravity percentage multiplies it).") \
    X(gravity_2, "Gravity", "", "Gravity 2", false, -9.8f, -30.f, -1.f, 0.1f, true, "The pull on you off the board: walking, running, falling.") \
    X(bail_gravity, "Gravity", "", "Bail Gravity/Object Gravity", false, -9.8f, -30.f, -1.f, 0.1f, true, "The pull on your body and board while you bail.") \
    X(hippy_gravity, "Gravity", "", "Hippy Jump Gravity", false, -9.8f, -30.f, -1.f, 0.1f, true, "The pull on you in the air of a hippy jump.") \
    X(jump_gravity, "Gravity", "", "Jumping Gravity", false, -9.8f, -30.f, -1.f, 0.1f, true, "The pull on you in the air of a jump on foot.") \
    /* ---- On Foot: his On foot */ \
    X(jump_height, "On Foot", "", "Jump Height", false, 19.6f, 2.f, 60.f, 0.2f, true, "How high you jump on foot (the 2 g of its launch).") \
    X(jump_forward, "On Foot", "", "Jump Forward Amount", false, 1.f, 0.f, 4.f, 0.05f, true, "How much of your running speed a jump carries (x the game's).") \
    X(jog_speed, "On Foot", "Movement speeds", "Jog Speed", false, 6.f, 0.f, 24.f, 0.1f, true, "How fast you jog (the game's jog curve x this / 6).") \
    X(run_speed, "On Foot", "Movement speeds", "Run Speed", false, 10.f, 0.f, 40.f, 0.1f, true, "How fast you run holding sprint (the game's sprint curve x this / 10).") \
    X(infinite_sprint, "On Foot", "Movement speeds", "Infinite Sprint", true, 0.f, 0.f, 1.f, 1.f, true, "Run at full sprint without holding the button.") \
    X(sprint_timer, "On Foot", "Movement speeds", "Sprint Timer", false, 4.f, 0.f, 20.f, 0.1f, true, "How long sprinting takes to reach full speed (x the game's / 4).") \
    /* ---- Ragdoll: his Ragdoll */ \
    X(writhe, "Ragdoll", "On the ground", "Writhe On Ground", true, 0.f, 0.f, 1.f, 1.f, true, "Every bail pose rolls itself about on the ground (the game: only some).") \
    X(writhe_amount, "Ragdoll", "On the ground", "Ragdoll Writhe On Ground Amount", false, 0.5f, 0.f, 3.f, 0.05f, true, "How hard a body rolls itself on the ground.") \
    X(no_alignment, "Ragdoll", "On the ground", "Remove Ragdoll Alignment", true, 0.f, 0.f, 1.f, 1.f, true, "The bailing body no longer turns itself to its pose's line in the air.") \
    X(no_alignment_2, "Ragdoll", "On the ground", "Remove Ragdoll Alignment 2", true, 0.f, 0.f, 1.f, 1.f, true, "The body no longer lines itself up on the ground.") \
    X(fall_spin_fb, "Ragdoll", "Falling", "Falling Spin Speed Forward And Backward", false, -3.f, -12.f, 12.f, 0.1f, true, "How fast the right stick tumbles you forward / back in a bail.") \
    X(fall_spin, "Ragdoll", "Falling", "Falling Spin Speed", false, 0.25f, 0.f, 2.f, 0.01f, true, "How quickly a falling body takes up the spin it is asked for.") \
    X(no_forces, "Ragdoll", "Falling", "Remove Ragdoll forces", true, 0.f, 0.f, 1.f, 1.f, true, "No steering, spin or drift of the bailing body: a plain rag doll.") \
    X(friction_upper, "Ragdoll", "Body", "Upper Body Friction", false, 0.9f, 0.f, 1.2f, 0.01f, true, "Head, arms and hands: how they grip the ground in a bail.") \
    X(friction_mid, "Ragdoll", "Body", "Mid Body Friction", false, 0.9f, 0.f, 1.2f, 0.01f, true, "Chest, back and hips: how they grip the ground in a bail.") \
    X(friction_lower, "Ragdoll", "Body", "Lower Body Friction", false, 0.9f, 0.f, 1.2f, 0.01f, true, "Legs and feet: how they grip the ground in a bail.") \
    X(tweak_ud, "Ragdoll", "Body", "Tweak Speed Up & Down", false, 0.05f, 0.f, 1.f, 0.01f, true, "How quickly the right stick's up / down tweak takes hold in a bail.") \
    X(tweak_lr, "Ragdoll", "Body", "Tweak Speed Left And Right", false, 0.05f, 0.f, 1.f, 0.01f, true, "How quickly the right stick's left / right tweak takes hold in a bail.") \
    X(rebound_upper, "Ragdoll", "Body", "Head And Arms Rebound Amount", false, 0.f, 0.f, 1.f, 0.05f, true, "How much the head and arms bounce off what they hit.") \
    X(rebound_legs, "Ragdoll", "Body", "Legs Rebound Amount", false, 0.f, 0.f, 1.f, 0.05f, true, "How much the legs bounce off what they hit.") \
    X(ragdoll_damping, "Ragdoll", "Body", "Ragdoll Damping", false, 1.f, 0.f, 5.f, 0.05f, true, "How much the bailing body is slowed as it settles (x the game's).") \
    X(muscle, "Ragdoll", "Body", "Ragdoll Muscle Stiffness", false, 1.f, 0.f, 3.f, 0.05f, true, "How hard the body's muscles hold their pose: 0 is limp.") \
    X(tweak_damping, "Ragdoll", "Body", "Tweak Damping Amount", false, 1.5f, 0.f, 10.f, 0.1f, true, "How long the animated pose takes to let go of the body (s).") \
    X(self_preservation, "Ragdoll", "Body", "Self Preservation Damping Amount", false, 0.1f, 0.f, 1.f, 0.01f, true, "How quickly the body braces once it touches something.") \
    X(bail_timer, "Ragdoll", "Body", "Bail timer", false, 3.5f, 0.5f, 120.f, 0.5f, true, "How long a bail lasts before you are put back (s). Past the Hall of Meat Bail Timer you stay down until it, or your button, puts you back.") \
    X(bone_break, "Ragdoll", "Body", "Bone Breaking Multiplier", false, 0.75f, 0.f, 5.f, 0.05f, true, "How much damage a hit does to your bones.") \
    X(no_bone_slowmo, "Ragdoll", "Body", "Disable Bone Breaking Slowmo", true, 0.f, 0.f, 1.f, 1.f, false, "No slow-motion camera when a bone breaks (Hall of Meat mode).") \
    /* ---- Hall of Meat: his Ragdoll / Hall of Meat Mods (the five bail poses: Gliding = the neutral pose, Cannon Ball, Judo Kick, Spread Eagle, Torpedo) */ \
    X(hom_bail_timer, "Hall of Meat", "", "Hall of Meat Bail Timer", false, 20.f, 1.f, 120.f, 1.f, true, "The longest a bail can last (s).") \
    X(helicopter, "Hall of Meat", "Spread Eagle", "Helicopter Spread Eagle", false, 0.f, -10.f, 10.f, 0.25f, true, "Spins the Spread Eagle round like a helicopter.") \
    X(spread_cap, "Hall of Meat", "Spread Eagle", "HOM Spread Eagle Speed Cap", false, 9.f, 0.f, 30.f, 0.5f, true, "The fastest the left stick can glide a Spread Eagle (m/s).") \
    X(spread_back, "Hall of Meat", "Spread Eagle", "HOM Spread Eagle Backward Speed", false, 4.f, 0.f, 20.f, 0.25f, true, "How hard pulling back glides a Spread Eagle.") \
    X(spread_fwd, "Hall of Meat", "Spread Eagle", "HOM Spread Eagle Forward Speed", false, 4.f, 0.f, 20.f, 0.25f, true, "How hard pushing forward glides a Spread Eagle.") \
    X(slow_fall_spread, "Hall of Meat", "Spread Eagle", "Slow Fall Spread Eagle", false, 1.f, 0.f, 5.f, 0.05f, true, "How much the air slows a falling Spread Eagle.") \
    X(torpedo_spin, "Hall of Meat", "Torpedo", "Super Torpedo Spin", false, -4.f, -15.f, 15.f, 0.25f, true, "How fast a Torpedo spins.") \
    X(torpedo_cap, "Hall of Meat", "Torpedo", "HOM Torpedo Speed Cap", false, 5.f, 0.f, 30.f, 0.5f, true, "The fastest the left stick can glide a Torpedo (m/s).") \
    X(torpedo_back, "Hall of Meat", "Torpedo", "HOM Torpedo Backward Speed", false, 0.f, 0.f, 20.f, 0.25f, true, "How hard pulling back glides a Torpedo.") \
    X(torpedo_fwd, "Hall of Meat", "Torpedo", "HOM Torpedo Forward Speed", false, 0.f, 0.f, 20.f, 0.25f, true, "How hard pushing forward glides a Torpedo.") \
    X(judo_cap, "Hall of Meat", "Judo Kick", "HOM Judo Kick Speed Cap", false, 5.f, 0.f, 30.f, 0.5f, true, "The fastest the left stick can glide a Judo Kick (m/s).") \
    X(judo_back, "Hall of Meat", "Judo Kick", "HOM judo Kick Backward Speed", false, 0.f, 0.f, 20.f, 0.25f, true, "How hard pulling back glides a Judo Kick.") \
    X(judo_fwd, "Hall of Meat", "Judo Kick", "HOM Judo Kick Forward Speed", false, 0.f, 0.f, 20.f, 0.25f, true, "How hard pushing forward glides a Judo Kick.") \
    X(cannon_cap, "Hall of Meat", "Cannon Ball", "HOM Cannon Ball Speed Cap", false, 6.f, 0.f, 30.f, 0.5f, true, "The fastest the left stick can glide a Cannon Ball (m/s).") \
    X(cannon_back, "Hall of Meat", "Cannon Ball", "HOM Cannon Ball Backward Speed", false, 3.f, 0.f, 20.f, 0.25f, true, "How hard pulling back glides a Cannon Ball.") \
    X(cannon_fwd, "Hall of Meat", "Cannon Ball", "HOM Cannon Ball Forward Speed", false, 3.f, 0.f, 20.f, 0.25f, true, "How hard pushing forward glides a Cannon Ball.") \
    X(glide_cap, "Hall of Meat", "Gliding", "HOM Gliding Speed Cap", false, 5.f, 0.f, 30.f, 0.5f, true, "The fastest the left stick can glide the neutral falling pose (m/s).") \
    X(glide_back, "Hall of Meat", "Gliding", "HOM Gliding Backward Speed", false, 0.f, 0.f, 20.f, 0.25f, true, "How hard pulling back glides the neutral falling pose.") \
    X(glide_fwd, "Hall of Meat", "Gliding", "HOM Gliding Forward Speed", false, 0.f, 0.f, 20.f, 0.25f, true, "How hard pushing forward glides the neutral falling pose.") \
    X(slow_fall, "Hall of Meat", "Gliding", "Slow Fall", false, 0.f, 0.f, 5.f, 0.05f, true, "How much the air slows the neutral falling pose.") \
    /* ---- Animation: his Animation (a clip's speed: x the graph's playBackSpeed for clips of that name, the player only) */ \
    X(ollie_n_start, "Animation", "", "Ollie North Speed Start", false, 1.f, 0.25f, 3.f, 0.05f, true, "The ollie's pop clip on the ground (B_OLLIE_G): its speed. It moves the pop's timing.") \
    X(ollie_n_end, "Animation", "", "Ollie North Speed End", false, 1.f, 0.25f, 3.f, 0.05f, true, "The ollie's air clip (B_OLLIE_A): its speed.") \
    X(nocomply_start, "Animation", "", "NoComply Speed Start", false, 1.f, 0.25f, 3.f, 0.05f, true, "The no comply / boneless clips on the ground and the plant (B_NOCOMPLY_*, B_FS_BONELESS_*): their speed.") \
    X(nocomply_end, "Animation", "", "NoComply Speed End", false, 1.f, 0.25f, 3.f, 0.05f, true, "The no comply / boneless air clip (..._A): its speed.") \
    X(ollie_s_start, "Animation", "", "Ollie South Speed Start", false, 1.f, 0.25f, 3.f, 0.05f, true, "The nollie's pop clip on the ground (B_NOLLIE_G): its speed.") \
    X(ollie_s_end, "Animation", "", "Ollie South Speed End", false, 1.f, 0.25f, 3.f, 0.05f, true, "The nollie's air clip: its speed.") \
    X(landing_speed, "Animation", "", "Landing Speed", false, 1.f, 0.25f, 3.f, 0.05f, true, "The landing clips (BLEND_LAND, B_LAND_...): their speed.") \
    X(spin_shoulder, "Animation", "", "Spin Shoulder Direction", false, 1.f, -1.f, 2.f, 0.05f, false, "How far, and which way (below 0: the other), the shoulders lead a spin.") \
    X(grind_shoulder, "Animation", "", "Grind Shoulder Direction", false, 1.f, -1.f, 2.f, 0.05f, true, "How far, and which way (below 0: the other), the stick turns your shoulders on a rail.") \
    X(idle_speed, "Animation", "", "OffBoard Idle Speed", false, 1.f, 0.f, 3.f, 0.05f, false, "Standing off the board with it: the idle clip's speed.") \
    X(idle_boardless, "Animation", "", "OffBoard Idle Speed (Boardless)", false, 1.f, 0.f, 3.f, 0.05f, false, "Standing off the board without it: the idle clip's speed.") \
    X(stops_running, "Animation", "", "Stops Running", false, 5.f, 0.5f, 30.f, 0.5f, false, "How quickly your stride settles when you stop running.") \
    X(stops_running_fast, "Animation", "", "Stops Running Fast", false, 1.f, 0.25f, 3.f, 0.05f, false, "The speed at which you go from running to sprinting (x the game's).") \
    X(start_jog, "Animation", "", "Start jogging speed", false, 1.f, 0.25f, 3.f, 0.05f, false, "The speed at which you go from walking to jogging (x the game's).") \
    X(arms_windmill, "Animation", "", "Arms Windmill", false, 1.f, 0.f, 3.f, 0.05f, false, "How far your arms reach out as you fall (x the game's).") \
    /* ---- Camera: his Camera */ \
    X(hom_cam_low, "Camera", "", "Skate 2 Hall Of Meat Camera (For Low Camera)", true, 0.f, 0.f, 1.f, 1.f, false, "Holds the Low camera, whatever Camera Angle says.") \
    X(hom_cam_high, "Camera", "", "Skate 2 Hall Of Meat Camera (For High Camera)", true, 0.f, 0.f, 1.f, 1.f, false, "Holds the High camera, whatever Camera Angle says.") \
    X(fov, "Camera", "", "Field of View", false, 60.f, 30.f, 120.f, 1.f, false, "The follow camera's field of view (60 = the game's; Field of View % multiplies it).") \
    X(no_speed_fx, "Camera", "", "Remove Very High Speed Camera Effects", true, 0.f, 0.f, 1.f, 1.f, false, "No camera shake at speed.") \
    X(far_cam, "Camera", "", "Far Cam", false, 1.f, 0.5f, 3.f, 0.05f, false, "How far back the camera sits at high speed (x the game's).") \
    X(shake_mult, "Camera", "", "Camera Shake Multiplier", false, 1.f, 0.f, 5.f, 0.05f, false, "How big the speed shake is (x the game's).") \
    X(shake_speed, "Camera", "", "Shake Speed", false, 0.5f, 0.f, 3.f, 0.05f, false, "How fast the speed shake shakes.") \
    X(offboard_h_speed, "Camera", "", "OffBoard Horizontal Speed", false, 4.488f, 0.f, 15.f, 0.1f, false, "How fast the right stick turns the camera off the board (rad/s).") \
    X(offboard_v_speed, "Camera", "", "Offboard Vertical Speed", false, 1.f, 0.f, 5.f, 0.05f, false, "How fast the right stick tilts the camera off the board (x the game's).") \
    X(dropper_cam_speed, "Camera", "", "Object dropper cam speed", false, 1.f, 0.f, 5.f, 0.05f, false, "How fast the object dropper's camera turns and zooms (x the game's).") \
    X(no_fisheye, "Camera", "Cameraman", "Remove Cameraman Fisheye Effect", true, 0.f, 0.f, 1.f, 1.f, false, "No filmer's fisheye lens (on Party Play intros and photos).") \
    X(fisheye, "Camera", "Cameraman", "Cameraman Fisheye", false, 1.f, 0.f, 3.f, 0.05f, false, "The filmer's fisheye lens: its strength.") \
    X(lens_distortion, "Camera", "Cameraman", "Cameraman Lens Distortion", false, 0.9f, 0.f, 3.f, 0.01f, false, "The filmer's fisheye lens: its distortion.") \
    X(lens_fov, "Camera", "Cameraman", "Cameraman Lens FOV", false, 0.72f, 0.f, 3.f, 0.01f, false, "The filmer's fisheye lens: its field.") \
    /* ---- Look & Misc: his Graphics and Misc */ \
    X(bloom, "Look & Misc", "Graphics", "Bloom", false, 0.1f, 0.f, 1.f, 0.01f, false, "How strong the glow round bright light is.") \
    X(lens_flare, "Look & Misc", "Graphics", "Lens Flare", false, 0.5f, 0.f, 3.f, 0.05f, false, "How strong the fine glow and flare round bright light is.") \
    X(saturation, "Look & Misc", "Graphics", "Saturation", false, 1.f, 0.f, 3.f, 0.05f, false, "How rich the colours are.") \
    X(contrast, "Look & Misc", "Graphics", "Contrast", false, 1.f, 0.f, 3.f, 0.05f, false, "How far apart dark and light are.") \
    X(landing_particles, "Look & Misc", "Graphics", "Landing Particle Size", false, 1.f, 0.f, 5.f, 0.05f, false, "How big the dust of a landing is (x the game's).") \
    X(back_to_marker, "Look & Misc", "Misc", "Back To Marker Speed", false, 1.f, 0.1f, 10.f, 0.1f, true, "How quickly holding the button takes you back to your marker (x).") \
    X(pedestrians, "Look & Misc", "Misc", "Pedestrians", false, 1.f, 0.f, 20.f, 0.05f, true, "How many people walk the streets (x your Free Play setting; 40 at most at once).")
