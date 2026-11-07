// Board pose equations adapted from skate-3-rust-engine's GPL-3.0 source,
// crates/skate-core/src/physics/skeleton_output/board.rs, (c) its contributors.
#include "skate3/render/visual_map.hpp"
#include <algorithm>
#include <cctype>
#include <iterator>
#include <numeric>
#include <stdexcept>
#include <cmath>
#include <cstring>

namespace skate3::render {

bool retail_material_culls_back(std::string_view name) {
    // RECOVERED (research/CULLING.md): the Attribulator collections whose `effect` (VLT data, parents resolved) selects, in its generated
    // SetTechnique for technique "default", pass 0, the rasterizer state 830782E0 (Xenos cullmode 5, culls CW). Every other material
    // draws two-sided in TU3 (tree / treeanimate / vertexanimate / trafficlight_* / environmentparkalphatest / alphatestdynamicobject /
    // glare / godray use 830782DC, cullmode 4) or has no recovered effect (model_default), and stays unculled.
    static constexpr std::string_view culled[] = {
        "advertisement.default", "basic.default", "building.ceilinglocal", "building.default", "building.interiorcube",
        "defaultenvironment.default", "defaultenvironment.transparent", "dynamicobject.default",
        "environment.decal", "environment.decal2", "environment.decal_simple", "environment.decal_tileable",
        "environment.decal_tileable_simple", "environment.default", "environment.reflective", "environment.reflective_simple",
        "environment.reflective_trans", "environment.transparent", "environmentpark.decal", "environmentpark.diffuse",
        "environmentsimple.alphatest", "environmentsimple.background", "environmentsimple.default", "environmentsimple.diffuse",
        "godray.spotlight", "incandescent.backlit", "incandescent.backlituvscroll", "incandescent.default",
        "incandescent.transparent", "incandescent.videoscreen", "ocean.default", "ocean.reflection", "proxyworld.default",
        "terrain.decal", "terrain.default", "vehicle.default", "vehicle.light", "vehicle.lod01",
        "water.alpha", "water.default", "water.flowing", "water.flowingalpha", "water.skatepark", "water.skatepark_alpha"};
    if (name.starts_with("sky.")) return true; // every material_sky collection uses the sky effect (culls CW)
    return std::find(std::begin(culled), std::end(culled), name) != std::end(culled);
}

std::vector<CullRun> cull_runs(const VisualMapData& data, std::uint32_t first, std::uint32_t count) {
    if (std::size_t{first} + count > data.opaque_indices.size() || count % 3) throw std::invalid_argument("Cull runs outside the opaque indices");
    std::vector<CullRun> runs;
    for (std::uint32_t t = first; t < first + count; t += 3) {
        const auto material = data.vertices.at(data.opaque_indices[t]).material;
        const bool cull = material < data.materials.size() && (data.materials[material].flags & visual_material_flags::culls_back);
        if (runs.empty() || runs.back().cull_back != cull) runs.push_back({t, 0, cull});
        runs.back().count += 3;
    }
    return runs;
}

VisualMapData build_visual_map(const assets::SkateMap& map, const assets::SkaterModel* skater) {
    VisualMapData out;
    out.vertices = map.geometry.vertices;
    out.materials.resize(map.materials.size() + (skater ? skater->materials.size() : 0) + 1);
    for (std::size_t i = 0; i < map.materials.size(); ++i) {
        const auto& m = map.materials[i];
        VisualMaterial& v = out.materials[i + 1];
        v = {m.textures[0], m.textures[1], m.alpha_mode, m.alpha_cutoff};
        if (m.host_dynamic_lit) v.flags |= visual_material_flags::dynamic_lit;
        if (!m.retail) continue;
        const auto texture = [&](std::string_view role) {
            const auto* b = m.retail->binding(role);
            return b ? b->texture : 0u;
        };
        v.decal = texture("decal");
        v.normal = texture("normal");
        v.specular = texture("specular");
        if (const auto* d = m.retail->binding("decal"); d && (d->clamp_u || d->clamp_v))
            v.flags |= visual_material_flags::decal_clamp;
        if (m.retail->shader.starts_with("environment.decal")) v.flags |= visual_material_flags::decal_shader;
        if (m.retail->render_flags & 4u) v.flags |= visual_material_flags::two_sided;
        if (retail_material_culls_back(m.retail->shader)) v.flags |= visual_material_flags::culls_back;
        v.family = m.retail->family;
        // REFERENCE state: Skate 2 simple_materials.wgsl foliage_colour; S3 native state pending.
        if(v.family==9u||v.family==10u||m.retail->shader=="environmentsimple.alphatest")v.alpha_cutoff=30.f/255.f;
        if(m.native_world_params){v.reserved[1]=m.native_world_params;v.flags|=visual_material_flags::native_world;if(v.family==40u)v.flags|=128u;if(v.family==9u||v.family==10u)v.flags|=256u;}
        if (v.family == 0 && m.retail->shader == "environment.transparent") v.family = 16;
        // Only complete height = 6 x width strips become cubes; a legacy single
        // face is never repeated into a fake cube. Shared cubes are bound once.
        if (const auto* e = m.retail->binding("environment"); (v.family == 13 || v.family == 5 || v.family == 6 || v.family == 30 || v.family == 33) && e && e->texture &&
                                                               e->texture <= map.textures.size()) {
            const auto& t = map.textures[e->texture - 1];
            if (t.width && t.height == t.width * 6) {
                auto& cubes = out.environment_textures;
                auto found = std::find(cubes.begin(), cubes.end(), e->texture);
                if (found == cubes.end()) found = cubes.insert(cubes.end(), e->texture);
                v.environment = static_cast<std::uint32_t>(found - cubes.begin() + 1);
            }
        }
    }
    const auto& indices = map.geometry.indices;
    // Opaque map triangles TU3 culls come first, then the two-sided ones, each in source order, so the map's opaque range is two cull
    // runs instead of one per material change (University: 1701). Opaque visibility is decided by the depth test; the source order is
    // the converted file's mesh order, not TU3's sort-key order, so nothing original is lost.
    std::vector<std::uint32_t> two_sided_opaque;
    for (std::size_t t = 0; t + 2 < indices.size(); t += 3) {
        // The reader guarantees all three corners share one material.
        const auto& material = out.materials[map.geometry.vertices[indices[t]].material];
        auto& target = material.alpha_mode == 2 ? out.blend_indices
                     : (material.flags & visual_material_flags::culls_back) ? out.opaque_indices : two_sided_opaque;
        target.insert(target.end(), {indices[t], indices[t + 1], indices[t + 2]});
    }
    out.opaque_indices.insert(out.opaque_indices.end(), two_sided_opaque.begin(), two_sided_opaque.end());
    out.map_opaque_count = static_cast<std::uint32_t>(out.opaque_indices.size());
    out.map_blend_count = static_cast<std::uint32_t>(out.blend_indices.size());
    if (map.unmerged_geometry) out.park_vertex_first = static_cast<std::uint32_t>((*map.unmerged_geometry)[0]);
    for (const auto& v : map.geometry.vertices) out.bounds.include({v.position[0], v.position[1], v.position[2]});
    if (skater) {
        const std::uint32_t vertex_base = static_cast<std::uint32_t>(out.vertices.size());
        out.model_vertex_first = vertex_base;
        out.model_vertex_count = static_cast<std::uint32_t>(skater->vertices.size());
        const std::uint32_t material_base = static_cast<std::uint32_t>(map.materials.size());
        const std::uint32_t texture_base = static_cast<std::uint32_t>(map.textures.size());
        for (std::size_t i = 0; i < skater->materials.size(); ++i) {
            const auto& source = skater->materials[i];
            VisualMaterial material{};
            material.albedo = source.albedo ? texture_base + source.albedo : 0;
            material.alpha_mode = source.alpha_mode;
            material.alpha_cutoff = source.alpha_cutoff;
            material.normal = source.normal ? texture_base + source.normal : 0;
            material.specular = source.specular ? texture_base + source.specular : 0;
            material.reserved[0] = source.params ? texture_base + source.params : 0; // character parameter strip
            material.reserved[1] = source.native_params ? texture_base + source.native_params : 0;
            if (source.dynamic_lit) material.flags |= visual_material_flags::dynamic_lit;
            if (source.native_frame) material.flags |= visual_material_flags::native_frame;
            if (source.hair_passes) {
                material.flags |= visual_material_flags::hair_passes;
                material.alpha_mode = 2;
            }
            // RECOVERED (research/CULLING.md): every Create-A-Skater / board effect (the character.* collections: cac_*, cacstamp_*,
            // character_skin, defaultcharacter*) culls back faces in its default technique. Hair keeps its own two-pass route and
            // any other hair stays two-sided (the hair effects' pass 0 culls front faces). Bundles not named after the retail CAS slots
            // ("Retail_<slot>": living-world pedestrians and vehicles) stay unculled: their recipe material -> collection mapping is
            // not recovered (the pedestrians' livingworld_stamp effect is unculled in TU3).
            if (!source.hair_passes && source.name.starts_with("Retail_") && source.name.find("Hair") == std::string::npos)
                material.flags |= visual_material_flags::culls_back;
            out.materials[material_base + static_cast<std::uint32_t>(i) + 1] = material;
        }
        out.vertices.reserve(out.vertices.size() + skater->vertices.size());
        for (auto vertex : skater->vertices) {
            vertex.material += material_base;
            out.bounds.include({vertex.position[0], vertex.position[1], vertex.position[2]});
            out.vertices.push_back(vertex);
        }
        out.actor_opaque_first = static_cast<std::uint32_t>(out.opaque_indices.size());
        std::vector<std::uint32_t> board_opaque, board_blend, hat_opaque, hat_blend;
        for (std::size_t t = 0; t + 2 < skater->indices.size(); t += 3) {
            const auto i0 = skater->indices[t], i1 = skater->indices[t + 1], i2 = skater->indices[t + 2];
            const auto source_material = skater->vertices[i0].material;
            const auto material = source_material + material_base;
            const bool is_board = source_material > 0 &&
                skater->materials[source_material - 1].name.starts_with("Retail_Skate");
            const bool is_hat = source_material > 0 && skater->materials[source_material - 1].name == "Retail_Hat";
            auto& target = (out.materials[material].flags & visual_material_flags::hair_passes) ? out.hair_indices : out.materials[material].alpha_mode == 2
                ? (is_board ? board_blend : is_hat ? hat_blend : out.blend_indices)
                : (is_board ? board_opaque : is_hat ? hat_opaque : out.opaque_indices);
            target.insert(target.end(), {vertex_base + i0, vertex_base + i1, vertex_base + i2});
        }
        out.actor_opaque_caster_count = static_cast<std::uint32_t>(out.opaque_indices.size()) - out.actor_opaque_first;
        out.opaque_indices.insert(out.opaque_indices.end(), hat_opaque.begin(), hat_opaque.end());
        out.actor_blend_caster_count = static_cast<std::uint32_t>(out.blend_indices.size()) - out.map_blend_count;
        out.blend_indices.insert(out.blend_indices.end(), hat_blend.begin(), hat_blend.end());
        out.actor_opaque_count = static_cast<std::uint32_t>(out.opaque_indices.size()) - out.actor_opaque_first;
        out.board_opaque_first = static_cast<std::uint32_t>(out.opaque_indices.size());
        out.opaque_indices.insert(out.opaque_indices.end(), board_opaque.begin(), board_opaque.end());
        out.board_opaque_count = static_cast<std::uint32_t>(board_opaque.size());
        out.actor_blend_first = static_cast<std::uint32_t>(out.opaque_indices.size() + out.map_blend_count);
        out.actor_blend_count = static_cast<std::uint32_t>(out.blend_indices.size()) - out.map_blend_count;
        out.board_blend_first = static_cast<std::uint32_t>(out.opaque_indices.size() + out.blend_indices.size());
        out.blend_indices.insert(out.blend_indices.end(), board_blend.begin(), board_blend.end());
        out.board_blend_count = static_cast<std::uint32_t>(board_blend.size());
        out.actor_hair_first=static_cast<std::uint32_t>(out.opaque_indices.size()+out.blend_indices.size());
        out.actor_hair_count=static_cast<std::uint32_t>(out.hair_indices.size());
    }
    return out;
}

std::vector<assets::SkateVertex> skin_rigid_vertices(const assets::SkaterModel& model, std::span<const Mat4> poses) {
    if(model.board_rig && model.skin)return skin_character_vertices(model,poses);
    if (model.rigid_bodies.size() != model.vertices.size())
        throw std::invalid_argument("Rigid vertex ownership count differs from geometry");
    auto result = model.vertices;
    for (std::size_t i = 0; i < result.size(); ++i) {
        const auto owner = model.rigid_bodies[i];
        if (owner >= poses.size()) throw std::invalid_argument("Missing rigid vertex pose");
        auto& v = result[i];
        const auto position = transform(poses[owner], {v.position[0], v.position[1], v.position[2], 1.f});
        // S3SKTR07: the normal slot holds authored T; both T and B are plain
        // directions (no renormalization, no SNORM quantization).
        const auto normal = transform(poses[owner], {v.normal[0], v.normal[1], v.normal[2], 0.f});
        for (unsigned a = 0; a < 3; ++a) { v.position[a] = position[a]; v.normal[a] = normal[a]; }
        if (model.native_frames) {
            float bz;
            std::memcpy(&bz, v.tangent_frame, sizeof bz);
            const auto binormal = transform(poses[owner], {v.decal_uv[0], v.decal_uv[1], bz, 0.f});
            v.decal_uv[0] = binormal[0]; v.decal_uv[1] = binormal[1];
            std::memcpy(v.tangent_frame, &binormal[2], sizeof(float));
            continue;
        }
        const auto tangent = transform(poses[owner], {v.tangent_frame[0] / 127.f, v.tangent_frame[1] / 127.f, v.tangent_frame[2] / 127.f, 0.f});
        for (unsigned a = 0; a < 3; ++a)
            v.tangent_frame[a] = static_cast<std::int8_t>(std::lround(std::clamp(tangent[a], -1.f, 1.f) * 127.f));
    }
    return result;
}

std::vector<assets::SkateVertex> skin_character_vertices(const assets::SkaterModel& model, std::span<const Mat4> joints,
                                                         float hand_curl_radians) {
    if (!model.skin || model.skin->joints.size() != model.vertices.size())
        throw std::invalid_argument("Character skin count differs from geometry");
    if (joints.size() != model.skin->joint_names.size()) throw std::invalid_argument("Missing character joint pose");
    if (!std::isfinite(hand_curl_radians)) throw std::invalid_argument("Character hand curl is not finite");
    // HOST presentation fallback (deck viewer --host-hands): the old relaxed curl.
    // The retail finger animation (SkaterLeftHand / SkaterRightHand banks driven by
    // the body clips' blend-pose streams) is the default; this bends the lower,
    // hand-dominated part of the authored mesh instead. Joints below a hand joint
    // (S3SKTR06 finger joints) count as that hand, so the old look survives on the
    // retail skin. A zero curl is exactly the plain linear skinning path. The
    // mirrored signs curl both hands inward.
    struct Hand { int joint{-1}; float minimum_y{}, maximum_y{}; bool found{}; float sign{}; };
    std::array<Hand,2> hands{{{-1,0,0,false,1.f},{-1,0,0,false,-1.f}}}; // right, left
    const auto same=[](std::string_view a,std::string_view b){
        if(a.size()!=b.size())return false;
        for(std::size_t i=0;i<a.size();++i)
            if(std::toupper(static_cast<unsigned char>(a[i]))!=std::toupper(static_cast<unsigned char>(b[i])))return false;
        return true;
    };
    for(std::size_t j=0;j<model.skin->joint_names.size();++j){
        if(same(model.skin->joint_names[j],"RIGHTHAND"))hands[0].joint=static_cast<int>(j);
        if(same(model.skin->joint_names[j],"LEFTHAND"))hands[1].joint=static_cast<int>(j);
    }
    std::vector<int> hand_of(hand_curl_radians!=0.f?model.skin->joint_names.size():0,-1); // 0 right, 1 left
    const auto parent_of=[&](int joint){const auto j=static_cast<std::size_t>(joint);return j<model.skin->joint_parents.size()?model.skin->joint_parents[j]:-1;};
    for(std::size_t j=0;j<hand_of.size();++j)
        for(int a=static_cast<int>(j),steps=0;a>=0&&steps<=static_cast<int>(hand_of.size());a=parent_of(a),++steps){
            if(a==hands[0].joint){hand_of[j]=0;break;}
            if(a==hands[1].joint){hand_of[j]=1;break;}
        }
    const auto hand_weight=[&](std::size_t vertex,int side){float w=0.f;for(unsigned k=0;k<4;++k){const auto joint=model.skin->joints[vertex][k];
        if(joint<hand_of.size()&&hand_of[joint]==side)w+=model.skin->weights[vertex][k];}return w;};
    if(hand_curl_radians!=0.f)for(int side=0;side<2;++side)if(auto& hand=hands[static_cast<std::size_t>(side)];hand.joint>=0){
        for(std::size_t i=0;i<model.vertices.size();++i){
            if(hand_weight(i,side)<=.5f)continue;
            const float y=model.vertices[i].position[1];
            if(!hand.found){hand.minimum_y=hand.maximum_y=y;hand.found=true;}
            else{hand.minimum_y=std::min(hand.minimum_y,y);hand.maximum_y=std::max(hand.maximum_y,y);}
        }
    }
    auto result = model.vertices;
    for (std::size_t i = 0; i < result.size(); ++i) {
        auto& v = result[i];
        std::array<float,3> source_position{v.position[0],v.position[1],v.position[2]};
        std::array<float,3> source_normal{v.normal[0],v.normal[1],v.normal[2]};
        float authored_bz=0.f;if(model.native_frames)std::memcpy(&authored_bz,v.tangent_frame,sizeof authored_bz);
        std::array<float,3> source_tangent=model.native_frames
            ?std::array<float,3>{v.decal_uv[0],v.decal_uv[1],authored_bz}
            :std::array<float,3>{v.tangent_frame[0]/127.f,v.tangent_frame[1]/127.f,v.tangent_frame[2]/127.f};
        if(hand_curl_radians!=0.f)for(int side=0;side<2;++side)if(const auto& hand=hands[static_cast<std::size_t>(side)];hand.found&&hand.maximum_y>hand.minimum_y){
            if(hand_weight(i,side)<=.5f)continue;
            const float hinge=std::lerp(hand.minimum_y,hand.maximum_y,.55f);
            if(source_position[1]>=hinge)continue;
            float t=std::clamp((hinge-source_position[1])/(hinge-hand.minimum_y),0.f,1.f);t=t*t*(3.f-2.f*t);
            const float angle=hand.sign*hand_curl_radians*t,c=std::cos(angle),s=std::sin(angle),dy=source_position[1]-hinge;
            source_position[0]-=s*dy;source_position[1]=hinge+c*dy;
            const auto rotate=[&](std::array<float,3>& q){const float x=q[0],y=q[1];q[0]=c*x-s*y;q[1]=s*x+c*y;};
            rotate(source_normal);rotate(source_tangent);
            break;
        }
        std::array<float, 4> p{}, n{}, tg{};
        for (unsigned k = 0; k < 4; ++k) {
            const float w = model.skin->weights[i][k];
            if (w == 0.f) continue;
            const auto& m = joints[model.skin->joints[i][k]];
            const auto a = transform(m, {source_position[0],source_position[1],source_position[2],1.f});
            const auto b = transform(m, {source_normal[0],source_normal[1],source_normal[2],0.f});
            const auto d = transform(m,{source_tangent[0],source_tangent[1],source_tangent[2],0.f});
            for (unsigned c = 0; c < 3; ++c) { p[c] += w * a[c]; n[c] += w * b[c]; tg[c] += w * d[c]; }
        }
        const float length = std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
        const float tlength = std::sqrt(tg[0] * tg[0] + tg[1] * tg[1] + tg[2] * tg[2]);
        for (unsigned c = 0; c < 3; ++c) {
            v.position[c] = p[c]; v.normal[c] = model.native_frames ? n[c] : length > 0.f ? n[c] / length : v.normal[c];
            if (!model.native_frames && tlength > 0.f) v.tangent_frame[c] = static_cast<std::int8_t>(std::lround(tg[c] / tlength * 127.f));
        }
        if(model.native_frames){v.decal_uv[0]=tg[0];v.decal_uv[1]=tg[1];std::memcpy(v.tangent_frame,&tg[2],sizeof(float));}
    }
    return result;
}

namespace {
Vec3 column(const Mat4& m, unsigned c) { return {m[c*4],m[c*4+1],m[c*4+2]}; }
Mat4 inverse_rigid(const Mat4& m) {
    Mat4 out{1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1};
    for(unsigned r=0;r<3;++r) {
        for(unsigned c=0;c<3;++c) out[c*4+r]=m[r*4+c];
        out[12+r]=-dot(column(m,r),column(m,3));
    }
    return out;
}
Vec3 inverse_direction(const Mat4& m, Vec3 v) { return {dot(column(m,0),v),dot(column(m,1),v),dot(column(m,2),v)}; }
Mat4 rotation_x(float angle) {
    const auto s=std::sin(angle), c=std::cos(angle);
    return {1,0,0,0, 0,c,s,0, 0,-s,c,0, 0,0,0,1};
}
float signed_board_angle(Vec3 a,Vec3 b,Vec3 axis) {
    // 8296EC98 guard and signed 0..2pi result. Presentation host sqrt/acos.
    const float aa=dot(a,a),bb=dot(b,b);
    if(!(aa>.0001f&&bb>.0001f))return 0.f;
    a=a*(1.f/std::sqrt(aa));b=b*(1.f/std::sqrt(bb));
    const float angle=std::acos(std::clamp(dot(a,b),-1.f,1.f));
    return dot(cross(a,b),axis)<0.f?6.2831854820251465f-angle:angle;
}
float wrap_board_angle(float angle) {
    float fraction=angle*.15915493667125702f;fraction-=std::floor(fraction);
    return (fraction-(fraction>.5f?1.f:0.f))*6.2831854820251465f;
}
}

std::array<Mat4,7> board_skin_poses(const assets::SkaterModel::BoardRig& rig,
    const std::array<Mat4,7>& bodies,const std::array<Mat4,2>& truck_frames,
    float rest_height,std::array<float,2> steering,float wobble_tilt,float wobble_squish) {
    // Recovered worker graph, adapted from unchanged Rust skeleton_output/board.rs.
    // Render-only host float policy, not a new native numerical kernel.
    std::array<Mat4,7> global, output;
    const auto& deck=bodies[6];
    global[6]=multiply(deck,rig.bind[6]);
    const std::array<Mat4,2> frames{multiply(truck_frames[0],rotation_x(-steering[0])),
                                    multiply(truck_frames[1],rotation_x(steering[1]))};
    const std::array<Vec3,2> axles{column(bodies[0],3)-column(bodies[1],3),column(bodies[3],3)-column(bodies[2],3)};
    for(unsigned end=0;end<2;++end) {
        Vec3 axle=axles[end];const float len=length(axle);
        axle=inverse_direction(deck,len>1.e-6f?axle*(1.f/len):Vec3{});
        if(dot(axle,axle)<.5f)axle=column(frames[end],2)*(end?-1.f:1.f);
        // Native 82DB9C60 / 82DB9E00 use opposite wheel subtraction order,
        // so BOTH solved axle directions compare with -X. The rear constructor
        // sphere positions do not define this reference: joints exchange their
        // geometric sides as the initial assembly settles.
        const float angle=wrap_board_angle(signed_board_angle(axle,{-1,0,0},column(frames[end],0)));
        const float wobble=wobble_tilt*rig.settings[2];
        const float tilt=std::clamp(-rig.settings[0]*angle+(end?-wobble:wobble),-rig.settings[1],rig.settings[1]);
        const float h0=inverse_direction(deck,column(bodies[end*2],3)-column(deck,3)).y;
        const float h1=inverse_direction(deck,column(bodies[end*2+1],3)-column(deck,3)).y;
        float compression=(h0+h1)*.5f-rest_height;
        if(compression<.001f)compression=0.f; // native 0x3A83126F
        const float displacement=std::clamp(compression-wobble_squish,0.f,rig.settings[3]);
        auto local=multiply(inverse_rigid(rig.bind[6]),rig.bind[4+end]);
        local=multiply(local,rotation_x(tilt));local[13]+=displacement;
        global[4+end]=multiply(global[6],local);
    }
    for(unsigned owner=0;owner<4;++owner) {
        const unsigned end=owner/2, truck=4+end, physical=owner^1u;
        const Vec3 up=inverse_direction(bodies[truck],column(bodies[physical],1));
        const float spin=signed_board_angle(up,{0,1,0},{0,0,1});
        auto local=multiply(inverse_rigid(rig.bind[truck]),rig.bind[owner]);
        local=multiply(local,rotation_x(spin));
        global[owner]=multiply(global[truck],local);
    }
    for(unsigned i=0;i<7;++i)output[i]=multiply(global[i],inverse_rigid(rig.bind[i]));
    return output;
}

std::vector<BlendTriangle> build_blend_triangles(const VisualMapData& data) {
    std::vector<BlendTriangle> out;
    out.reserve(data.map_blend_count / 3);
    for (std::size_t i = 0; i + 2 < data.map_blend_count; i += 3) {
        BlendTriangle t{{data.blend_indices[i], data.blend_indices[i + 1], data.blend_indices[i + 2]}, {}};
        for (const auto index : t.indices) {
            const auto& p = data.vertices[index].position;
            t.centre.x += p[0] / 3.f, t.centre.y += p[1] / 3.f, t.centre.z += p[2] / 3.f;
        }
        out.push_back(t);
    }
    return out;
}

std::vector<std::uint32_t> sort_blend_triangles(std::span<const BlendTriangle> triangles, const std::array<float, 16>& vp) {
    std::vector<std::size_t> order(triangles.size());
    std::iota(order.begin(), order.end(), std::size_t{0});
    // Clip-space w of the centre (column-major view-projection, row 3).
    const auto depth = [&](std::size_t i) {
        const Vec3 p = triangles[i].centre;
        return vp[3] * p.x + vp[7] * p.y + vp[11] * p.z + vp[15];
    };
    std::stable_sort(order.begin(), order.end(), [&](std::size_t a, std::size_t b) { return depth(a) > depth(b); });
    std::vector<std::uint32_t> out;
    out.reserve(triangles.size() * 3);
    for (const auto i : order) out.insert(out.end(), triangles[i].indices.begin(), triangles[i].indices.end());
    return out;
}

} // namespace skate3::render
