// Physics-owned live viewer for the deck/board lab: the deck body is stepped by
// the recovered candidates (world dispatch 8277BC58 -> pair queries ->
// TempContactBuffer -> contact builder -> contact iteration -> body update) on
// the original collision, and drawn from its own world-space GP volumes.
//
// NOT gameplay: optional static-pose physical skater, no recovered pushing or
// controller steering. Arrow keys add velocity as an explicit
// host TEST input. The renderer is used only through DebugViewer's public API.
#include "skate3/deck_lab.hpp"
#include "skate3/viewer/debug_viewer.hpp"
#include <windows.h>
#include <Xinput.h>
#include "host_controls.hpp"
#include "presentation_pose.hpp"
#include "../../viewer/examples/pause_menu_host.hpp"
#if defined(SKATE3_HAS_MISSIONS)
#include "../../viewer/examples/mission_host.hpp"
#endif
#include "skate3/gesture.hpp"
#include "skate3/ollie_graph.hpp"
#include "skate3/animation_pose.hpp"
#include "skate3/camera_rig.hpp"
#include "skate3/camera_sweep.hpp"
#include <optional>
#include <utility>
#include <fstream>
#include <sstream>
#include <algorithm>
#include <bit>
#include <chrono>
#include <cstdio>
#include <exception>
#include <iostream>
#include <string>
#include <cmath>

using namespace skate3;
using namespace skate3::render;
using namespace skate3::research;

namespace {
// HOST presentation maths for the skinned character (float, not native policy).
Mat4 pose_matrix(const PoseWords& p){Mat4 m{};for(unsigned i=0;i<16;++i)m[i]=std::bit_cast<float>(p[i]);m[3]=m[7]=m[11]=0.f;m[15]=1.f;return m;}
Mat4 inverse_affine(const Mat4& m){ // general 3x3 (RIG_TPOSE carries scale) plus translation
    const float a=m[0],b=m[4],c=m[8],d=m[1],e=m[5],f_=m[9],g=m[2],h=m[6],k=m[10];
    const float A=e*k-f_*h,B=-(d*k-f_*g),C=d*h-e*g,det=a*A+b*B+c*C;
    if(!(std::abs(det)>1e-12f))throw std::runtime_error("Singular character bind matrix");
    const float r=1.f/det;Mat4 o{};
    o[0]=A*r;o[4]=-(b*k-c*h)*r;o[8]=(b*f_-c*e)*r;o[1]=B*r;o[5]=(a*k-c*g)*r;o[9]=-(a*f_-c*d)*r;o[2]=C*r;o[6]=-(a*h-b*g)*r;o[10]=(a*e-b*d)*r;
    for(unsigned i=0;i<3;++i)o[12+i]=-(o[i]*m[12]+o[4+i]*m[13]+o[8+i]*m[14]);o[15]=1.f;return o;
}
float f(std::uint32_t w) { return std::bit_cast<float>(w); }
Vec3 at(const GpInstance& gp, unsigned word) { return {f(gp.words[word]), f(gp.words[word + 1]), f(gp.words[word + 2])}; }

// Draws a world-space GP instance from its own words (layouts: world_query.hpp).
void draw_volume(DebugDraw& draw, const GpInstance& source_gp, std::uint32_t rgba,
                 const BodyWords& physics,const BodyTransform& displayed) {
    // Move this drawing copy from the current physics frame into the SAME
    // interpolated frame used by the board model and follow camera.
    auto gp=source_gp;const auto display_basis=quaternion_to_basis(displayed.rotation,QuaternionOrder::xyzw);
    const std::array<Vec3,3> old{Vec3{f(physics[16]),f(physics[17]),f(physics[18])},Vec3{f(physics[20]),f(physics[21]),f(physics[22])},Vec3{f(physics[24]),f(physics[25]),f(physics[26])}};
    const Vec3 origin{f(physics[4]),f(physics[5]),f(physics[6])},position{displayed.position[0],displayed.position[1],displayed.position[2]};
    const auto transform=[&](unsigned word,bool point){auto v=at(source_gp,word);if(point)v=v-origin;
        auto result=display_basis[0]*dot(v,old[0])+display_basis[1]*dot(v,old[1])+display_basis[2]*dot(v,old[2]);if(point)result=result+position;
        gp.words[word]=std::bit_cast<std::uint32_t>(result.x);gp.words[word+1]=std::bit_cast<std::uint32_t>(result.y);gp.words[word+2]=std::bit_cast<std::uint32_t>(result.z);};
    transform(0,true);
    if(gp.type()==GpType::capsule)transform(16,false);
    if(gp.type()==GpType::box)for(unsigned word:{4u,8u,12u})transform(word,false);
    if(gp.type()==GpType::triangle)for(unsigned word:{8u,12u})transform(word,true);
    const float fat = f(gp.fatness());
    switch (gp.type()) {
    case GpType::sphere: draw.sphere(at(gp, 0), fat, rgba); break;
    case GpType::capsule: {
        const Vec3 c = at(gp, 0), axis = at(gp, 16);
        const float half = f(gp.words[28]);
        draw.capsule(c - axis * half, c + axis * half, fat, rgba);
        break;
    }
    case GpType::box: { // rounded box drawn at its outer extent (half + radius)
        const Basis basis{at(gp, 4), at(gp, 8), at(gp, 12)};
        const Vec3 half{f(gp.words[28]) + fat, f(gp.words[29]) + fat, f(gp.words[30]) + fat};
        draw.box(at(gp, 0), half, basis, rgba);
        break;
    }
    case GpType::triangle: {
        const Vec3 a = at(gp, 0), b = at(gp, 8), c = at(gp, 12);
        draw.line(a, b, rgba); draw.line(b, c, rgba); draw.line(c, a, rgba);
        break;
    }
    default: break;
    }
}
#if defined(SKATE3_HAS_SKATER_DRIVES)
// Explicit HOST static-pose carrier, not recovered animation/root/IK gameplay.
// Predict translation before publishing targets so a rolling board is not
// tethered to stale world-space targets. Extra-capsule velocities are native.
// HOST clip feed: a stock clip's 24 mapped parts (S3POSE03) drive the bone
// drives in animation coordinates; hips/COM targets come from the same pose
// placed on the predicted deck. Not the native graph/root/IK owners.
void target_clip_skater(DeckLab& lab,const AnimationPoseFrame& frame) {
    if(!lab.skater()||!frame.parts)return;
    const auto& body=lab.body();PoseWords carrier{};
    for(unsigned c=0;c<3;++c)std::copy_n(body.begin()+16+4*c,3,carrier.begin()+4*c);
    for(unsigned k=0;k<3;++k)carrier[12+k]=std::bit_cast<std::uint32_t>(std::fma(f(body[8+k]),lab.timestep(),f(body[4+k])));
    auto& actor=*lab.skater();const auto& mapped=*frame.parts;const auto pose=actor.animation_world_pose(mapped,carrier);auto com=pose[23];
    for(unsigned k=0;k<3;++k){float sum=0;for(unsigned i=0;i<24;++i)sum+=f(actor.weights.fractional[i])*f(pose[i][12+k]);com[12+k]=std::bit_cast<std::uint32_t>(sum);}
    actor.update_animation(mapped,false,0x3f800000);
    actor.set_targets({pose[23],carrier,com,com});
}
void target_static_skater(DeckLab& lab) {
    if(!lab.skater())return;
    const auto& body=lab.body();PoseWords carrier{};
    for(unsigned c=0;c<3;++c)std::copy_n(body.begin()+16+4*c,3,carrier.begin()+4*c);
    for(unsigned k=0;k<3;++k)carrier[12+k]=std::bit_cast<std::uint32_t>(std::fma(f(body[8+k]),lab.timestep(),f(body[4+k])));
    auto& actor=*lab.skater();const auto pose=actor.bind_world_pose(carrier);auto com=pose[23];
    const auto weights=skater_com_weights(actor.definition,reference_query_candidate());
    for(unsigned k=0;k<3;++k){float sum=0;for(unsigned i=0;i<24;++i)sum+=f(weights.fractional[i])*f(pose[i][12+k]);com[12+k]=std::bit_cast<std::uint32_t>(sum);}
    actor.set_targets({pose[23],carrier,com,com}); // explicit diagnostic lift=0
}
#endif
} // namespace

int main(int argc, char** argv) {
    try {
        if (argc < 3) {
            std::cerr << "Usage: skate3_deck_viewer PROFILE.s3deck MAP(.skate|.s3collision) [--physical-skater] [--no-vsync] [--msaa 1|2|4|8] [--no-aa] [--no-menu] [--menu-open 0|1] [--frames N] [--screenshot PNG]\n";
            return 2;
        }
        const auto profile = read_deck_profile(argv[1]);
        viewer::DebugViewerOptions options;
        options.msaa_samples = 4; // light scene anti-aliasing; --no-aa or --msaa 1 turns it off
        options.map = argv[2];
        options.board_body_id=profile.board?7u:1u;
        // This host publishes board parts only. Body2 is a wheel, not a
        // skater; bind Low follow to the deck's +Z riding direction.
        options.skater_body_id=options.board_body_id;
        options.low_camera=true;
        options.title = profile.board?"skate3_deck_viewer [seven-body board candidate - not gameplay]":"skate3_deck_viewer [free-deck candidate - not gameplay]";
        std::uint64_t advance_ticks=0;
        std::uint64_t drive_ticks=0;
        std::uint64_t ollie_test_ticks=0,crouch_test_ticks=0;bool ollie_trace=false;
        std::filesystem::path ollie_pose_path="private/ollie.s3pose";
        float push_acceleration=1.5f, automatic_push=0.f, automatic_steer=0.f;
        float inspection_height=.35f;
        float inspection_scale=1.f; // diagnostic camera distance only; physics and shadow framing unchanged
        float steer_degrees=profile.board?profile.board->truck_twist_angle_degrees:0.f;
        bool start_paused=false;
        bool interpolate_poses=true;
        bool native_character=true;
        bool physical_skater=false;
        std::filesystem::path skater_profile="private/skater-drives.s3skel",skater_rig="private/skater-rig.s3rig",skater_parents="private/skater-parents.s3parents";
        std::filesystem::path character_model="private/skater-skinned.s3skater";bool draw_character=true;
        bool controller_enabled=true, forward_arrow=true;
        bool load_retail_board = true, wire_volumes = false, explicit_board_model = false;
        std::filesystem::path board_model = "private/retail-board/board.s3skater";
        // Owned stock joystick PAT files (private). Gesture difficulty is an explicit
        // input: the value TU3 passes for Easy is not recovered yet (PROVISIONAL 0).
        std::filesystem::path joystick_dir = "../recomp build/data/installations/eca3010fa39e4723a617c970ef0e0190/assets/private/stock/data/joystick";
        std::uint32_t gesture_difficulty = 0;
        std::filesystem::path ollie_clips_path = "private/ollie.s3clips";
        std::filesystem::path camera_profile_path="private/camera.s3cam";bool retail_camera=true,camera_goofy=false,camera_shake=true;std::uint64_t camera_trace_every=0;
        bool menu_enabled=true,open_menu=false;viewer::host::PauseMenuOptions menu_options;
        std::string mission_inspect,mission_entry_inputs;std::filesystem::path mission_bundle="private/missions/University.s3mission";
        for (int i = 3; i < argc; ++i) {
            const std::string arg = argv[i];
            // Rendering only: physics stays on the profile's fixed timestep (accumulator below).
            if(arg=="--validation"){options.validation=true;continue;}
            if(arg=="--physical-skater"){physical_skater=true;continue;}
            if(arg=="--character"&&i+1<argc){character_model=argv[++i];continue;}
            if(arg=="--no-character"){draw_character=false;continue;}
            if(arg=="--raw-poses"){interpolate_poses=false;continue;}
            if(arg=="--approximate-character"){native_character=false;continue;}
            if(arg=="--no-bloom"){options.bloom=false;continue;}
            if(arg=="--shipped-colour-cube"){options.shipped_cube_candidate=true;continue;}
            if(arg=="--no-grade"){options.colour_grade=false;continue;}
            if(arg=="--legacy-exposure"){options.reference_world_exposure=false;continue;}
            if(arg=="--legacy-world"){options.native_world=false;continue;}
            if(arg=="--legacy-foliage"){options.reference_foliage=false;continue;}
            if(arg=="--standard-camera"){options.low_camera=false;continue;}
            if(arg=="--low-camera"){options.low_camera=true;continue;}
            if (arg == "--no-vsync") { options.vsync = false; continue; }
            if (arg == "--no-aa") { options.msaa_samples = 1; continue; }
            if (arg == "--no-board-model") { load_retail_board = false; continue; }
            if (arg == "--wire-volumes") { wire_volumes = true; continue; }
            if (arg == "--no-board-shadow") { options.board_shadow = false; continue; }
            if (arg == "--no-dynamic-shadows") { options.dynamic_shadows = false; continue; }
            if (arg == "--start-paused") { start_paused = true; continue; }
            if (arg == "--no-controller") { controller_enabled = false; continue; }
            if (arg == "--no-forward-arrow") { forward_arrow = false; continue; }
            if (arg == "--no-menu") { menu_enabled = false; continue; }
            if (arg == "--no-retail-camera") { retail_camera = false; continue; }
            if (arg == "--no-camera-shake") { camera_shake = false; continue; }
            if (arg == "--camera-goofy") { camera_goofy = true; continue; }
            if (i + 1 >= argc) throw std::invalid_argument(arg + " needs a value");
            if(arg=="--skater-profile")skater_profile=argv[++i];
            else if(arg=="--skater-rig")skater_rig=argv[++i];
            else if(arg=="--skater-parents")skater_parents=argv[++i];
            else if(arg=="--board-model") { board_model=argv[++i]; explicit_board_model=true; }
            else if(arg=="--render-location") options.shadow_location=argv[++i];
            else if(arg=="--game-data") options.game_big_dir=argv[++i];
            else if(arg=="--joystick") joystick_dir=argv[++i];
            else if(arg=="--ollie-clips") ollie_clips_path=argv[++i];
            else if(arg=="--camera-profile") camera_profile_path=argv[++i];
            else if(arg=="--mission-inspect") mission_inspect=argv[++i];
            else if(arg=="--mission-bundle") mission_bundle=argv[++i];
            else if(arg=="--mission-entry-input") mission_entry_inputs=argv[++i];
            else if(arg=="--camera-trace") camera_trace_every=std::stoull(argv[++i]);
            else if(arg=="--ollie-poses") ollie_pose_path=argv[++i];
            else if(arg=="--menu-open") open_menu=std::string(argv[++i])!="0";
            else if(arg=="--exe-image") menu_options.exe_image=argv[++i];
            else if(arg=="--ollie-test-ticks") ollie_test_ticks=std::stoull(argv[++i]);
            else if(arg=="--crouch-test-ticks") crouch_test_ticks=std::stoull(argv[++i]);
            else if(arg=="--ollie-trace") ollie_trace=true;
            else if(arg=="--gesture-difficulty") gesture_difficulty=static_cast<std::uint32_t>(std::stoul(argv[++i]));
            else if(arg=="--advance-ticks") advance_ticks=std::stoull(argv[++i]);
            else if(arg=="--drive-ticks") drive_ticks=std::stoull(argv[++i]);
            else if(arg=="--test-push") automatic_push=std::stof(argv[++i]);
            else if(arg=="--test-steer") automatic_steer=std::stof(argv[++i]);
            else if(arg=="--push-acceleration") push_acceleration=std::stof(argv[++i]);
            else if(arg=="--steer-degrees") steer_degrees=std::stof(argv[++i]);
            else if(arg=="--inspection-height") inspection_height=std::stof(argv[++i]);
            else if(arg=="--inspection-scale") {inspection_scale=std::stof(argv[++i]);if(!std::isfinite(inspection_scale)||inspection_scale<=0.f)throw std::invalid_argument("inspection scale must be finite and positive");}
            else if (arg == "--frames") options.frames = std::stoull(argv[++i]);
            else if (arg == "--msaa") options.msaa_samples = static_cast<std::uint32_t>(std::stoul(argv[++i]));
            else if (arg == "--screenshot") options.screenshot = argv[++i];
            else throw std::invalid_argument("unknown option " + arg);
        }
        if (options.screenshot && !options.frames) options.frames = 240;
        // Retail shadow inputs (db.big, miscboot.big): the sibling owned data folder by default.
        if (!options.game_big_dir && std::filesystem::exists("../skate 3 data/game/data/big/db.big"))
            options.game_big_dir = "../skate 3 data/game/data/big";
        if(!std::isfinite(push_acceleration)||push_acceleration<0.f||!std::isfinite(steer_degrees)||steer_degrees<0.f||
           !std::isfinite(automatic_push)||std::abs(automatic_push)>1.f||!std::isfinite(automatic_steer)||std::abs(automatic_steer)>1.f||!std::isfinite(inspection_height))
            throw std::invalid_argument("Invalid explicit host test control input");
        if (explicit_board_model && (!profile.board || !std::filesystem::exists(board_model)))
            throw std::invalid_argument("--board-model needs a full-board profile and an existing model bundle");
        if (load_retail_board && profile.board && std::filesystem::exists(board_model)) {
            options.articulated_board_model = board_model;
            options.show_reference_gizmos = false;
            const auto records = build_board_records(*profile.board, reference_board_record_candidate());
            options.board_truck_rest_height=profile.board->truck_y;
            for(unsigned side=0;side<2;++side) {
                auto& matrix=options.board_truck_frames[side];
                for(unsigned c=0;c<4;++c)for(unsigned r=0;r<3;++r)matrix[c*4+r]=f(records.truck_bases[side][c][r]);
                matrix[15]=1.f;
            }
            for (std::size_t i = 0; i < 7; ++i) {
                options.board_part_body_ids[i] = static_cast<std::uint32_t>(i + 1);
                float rotation[4];
                for (unsigned j = 0; j < 4; ++j) rotation[j] = f(records.parts[i].orientation[j]);
                const auto basis = quaternion_to_basis(rotation, QuaternionOrder::xyzw);
                const auto& origin = records.parts[i].pose[3];
                const Vec3 position{f(origin[0]), f(origin[1]), f(origin[2])};
                auto& inverse = options.board_inverse_rest[i];
                for (unsigned row = 0; row < 3; ++row) {
                    inverse[row] = basis[row].x;
                    inverse[4 + row] = basis[row].y;
                    inverse[8 + row] = basis[row].z;
                    inverse[12 + row] = -dot(basis[row], position);
                }
                inverse[15] = 1.f;
            }
        } else {
            wire_volumes = true;
            std::cout << "Retail board not enabled/available; showing GP volumes. Export with tools/retail_board_export.py.\n";
        }

        // Skinned default skater (S3SKTR04 from tools/glb_to_skater.py --skinned-character).
        if(physical_skater&&draw_character&&options.articulated_board_model&&std::filesystem::exists(character_model))options.skinned_character_model=character_model;
        // Normal/roughness maps + dynamically lit board/skater (HOST shading stand-in).
        if(options.articulated_board_model&&std::filesystem::exists("private/skater-materials.s3matx"))options.material_maps="private/skater-materials.s3matx";
        if(native_character&&options.articulated_board_model&&std::filesystem::exists("private/character-native.s3matx")){
#if SKATE3_HAS_NATIVE_CHARACTER
            options.native_material_maps="private/character-native.s3matx";
            std::cout<<"NATIVE_CHARACTER original pixel equations; original diffuse + recipe base/highlight RGB, authored default SH, full-opacity instance; TU3 CSM shadows (static world-shadow map not implemented); S3 color/vertex/SH/frame producers pending\n";
#else
            std::cout<<"NATIVE_CHARACTER unavailable in this binary; regenerate src/generated/character_native.glsl and reconfigure CMake. Using approximate character shading.\n";
#endif
        }
        // HOST: retail pause frontend. Start opens it; while it is open the fixed-step
        // physics simply is not advanced (same as the Space pause), nothing is changed.
        std::unique_ptr<viewer::host::PauseMenuHost> menu;
        bool mission_entries_enabled=!mission_inspect.empty();
#if defined(SKATE3_HAS_MISSIONS)
        mission_entries_enabled=mission_entries_enabled||std::filesystem::exists(viewer::host::resolve_demo_asset(mission_bundle));
#endif
        menu_options.mission_entries=mission_entries_enabled;
        if(menu_enabled||mission_entries_enabled) {
            try { menu=viewer::host::PauseMenuHost::load(menu_options); }
            catch(const std::exception& e) { std::cerr<<"Pause menu unavailable: "<<e.what()<<'\n'; }
            if(!menu) std::cout<<"Pause menu disabled: work/retail-ui not found\n";
            else if(open_menu&&menu_enabled) menu->toggle();
        }
#if defined(SKATE3_HAS_MISSIONS)
        if(mission_entries_enabled&&!menu)throw std::runtime_error("Mission entry presentation needs the original frontend resources under work/retail-ui");
        std::unique_ptr<viewer::host::MissionHost> mission_host;
        if(mission_entries_enabled)mission_host=std::make_unique<viewer::host::MissionHost>(viewer::host::resolve_demo_asset(mission_bundle),mission_inspect);
#else
        if(!mission_inspect.empty())throw std::runtime_error("--mission-inspect needs SKATE3_BUILD_MISSIONS=ON");
#endif
#if defined(SKATE3_HAS_MISSIONS)
        if(mission_host&&menu)mission_host->populate_map(menu->mission_map_model());
#endif
        viewer::DebugViewer viewer(options);
        if(menu) menu->upload(viewer);
        bool menu_overlays_hidden=false;
        const CollisionWorld& world = viewer.collision();
        Vec3 spawn = world.asset().spawn;
#if defined(SKATE3_HAS_MISSIONS)
        if(mission_host&&!mission_inspect.empty()&&mission_host->definition().start){const auto& s=*mission_host->definition().start;spawn={s[12],s[13],s[14]};}
#endif
        DeckLab lab(profile);
        std::vector<unsigned> character_part;std::array<Mat4,24> character_bind_inverse{};
        bool reset_since_snapshot=true;
        const auto drop = [&] { lab.reset({spawn.x, spawn.y + 1.f, spawn.z});reset_since_snapshot=true;
#if defined(SKATE3_HAS_MISSIONS)
            if(mission_host)mission_host->reset();
#endif
        };
        drop();
#if defined(SKATE3_HAS_SKATER_DRIVES)
        if(physical_skater){
            auto data=SkaterProfile::read(skater_profile);auto rig=SkaterRigPose::read(skater_rig);auto top=SkaterJointTopology::read(skater_parents,data);
            PoseWords root{0x3f800000,0,0,0,0,0x3f800000,0,0,0,0,0x3f800000,0,lab.body()[4],lab.body()[5],lab.body()[6],0};
            lab.attach_skater(SkaterAssembly(std::move(data),std::move(rig),std::move(top),root,profile.simulation,cull_all_skater_pairs()));
            std::cout<<"PHYSICAL_SKATER static bind-pose HOST carrier; explicit self-cull-all constructor input; no animation/IK; native normal board/skater groups filtered\n";
            const auto names=viewer.character_joint_names();const auto parents=viewer.character_joint_parents();
            if(!names.empty()){const auto& prof=lab.skater()->profile();const auto rig_pose=SkaterRigPose::read(skater_rig);const auto ops=reference_skater_spawn_candidate();
                for(unsigned i=0;i<24;++i)character_bind_inverse[i]=multiply(inverse_affine(pose_matrix(physics_bone_frame(prof.bones[i],ops))),inverse_affine(pose_matrix(rig_pose.parts[i])));
                character_part.resize(names.size());
                for(std::size_t j=0;j<names.size();++j){int joint=static_cast<int>(j),part=-1;
                    while(joint>=0&&part<0){auto n=names[joint];if(const auto at=n.find("_REPARENTED");at!=std::string::npos)n=n.substr(0,at);part=prof.bone_index(n);if(part<0)joint=parents[joint];}
                    character_part[j]=static_cast<unsigned>(part<0?0:part);}
                std::cout<<"SKINNED_SKATER joints="<<names.size()<<" posed from the 24 physical parts (HOST presentation; H shows volumes)\n";}
        }
#else
        if(physical_skater)throw std::runtime_error("Physical skater needs regenerated spawn/joint/drive transcriptions");
#endif
        std::vector<BodyWords> previous_board(lab.bodies().begin(),lab.bodies().end());
#if defined(SKATE3_HAS_SKATER_DRIVES)
        std::array<BodyWords,26> previous_actor{};
#endif
        std::optional<ClipLibrary> ollie_clips;
        if(std::filesystem::exists(ollie_clips_path)&&profile.jump&&lab.has_hook())ollie_clips=ClipLibrary::read(ollie_clips_path.string());
        std::optional<OllieRunner> ollie;
        std::optional<AnimationPoseLibrary> ollie_poses;
        if(ollie_clips)ollie_poses=AnimationPoseLibrary::read(ollie_pose_path);
        // Clip-driven skater when the pose export carries the 24 mapped parts (S3POSE03).
        const bool skater_clips=lab.skater()&&ollie_poses&&ollie_poses->clips.contains("R_IDLE_RIDE_N_0_CYC")&&
            ollie_poses->clips.at("R_IDLE_RIDE_N_0_CYC").frames.front().parts.has_value();
        float ride_time=0.f,crouch_time=0.f,crouch_amount=0.f;int crouch_grace=0;
        for(const char* name:{"R_ANTIC_CROUCH_HIGHOLLIE_N_0_INTO","R_ANTIC_OLLIE_N_0_CYC"})
            if(skater_clips&&!ollie_poses->clips.contains(name))throw std::runtime_error(std::string("Pose export lacks ")+name);
        if(lab.skater())std::cout<<(skater_clips?"SKATER_CLIPS riding cycle R_IDLE_RIDE_N_0_CYC + ollie clips drive the bone drives (HOST clip feed)":"SKATER_CLIPS unavailable: static bind pose")<<'\n';
        const auto capture_previous=[&]{previous_board.assign(lab.bodies().begin(),lab.bodies().end());
#if defined(SKATE3_HAS_SKATER_DRIVES)
            if(lab.skater())for(unsigned i=0;i<26;++i)previous_actor[i]=lab.skater()->state.parts[i].body;
#endif
        };
        capture_previous();
        const auto fixed_tick=[&]{
            capture_previous();
#if defined(SKATE3_HAS_SKATER_DRIVES)
            if(skater_clips){ // HOST clip sequence: ride <-> stick-phased crouch -> ollie clips -> ride
                const float dt=lab.timestep();
                const auto length=[&](const char* name){const auto& c=ollie_poses->clips.at(name);return static_cast<float>(c.frames.size())/c.fps;};
                const auto loop=[&](const char* name,float& t){t=std::fmod(t+dt,length(name));return ollie_poses->key(name,t);};
                // R_ANTIC_CROUCH_HIGHOLLIE_N_0_INTO runs crouched (hips 0.49 m) -> standing (0.86 m): the
                // stick deflection selects its phase (full down = frame 0); full deflection holds the
                // R_ANTIC_OLLIE_N_0_CYC crouch loop. Phase mapping is HOST until the graph's phase owner is ported.
                if(crouch_grace>0)--crouch_grace;
                if(ollie)target_clip_skater(lab,ollie_poses->key(ollie->clip_name(),ollie->clip_time()));
                else if(crouch_amount>=.95f)target_clip_skater(lab,loop("R_ANTIC_OLLIE_N_0_CYC",crouch_time));
                else if(crouch_amount>.05f){crouch_time=0.f;const float into=length("R_ANTIC_CROUCH_HIGHOLLIE_N_0_INTO");
                    target_clip_skater(lab,ollie_poses->key("R_ANTIC_CROUCH_HIGHOLLIE_N_0_INTO",(1.f-crouch_amount)*into));}
                else{crouch_time=0.f;target_clip_skater(lab,loop("R_IDLE_RIDE_N_0_CYC",ride_time));}
            }else target_static_skater(lab);
#endif
            lab.tick(world);
#if defined(SKATE3_HAS_MISSIONS)
            if(mission_host){const auto& b=lab.body();mission_host->step({f(b[4]),f(b[5]),f(b[6])},lab.ticks());}
#endif
        };
        for(std::uint64_t i=0;i<advance_ticks;++i)fixed_tick();
        const auto control_tick = [&](float push,float steer,bool brake=false) {
            // Positive host steer means left. The earlier negation turned the board
            // right for left input (user-tested with the controller, 2026-10-25).
            const float target=steer==0.f?0.f:steer*steer_degrees*0.017453292519943295f;
            if(lab.full_board())lab.set_truck_targets({std::bit_cast<std::uint32_t>(target),std::bit_cast<std::uint32_t>(target)});
            viewer.set_board_steering({target,target});
            const auto& body=lab.body();
            // Explicit HOST input, not the original skater push/lean controller.
            const Vec3 forward{f(body[24]),f(body[25]),f(body[26])};
            if(brake) {
                const float speed=dot(Vec3{f(body[8]),f(body[9]),f(body[10])},forward);
                const float delta=-std::copysign(std::min(std::abs(speed),push_acceleration*lab.timestep()),speed);
                if(delta!=0.f)lab.add_velocity(forward*delta);
            } else if(push!=0.f)lab.add_velocity(forward*(push*push_acceleration*lab.timestep()));
            fixed_tick();
        };
        for(std::uint64_t i=0;i<drive_ticks;++i)control_tick(automatic_push,automatic_steer);
        if(drive_ticks) {
            const auto& b=lab.body();
            std::cout<<"TEST_DRIVE ticks="<<drive_ticks<<" position="<<f(b[4])<<','<<f(b[5])<<','<<f(b[6])
                     <<" forward="<<f(b[24])<<','<<f(b[25])<<','<<f(b[26])<<" velocity="<<f(b[8])<<','<<f(b[9])<<','<<f(b[10])<<'\n';
        }
        const std::uint32_t deck_id = lab.full_board()?7u:1u;
        for(std::size_t i=0;i<lab.bodies().size();++i)viewer.set_body_shape(static_cast<std::uint32_t>(i+1),{BodyShape::Kind::none,{},0.f,0.f,debug_colour::white,"physical board part"});
        if(advance_ticks&&!options.low_camera){const auto& b=lab.body();const Vec3 center{f(b[4]),f(b[5]),f(b[6])};auto camera=viewer.camera();camera.position=center+(physical_skater?Vec3{2.f,1.4f,2.f}:Vec3{.8f,inspection_height,.8f})*inspection_scale;camera.look_at(center+(physical_skater?Vec3{0,.8f,0}:Vec3{}));viewer.set_camera(camera);viewer.follow(std::nullopt);}
        else viewer.follow(deck_id);
        std::cout << "Dynamic bodies="<<lab.bodies().size()+(physical_skater?26:0)<<" iterations="<<profile.iterations<<" [candidate, not Xbox verified]\n";
        std::cout << "Deck viewer: Up push | Down brake/reverse | Left/Right steer (HOST TEST controls) | Space pause | N step | T reset | H overlay | J board shadow | K dynamic shadows\n"
                     "Orange: deck | cyan: wheels | blue: trucks | yellow: contacts | green: normals\n";

        std::cout<<"HOST control settings: push acceleration="<<push_acceleration<<" m/s^2; steer limit="<<steer_degrees<<" degrees (not retail input parity)\n";
        std::cout<<"XInput: left stick steer | right stick flick-it gestures (shown in title) | hold A/X push | B brake | Back reset | Start pause | RB step | Y forward arrow (keyboard U)\n";
        // Flick-it recognition (82696030 path), sampled once per fixed tick.
        std::optional<GestureInput> gestures;
        // Local fallback for machines without the Rust installation tree: the same owned PAT files under private/joystick.
        if(!std::filesystem::exists(joystick_dir/"skater.pat")&&std::filesystem::exists("private/joystick/skater.pat"))joystick_dir="private/joystick";
        if(std::filesystem::exists(joystick_dir/"skater.pat")) {
            const auto load=[&](const char* name){std::ifstream in(joystick_dir/name,std::ios::binary);std::stringstream t;t<<in.rdbuf();return parse_gesture_patterns(t.str());};
            std::array<std::vector<std::vector<GesturePattern>>,2> files;
            for(const char* n:{"skater.pat","skater90.pat","skaterN90.pat","skater_air.pat","skater_fingerflip.pat"})files[1].push_back(load(n));
            for(const char* n:{"skaterls.pat","skaterstep.pat"})files[0].push_back(load(n));
            gestures.emplace(std::move(files),std::array<std::uint8_t,2>{retail_recognizer_maximum_misses,retail_recognizer_maximum_misses},
                             std::bit_cast<float>(gesture_deadzone_word),reference_gesture_candidate());
            std::cout<<"Gestures: right stick flick-it from "<<joystick_dir.string()<<" (difficulty "<<gesture_difficulty
                     <<" PROVISIONAL)\n";
        } else std::cout<<"Gestures disabled: no skater.pat under "<<joystick_dir.string()<<" (--joystick DIR)\n";
        std::array<std::array<float,2>,2> gesture_axes{};
        std::string last_trick;
        // Ollie: recognized gesture -> T_Ollie runner (stock clips) -> JUMP ->
        // 82D93618 launch -> air (hook angular-only) -> ground on wheel contact.
        BoardPose animation_carrier{};
        enum class Air{ground,takeoff,air} air=Air::ground;
        std::uint64_t launch_tick=0;
        float camera_takeoff_deck_y=0.f;
        if(ollie_clips)std::cout<<"Ollie: flick the right stick down then up (stock T_Ollie clips, easy jump data; crouch/blend/graph timing PROVISIONAL)\n";
        else std::cout<<"Ollie pop disabled: needs private/ollie.s3clips, an S3DECK03 profile and the private hook/jump transcriptions\n";
        const auto start_ollie=[&](float gesture_speed){
            if(!ollie_clips||air!=Air::ground)return;
            // Slot-292 settings (INFERRED anim_motion/jumping) and physics_mode easy +76 from the profile.
            TrickHeightSettings settings{};
            if(profile.jump->anim_motion_jumping)settings=trick_height_settings(*profile.jump->anim_motion_jumping);
            settings.allow_height_override=((profile.jump->modes[0][76/4]>>24)&0xFFu)!=0;
            ollie.emplace(*ollie_clips,settings);
            // HOST: anticipation strength 1.0 = stock R_ANTIC_OLLIE_N_0_* ANTICSTRENGTH; crouch states not ported.
            ollie->start({{"Ollie",1.f},{"GestureSpeed",gesture_speed}},1.f);
            // Explicit HOST carrier until SkeletonRootFrames is ported: freeze
            // the actual deck orientation at takeoff entry. Origin tracks COM.
            const auto& deck=lab.body();
            camera_takeoff_deck_y=f(deck[5]);
            for(unsigned c=0;c<3;++c)for(unsigned k=0;k<3;++k)animation_carrier[c][k]=deck[16+4*c+k];
            // Free-board HOST integration: only constrain animation rotation.
            // The static hook has no translating skater/linear-target owner;
            // enabling its linear spring here brakes the board before JUMP.
            lab.enter_air(); // angular-only hook; Air state below is still takeoff
            air=Air::takeoff;std::cout<<"OLLIE takeoff (gesture speed "<<gesture_speed<<", trick height "<<ollie->trick_height()<<")\n";
        };
        const auto ollie_tick=[&]{
            if(air!=Air::ground&&ollie){
                const auto j=ollie->tick(lab.timestep());
                const auto& sample=ollie_poses->key(ollie->clip_name(),ollie->clip_time());
                const auto& physical=lab.body();
                // Root removal is an affine translation, as in 82BE0318.
                animation_carrier[3]={};
                AnimationPoseFrame origin;origin.com=sample.board[3];
                const auto board_origin=animation_pose_to_world(origin,animation_carrier,reference_query_candidate()).com;
                for(unsigned k=0;k<3;++k)animation_carrier[3][k]=std::bit_cast<std::uint32_t>(f(physical[4+k])-f(board_origin[k]));
                const auto world_pose=animation_pose_to_world(sample,animation_carrier,reference_query_candidate());
                lab.set_hook_target(animation_board_quaternion(world_pose.board,reference_joint_build_candidate()),world_pose.board);
                if(air==Air::takeoff&&j.jump){
                    auto in=lab.jump_inputs(0); // physics_mode easy
                    const auto& deck=lab.body();
                    const auto put=[&](unsigned byte,float x,float y,float z){in.processed[byte/4]=std::bit_cast<std::uint32_t>(x);in.processed[byte/4+1]=std::bit_cast<std::uint32_t>(y);in.processed[byte/4+2]=std::bit_cast<std::uint32_t>(z);};
                    // Other skater observations remain HOST fields. COM is now
                    // the bind-composed stock 24-part animation COM in world space.
                    put(160,f(deck[24]),f(deck[25]),f(deck[26]));put(352,f(deck[24]),f(deck[25]),f(deck[26]));
                    put(400,f(deck[8]),f(deck[9]),f(deck[10]));put(480,f(deck[4]),f(deck[5]),f(deck[6]));
                    put(544,0,1,0);put(576,0,1,0);
                    // Processed +592: the physical skater's published COM (Skeleton+16144,
                    // 82BD9FB0) when the physical skater is attached; otherwise the
                    // bind-composed animation COM stand-in (HOST).
                    const auto* actor_skater=lab.skater();
                    std::array<std::uint32_t,3> com592{world_pose.com[0],world_pose.com[1],world_pose.com[2]};
                    if(actor_skater)for(unsigned k=0;k<3;++k)com592[k]=actor_skater->com.centre_of_mass[k];
                    put(592,f(com592[0]),f(com592[1]),f(com592[2]));put(704,f(deck[8]),f(deck[9]),f(deck[10]));
                    in.processed[2468/4]=0x00400000u|(j.prepare_jump?0x00200000u:0u);in.processed[2624/4]=std::bit_cast<std::uint32_t>(j.jump_strength);
                    in.processed[2648/4]=deck[37];in.processed[2656/4]=std::bit_cast<std::uint32_t>(std::sqrt(f(deck[8])*f(deck[8])+f(deck[10])*f(deck[10])));
                    const auto jump=lab.launch_jump(in);
                    if(ground_jump_active(jump)){lab.enter_air();air=Air::air;launch_tick=lab.ticks();
                        std::cout<<"OLLIE pop: strength "<<j.jump_strength<<" velocity y "<<f(jump[1])<<" m/s; COM height "<<f(com592[1])-f(deck[5])<<" m ("<<(lab.skater()?"physical skater":"animation stand-in")<<")\n";
                        viewer.set_status("Ollie pop "+std::to_string(f(jump[1]))+" m/s");}
                }
                if(air==Air::takeoff&&ollie->state()=="InAir"){lab.enter_ground();air=Air::ground;ollie.reset();} // no launch
            }
            if(air==Air::air&&lab.ticks()>launch_tick+10){
                bool wheels=false;for(const auto& c:lab.last_contacts())wheels=wheels||(c.body_a<4&&c.normal.y>.5f);
                if(wheels){lab.enter_ground();lab.restore_linear_drag();air=Air::ground;ollie.reset();std::cout<<"OLLIE landed\n";}
            }
        };
        // Retail Low camera (research/CAMERA.md): shots, trackers and framing from the retail camera attributes.
        // HOST inputs: deck/skater state from the lab, flat-floor ballistic prediction, steer as animation lean.
        std::optional<CameraRig> camera_rig;CameraView camera_previous,camera_current;bool camera_started=false;std::uint64_t camera_ticks=0;bool camera_was_air=false;
        if(retail_camera&&std::filesystem::exists(camera_profile_path)){
            camera_rig.emplace(CameraProfile::read(camera_profile_path));
            camera_rig->set_collision([&world](const CamVec& a,const CamVec& b,float radius)->std::optional<CameraHit>{ // TU3 fat-line sweep (swept sphere vs triangles)
                const auto hit=fat_line_query(world,Vec3{a[0],a[1],a[2]},Vec3{b[0],b[1],b[2]},radius);
                if(!hit)return std::nullopt;
                return CameraHit{hit->fraction,{hit->position.x,hit->position.y,hit->position.z},{hit->normal.x,hit->normal.y,hit->normal.z}};});
            if(camera_shake){ // stock .shk samples (extract with skate3_big_extract miscload.big 1.shk private/stock/data/camera/1.shk, same for 2.shk)
                const auto shake_dir=camera_profile_path.parent_path()/"stock/data/camera";
                const bool shaken=camera_rig->load_shake_file(0,shake_dir/"1.shk")&&camera_rig->load_shake_file(1,shake_dir/"2.shk");
                std::cout<<(shaken?"Camera shake: stock .shk samples loaded\n":"Camera shake: .shk files missing, camera does not shake\n");
            }
            std::cout<<"Camera: retail Low camera from "<<camera_profile_path.string()<<(camera_goofy?" (goofy stance mirroring)":"")<<"\n";
        } else std::cout<<"Camera: built-in low-follow approximation (no "<<camera_profile_path.string()<<"; run skate3_camera_profile)\n";
        float camera_takeoff_vy=0.f;CamVec camera_launch{};bool camera_force_reset=false;
        const auto camera_tick=[&](float push,float steer){
            if(!camera_rig)return;
            const auto& deck=lab.body();const auto v3=[&](unsigned i){return CamVec{f(deck[i]),f(deck[i+1]),f(deck[i+2])};};
            CameraSubject s;s.deck_position=v3(4);s.velocity=v3(8);s.deck_x=v3(16);s.deck_y=v3(20);s.deck_z=v3(24);CamVec reck_up=s.deck_y; // HOST fallback: physical deck up; native reckoning publication is not connected in this camera-only port
            s.up=reck_up;s.ground_normal=reck_up;s.board=s.deck_position;
            s.com={s.deck_position[0]+reck_up[0]*.95f,s.deck_position[1]+reck_up[1]*.95f,s.deck_position[2]+reck_up[2]*.95f};s.hips=s.com;
            // HOST: the retail camera reads the reckoned (animation-driven) COM, which stays above the board. The physical skater's COM kicks 0.4 m forward
            // at the pop (see research/CAMERA.md), so the camera uses the board-tied stand-in above instead of lab.skater()->com / hips.
            s.damped_com=s.com;s.head={s.hips[0]+reck_up[0]*.6f,s.hips[1]+reck_up[1]*.6f,s.hips[2]+reck_up[2]*.6f};s.left_foot=s.right_foot=s.deck_position;
            const float along=s.velocity[0]*s.deck_z[0]+s.velocity[1]*s.deck_z[1]+s.velocity[2]*s.deck_z[2];
            const bool grounded=air==Air::ground;
            s.goofy=camera_goofy;s.preparing_to_jump=crouch_amount>0.f&&grounded;s.pushing=push>.1f&&grounded;s.pushable_speed=std::fabs(along)<6.f;
            s.in_ground_physics=air!=Air::air;s.steering={steer,steer,steer,0.f};
            s.trajectory_valid=air==Air::air;
            if(s.trajectory_valid){ // flat-floor ballistic prediction from the takeoff point (HOST; the game publishes the KnownAir trajectory)
                const float g=9.8f,vy=s.velocity[1],h=std::max(0.f,s.deck_position[1]-camera_takeoff_deck_y);
                const float remaining=(vy+std::sqrt(std::max(0.f,vy*vy+2.f*g*h)))/g;
                const float elapsed=static_cast<float>(lab.ticks()-launch_tick)*static_cast<float>(lab.timestep());
                if(!camera_was_air){camera_launch=s.deck_position;camera_takeoff_vy=std::max(vy,0.f);}
                const float apex_time=camera_takeoff_vy/g;
                s.trajectory_time=elapsed;s.trajectory_duration=elapsed+remaining;s.apex_time=apex_time;
                s.launch_position=camera_launch;s.launch_position[1]=camera_takeoff_deck_y;
                const CamVec horiz{s.velocity[0],0.f,s.velocity[2]};
                s.landing_position={s.deck_position[0]+horiz[0]*remaining,camera_takeoff_deck_y,s.deck_position[2]+horiz[2]*remaining};
                s.apex_position={camera_launch[0]+horiz[0]*apex_time,camera_takeoff_deck_y+camera_takeoff_vy*camera_takeoff_vy/(2.f*g),camera_launch[2]+horiz[2]*apex_time};
                const float hl=std::hypot(horiz[0],horiz[2]);s.trajectory_heading=hl>1e-4f?CamVec{horiz[0]/hl,0.f,horiz[2]/hl}:s.deck_z;
            }
            { // a teleport (T / back button, respawn) or any jump larger than 2 m resets the camera instead of letting it travel there
                static CamVec last_deck{};const float jx=s.deck_position[0]-last_deck[0],jy=s.deck_position[1]-last_deck[1],jz=s.deck_position[2]-last_deck[2];
                s.reset=camera_force_reset||(camera_started&&jx*jx+jy*jy+jz*jz>4.f);camera_force_reset=false;last_deck=s.deck_position;
            }
            camera_was_air=s.trajectory_valid;
            ++camera_ticks;
            camera_previous=camera_current;camera_rig->update(s,static_cast<float>(lab.timestep()));camera_current=camera_rig->view();
            if(!camera_started){camera_previous=camera_current;camera_started=true;}
            if(camera_trace_every&&camera_ticks%camera_trace_every==0){char dbg[200];float clearance=-99.f;{const auto& v=camera_rig->view();const auto g=world.debug_raycast(Vec3{v.position[0],v.position[1]+1.f,v.position[2]},Vec3{0.f,-1.f,0.f},50.f,false);if(g)clearance=v.position[1]-(v.position[1]+1.f-g->distance);}
                std::snprintf(dbg,sizeof dbg," DECK %.5f %.5f %.5f fwd_heading %.4f speed %.4f up_y %.5f steer %.3f push %.3f clear %.3f",s.deck_position[0],s.deck_position[1],s.deck_position[2],std::atan2(s.deck_z[0],s.deck_z[2])*57.29578f,std::hypot(s.velocity[0],s.velocity[2]),s.deck_y[1],steer,push,clearance);std::cout<<"tick "<<lab.ticks()<<' '<<camera_rig->describe()<<dbg;{const auto bodies=lab.bodies();std::cout<<" BODIES";for(std::size_t n=0;n<bodies.size()&&n<8;++n)std::cout<<' '<<f(bodies[n][4])<<','<<f(bodies[n][5])<<','<<f(bodies[n][6]);if(lab.skater()){const auto& h=lab.skater()->state.parts[23].body;std::cout<<" HIPS "<<f(h[4])<<','<<f(h[5])<<','<<f(h[6]);}}std::cout<<std::endl;}
        };
        if(ollie_test_ticks) {
            if(!ollie_clips||!ollie_poses)throw std::runtime_error("Ollie automation needs stock clips and bind-composed poses");
            const auto horizontal_speed=[&]{return std::hypot(f(lab.body()[8]),f(lab.body()[10]));};
            const float initial_speed=horizontal_speed();
            if(crouch_test_ticks){for(std::uint64_t t=0;t<crouch_test_ticks;++t){crouch_amount=std::min(1.f,static_cast<float>(t+1)/10.f);ollie_tick();control_tick(0,0);camera_tick(0.f,0.f);
#if defined(SKATE3_HAS_SKATER_DRIVES)
                if(ollie_trace&&lab.skater())std::cout<<"CROUCH "<<t<<" amount "<<crouch_amount<<" hips_above_deck "<<f(lab.skater()->state.parts[23].body[5])-f(lab.body()[5])<<'\n';
#endif
            }crouch_amount=0.f;}
            start_ollie(1.f);float apex=f(lab.body()[5]);const float initial=apex;
            for(std::uint64_t tick=0;tick<ollie_test_ticks;++tick){ollie_tick();control_tick(0,0);camera_tick(0.f,0.f);apex=std::max(apex,f(lab.body()[5]));
                if(ollie_trace){std::cout<<"TRACE "<<tick<<" deck_y "<<f(lab.body()[5])<<" deck_vy "<<f(lab.body()[9]);
#if defined(SKATE3_HAS_SKATER_DRIVES)
                    if(lab.skater())std::cout<<" hips_y "<<f(lab.skater()->state.parts[23].body[5])<<" com_y "<<f(lab.skater()->com.centre_of_mass[1]);
#endif
                    std::cout<<'\n';}}
            std::cout<<"POSE_OLLIE ticks="<<ollie_test_ticks<<" rise="<<apex-initial<<" state="<<static_cast<int>(air)<<" speed_before="<<initial_speed<<" speed_after="<<horizontal_speed()<<'\n';
            if(!options.low_camera){const auto& b=lab.body();const Vec3 centre{f(b[4]),f(b[5]),f(b[6])};auto camera=viewer.camera();camera.position=centre+Vec3{.8f,inspection_height,.8f}*inspection_scale;camera.look_at(centre);viewer.set_camera(camera);viewer.follow(std::nullopt);}
        }
        const auto gesture_tick=[&]{
            if(!gestures)return;
            for(const auto& e:gestures->tick(gesture_axes,gesture_difficulty)) {
                char text[96];
                std::snprintf(text,sizeof text,"%s stick%u strength %.2f (tick %llu)",e.name.c_str(),e.stick,e.strength,
                              static_cast<unsigned long long>(lab.ticks()));
                last_trick=text;
                if(e.name=="Ollie"&&e.stick==1)start_ollie(e.strength);
                std::cout<<"GESTURE "<<text<<'\n';
                viewer.set_status("Gesture: "+last_trick);
            }
        };
        bool paused = start_paused;
        std::cout<<"POSE_PRESENTATION "<<(interpolate_poses?"interpolated (physics unchanged)":"raw fixed ticks")<<'\n';
        viewer::host::RawPad previous_pad{};
        int controller_slot=-1;
        double accumulator = 0.0;
        const double step = lab.timestep();
        auto previous = std::chrono::steady_clock::now();
        while (viewer.frame()) {
            const auto now = std::chrono::steady_clock::now();
            const double frame_seconds = std::min(std::chrono::duration<double>(now - previous).count(), 0.25);
            accumulator += frame_seconds;
            previous = now;
            XINPUT_STATE pad_state{};
            int found_slot=-1;
            if(controller_enabled)for(DWORD slot=0;slot<XUSER_MAX_COUNT;++slot)
                if(XInputGetState(slot,&pad_state)==ERROR_SUCCESS){found_slot=static_cast<int>(slot);break;}
            if(found_slot!=controller_slot) {
                controller_slot=found_slot;previous_pad={};
                std::cout<<"XInput "<<(found_slot>=0?"connected slot ":"disconnected ")<<found_slot<<'\n';
            }
            viewer::host::RawPad raw_pad{};
            if(found_slot>=0) {
                const WORD buttons=pad_state.Gamepad.wButtons;
                raw_pad={pad_state.Gamepad.sThumbLX,(buttons&(XINPUT_GAMEPAD_A|XINPUT_GAMEPAD_X))!=0,
                    (buttons&XINPUT_GAMEPAD_B)!=0,(buttons&XINPUT_GAMEPAD_START)!=0,
                    (buttons&XINPUT_GAMEPAD_BACK)!=0,(buttons&XINPUT_GAMEPAD_RIGHT_SHOULDER)!=0,
                    (buttons&XINPUT_GAMEPAD_Y)!=0,pad_state.Gamepad.sThumbLY,pad_state.Gamepad.sThumbRX,pad_state.Gamepad.sThumbRY};
            }
            bool menu_open=false;
#if defined(SKATE3_HAS_MISSIONS)
            bool mission_consumed=false;
            if(mission_host){
                std::string action;std::istringstream commands(mission_entry_inputs);std::string token;
                while(std::getline(commands,token,',')){const auto colon=token.find(':');if(colon!=std::string::npos&&std::stoull(token.substr(0,colon))==viewer.presented_frames())action=token.substr(colon+1);}
                // Deterministic frontend smoke inputs; normal pad/key routes stay above/below.
                if(menu){
                    if(action=="pause")menu->toggle();
                    else if(action=="select")menu->input(assets::FeInput::select);
                    else if(action=="down")menu->input(assets::FeInput::down);
                    else if(action=="back")menu->input(assets::FeInput::back);
                    else if(action=="tab_next")menu->input(assets::FeInput::tab_next);
                    else if(action=="tab_previous")menu->input(assets::FeInput::tab_previous);
                }
                mission_consumed=mission_host->input(pad_state.Gamepad.wButtons,viewer.key_pressed(VK_F3),viewer.key_pressed(VK_RETURN),viewer.key_pressed(VK_BACK),menu&&menu->active(),action);
                if(menu)mission_host->fill(menu->mission_entry_model());
            }
#endif
            if(menu) {
                WORD menu_buttons=found_slot>=0?pad_state.Gamepad.wButtons:0;
                // Keyboard stand-ins: Tab = Start, arrows = D-pad, Enter = A, Backspace = B.
                if(viewer.key_down(VK_TAB))menu_buttons|=XINPUT_GAMEPAD_START;
                if(menu->active()) {
                    if(viewer.key_down(VK_UP))menu_buttons|=XINPUT_GAMEPAD_DPAD_UP;
                    if(viewer.key_down(VK_DOWN))menu_buttons|=XINPUT_GAMEPAD_DPAD_DOWN;
                    if(viewer.key_down(VK_LEFT))menu_buttons|=XINPUT_GAMEPAD_DPAD_LEFT;
                    if(viewer.key_down(VK_RIGHT))menu_buttons|=XINPUT_GAMEPAD_DPAD_RIGHT;
                    if(viewer.key_down(VK_RETURN))menu_buttons|=XINPUT_GAMEPAD_A;
                    if(viewer.key_down(VK_BACK))menu_buttons|=XINPUT_GAMEPAD_B;
                }
                if(!menu_enabled)menu_buttons&=static_cast<WORD>(~XINPUT_GAMEPAD_START);
                if(menu->in_challenge_map()){
                    // Original map tabs show LT/RT glyphs; translate their analog
                    // edges into the same FE tab events already used by shoulders.
                    if(pad_state.Gamepad.bLeftTrigger>XINPUT_GAMEPAD_TRIGGER_THRESHOLD)menu_buttons|=XINPUT_GAMEPAD_LEFT_SHOULDER;
                    if(pad_state.Gamepad.bRightTrigger>XINPUT_GAMEPAD_TRIGGER_THRESHOLD)menu_buttons|=XINPUT_GAMEPAD_RIGHT_SHOULDER;
                }
                const bool was_open=menu->active();
                menu->frame(viewer,menu_buttons,options.screenshot?1.0/60.0:frame_seconds);
#if defined(SKATE3_HAS_MISSIONS)
                if(mission_host&&!menu->mission_map_model().teleport_request.empty()){
                    const auto request=std::exchange(menu->mission_map_model().teleport_request,{});
                    const auto p=mission_host->teleport_to(request);spawn={p[0],p[1],p[2]};
                    lab.restore_linear_drag();drop();air=Air::ground;ollie.reset();accumulator=0;camera_force_reset=true;menu->toggle();
                }
#endif
                // Start belongs to the menu; while it is (or just was) open the pad drives the FE only.
                raw_pad.pause=false;
                menu_open=was_open||menu->active();
#if defined(SKATE3_HAS_MISSIONS)
                menu_open=menu_open||mission_consumed||(mission_host&&mission_host->modal());
#endif
                if(menu_open)raw_pad={};
                // Hide debug overlays under the menu; restore the viewer's own defaults when it closes.
                if(menu->active()!=menu_overlays_hidden) {
                    menu_overlays_hidden=menu->active();
                    viewer.set_body_debug_visible(!menu_overlays_hidden);
                    viewer.set_gizmos_visible(menu_overlays_hidden?false:options.show_reference_gizmos);
                }
            }
            const auto pad=viewer::host::decode(raw_pad,previous_pad,XINPUT_GAMEPAD_LEFT_THUMB_DEADZONE);
            gesture_axes=pad.gesture_axes;
            { // HOST: right stick down deflection phases the crouch; after a full crouch the pose is held
              // for 8 ticks so the up-flick passing through neutral does not stand the skater up first.
                const float down=std::clamp(-gesture_axes[1][1],0.f,1.f);
                if(down>=.95f)crouch_grace=8;
                crouch_amount=crouch_grace>0&&down<.95f?1.f:down;
            }
            previous_pad=raw_pad;
            if (!menu_open) {
                if (viewer.key_pressed(VK_SPACE)||pad.pause) paused = !paused;
                if (viewer.key_pressed('H')) wire_volumes = !wire_volumes;
                if (viewer.key_pressed('U')||pad.arrow) forward_arrow = !forward_arrow;
                if (viewer.key_pressed('T')||pad.reset) { lab.restore_linear_drag();drop();air=Air::ground;ollie.reset();accumulator = 0.0;camera_force_reset=true; }
            }
            const float keyboard_push=menu_open?0.f:float(viewer.key_down(VK_UP))-float(viewer.key_down(VK_DOWN));
            const float keyboard_steer=menu_open?0.f:float(viewer.key_down(VK_LEFT))-float(viewer.key_down(VK_RIGHT));
            const float push=pad.push!=0.f?pad.push:keyboard_push!=0.f?keyboard_push:automatic_push;
            const float steer=pad.steer!=0.f?pad.steer:keyboard_steer!=0.f?keyboard_steer:automatic_steer;

            int steps = 0;
            const bool held = paused || menu_open;
            if (held) {
                accumulator = 0.0;
                if (!menu_open && (viewer.key_pressed('N')||pad.step)) { gesture_tick(); ollie_tick(); control_tick(push,steer,pad.brake); camera_tick(push,steer); steps = 1; }
            } else {
                while (accumulator >= step && steps < 8) { gesture_tick(); ollie_tick(); control_tick(push,steer,pad.brake); camera_tick(push,steer); accumulator -= step; ++steps; }
            }

            const auto& body = lab.body();
            if(reset_since_snapshot)capture_previous();
            const float alpha=held||!interpolate_poses?1.f:static_cast<float>(std::clamp(accumulator/step,0.0,1.0));
            const auto deck_index=lab.full_board()?6u:0u;const auto& previous_deck=previous_board[deck_index];
            if(camera_rig&&camera_started){ // presentation: interpolate the tick-rate camera with the same phase as the bodies
                const auto lerp3=[&](float a,float b){return std::lerp(a,b,alpha);};
                FreeFlyCamera cam;cam.position={lerp3(camera_previous.position[0],camera_current.position[0]),lerp3(camera_previous.position[1],camera_current.position[1]),lerp3(camera_previous.position[2],camera_current.position[2])};
                const float dyaw=std::remainder(camera_current.yaw-camera_previous.yaw,6.28318531f);
                cam.yaw=camera_previous.yaw+dyaw*alpha;cam.pitch=lerp3(camera_previous.pitch,camera_current.pitch);cam.fov_y=lerp3(camera_previous.fov_y,camera_current.fov_y);cam.roll=lerp3(camera_previous.roll,camera_current.roll);
                viewer.set_gameplay_camera(cam);
                if(camera_trace_every==1)std::cout<<"FRAME alpha "<<alpha<<" steps "<<steps<<" cam "<<cam.position.x<<' '<<cam.position.y<<' '<<cam.position.z<<" yaw "<<cam.yaw<<" pitch "<<cam.pitch<<" DECKI "<<std::lerp(f(previous_board[lab.full_board()?6u:0u][4]),f(lab.body()[4]),alpha)<<' '<<std::lerp(f(previous_board[lab.full_board()?6u:0u][5]),f(lab.body()[5]),alpha)<<' '<<std::lerp(f(previous_board[lab.full_board()?6u:0u][6]),f(lab.body()[6]),alpha)<<std::endl;
            }
            viewer.set_follow_speed(std::hypot(std::lerp(f(previous_deck[8]),f(body[8]),alpha),std::lerp(f(previous_deck[10]),f(body[10]),alpha)));
            TransformSnapshot snapshot;
            snapshot.sim_tick = lab.ticks();
            const auto bodies=lab.bodies();
            for(std::size_t n=0;n<bodies.size();++n)snapshot.bodies.push_back(viewer::host::interpolate_body(previous_board[n],bodies[n],alpha,static_cast<std::uint32_t>(n+1),reset_since_snapshot));
            if(!viewer.publish(snapshot))throw std::runtime_error(viewer.last_snapshot_error());
            reset_since_snapshot=false;

            auto& draw = viewer.draw();
#if defined(SKATE3_HAS_MISSIONS)
            if(mission_host&&!menu_open)mission_host->draw(draw);
#endif
            if(forward_arrow&&!menu_open) {
                const auto& deck=snapshot.bodies[deck_index];const Vec3 centre{deck.position[0],deck.position[1],deck.position[2]};
                const auto basis=quaternion_to_basis(deck.rotation,QuaternionOrder::xyzw);
                const Vec3 up=basis[1],forward=basis[2];
                const Vec3 origin=centre+up*.04f;
                draw.arrow(origin,origin+forward*.35f,debug_colour::cyan,DebugDepth::on_top);
            }
            const auto volumes=lab.volumes();const auto bindings=lab.volume_bodies();
#if defined(SKATE3_HAS_SKATER_DRIVES)
            if(lab.skater()&&!character_part.empty()){ // HOST skinning: M = P_live x inverse(physics frame) x inverse(RIG bind)
                std::vector<Mat4> joints(character_part.size());std::array<Mat4,24> live{};
                for(unsigned i=0;i<24;++i){const auto pose=viewer::host::interpolate_body(previous_actor[i],lab.skater()->state.parts[i].body,alpha,100+i);
                    const auto basis=quaternion_to_basis(pose.rotation,QuaternionOrder::xyzw);Mat4 m{};
                    for(unsigned c=0;c<3;++c){m[c*4]=basis[c].x;m[c*4+1]=basis[c].y;m[c*4+2]=basis[c].z;}m[12]=pose.position[0];m[13]=pose.position[1];m[14]=pose.position[2];m[15]=1.f;
                    live[i]=multiply(m,character_bind_inverse[i]);}
                for(std::size_t j=0;j<joints.size();++j)joints[j]=live[character_part[j]];
                viewer.set_character_joint_poses(std::move(joints));
            }
            if(lab.skater()&&(character_part.empty()||wire_volumes)){const auto actor_volumes=lab.skater()->volumes();for(unsigned i=1;i<26;++i){if(i>=24&&!wire_volumes)continue;const auto& current=lab.skater()->state.parts[i].body;const auto pose=viewer::host::interpolate_body(previous_actor[i],current,alpha,100+i);draw_volume(draw,actor_volumes[i],i<24?debug_colour::cyan:debug_colour::yellow,current,pose);}}
#endif
            if (wire_volumes) for(std::size_t i=0;i<volumes.size();++i){const auto colour=!lab.full_board()||bindings[i]==6?debug_colour::orange:bindings[i]<4?0xffffff00u:0xffff8040u;draw_volume(draw,volumes[i],colour,bodies[bindings[i]],snapshot.bodies[bindings[i]]);}
            if (wire_volumes) for (const auto& c : lab.last_contacts()) {
                draw.line(c.a, c.b, debug_colour::yellow, DebugDepth::on_top);
                draw.arrow(c.b, c.b + c.normal * 0.1f, debug_colour::green, DebugDepth::on_top);
            }

            char status[200];
            std::snprintf(status, sizeof status, "tick %llu | bodies %zu | contacts %zu | y %.3f | vy %.3f%s",
                          static_cast<unsigned long long>(lab.ticks()), lab.bodies().size()+(physical_skater?26:0),lab.last_contacts().size(),
                          f(body[5]), f(body[9]), paused ? " | PAUSED" : "");
#if defined(SKATE3_HAS_MISSIONS)
            viewer.set_status(menu&&menu->active()?std::string(menu->status()):mission_host?mission_host->status():std::string(status));
#else
            viewer.set_status(menu&&menu->active()?std::string(menu->status()):std::string(status));
#endif
        }
        if(options.frames&&options.low_camera){const auto& b=lab.body();const auto delta=viewer.camera().position-Vec3{f(b[4]),f(b[5]),f(b[6])};
            const auto forward=normalize(Vec3{f(b[24]),0,f(b[26])});const auto side=Vec3{forward.z,0,-forward.x};
            std::cout<<"CAMERA_CHECK forward_offset="<<dot(delta,forward)<<" side_offset="<<dot(delta,side)<<" (negative forward = behind deck)\n";}
        if(menu&&menu->mission_entry_screen())for(const auto& warning:menu->mission_entry_screen()->warnings())std::cout<<"ENTRY_UI "<<warning<<'\n';
        return viewer.validation_messages() == 0 ? 0 : 5;
    } catch (const std::exception& e) {
        std::cerr << "ERROR: " << e.what() << '\n';
        return 1;
    }
}
