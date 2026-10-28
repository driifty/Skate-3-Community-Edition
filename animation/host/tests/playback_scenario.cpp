// Scripted playback scenario over the stock banks, printed per tick in the
// same format as animation/host/tools/rust_playback_reference (the Rust
// reference's skate-core trees, transitions and pose maths).
// Usage: skate3_anim_playback_scenario ASSET_ROOT SCENARIO.txt [--sampling decoded|vbr] [--packed-phase-blend]
//        skate3_anim_playback_scenario ASSET_ROOT --describe NAME...
// Scenario lines: flags HEX | play NAME KIND SECONDS UNDER MATCHING SPEED [START]
//                 param NAME VALUE NORMALIZED | tick COUNT [CULL_HEX]
// Per tick (actor order 82593xxx): apply_parameters, advance(1/60), refresh
// attributes, evaluate (update_history), pose evaluation.
#include "skate3/anim/stock_animation.hpp"
#include <bit>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <sstream>

using namespace skate3::anim;
namespace {
void describe(const StockAnimation& stock, const std::string& name) {
    const auto record = stock.metadata().tree(name);
    std::visit([&](const auto* r) {
        using T = std::decay_t<decltype(*r)>;
        if constexpr (std::is_same_v<T, ClipMetadata>) std::printf("%s CLIP frames %g fps %g\n", name.c_str(), std::bit_cast<float>(r->frames_bits), std::bit_cast<float>(r->fps_bits));
        else if constexpr (std::is_same_v<T, PhaseBlendMetadata>) std::printf("%s PHASEBLEND param %s children %zu\n", name.c_str(), r->parameter.c_str(), r->children.size());
        else if constexpr (std::is_same_v<T, BlendSpaceMetadata>) {
            std::printf("%s BLENDSPACE params", name.c_str());
            for (const auto& p : r->parameters) std::printf(" %s", p.c_str());
            std::printf(" children %zu\n", r->children.size());
        } else if constexpr (std::is_same_v<T, SelectionSpaceMetadata>) {
            std::printf("%s SELECTION params", name.c_str());
            for (const auto& p : r->parameters) std::printf(" %s", p.name.c_str());
            std::printf(" candidates %zu\n", r->candidates.size());
        } else std::printf("%s SELECTOR param %s default %s\n", name.c_str(), r->parameter.c_str(), r->default_child.c_str());
    }, record);
}
} // namespace

int main(int argc, char** argv) {
    try {
        if (argc < 3) throw std::runtime_error("usage: ASSET_ROOT SCENARIO [--sampling decoded|vbr] | ASSET_ROOT --describe NAME...");
        StockAnimation stock(argv[1]);
        if (std::string(argv[2]) == "--describe") {
            std::vector<std::string> names(argv + 3, argv + argc);
            if (names.size() == 1 && names[0].starts_with("@")) {
                std::ifstream list(names[0].substr(1));
                names.clear();
                for (std::string n; std::getline(list, n);)
                    if (!n.empty()) names.push_back(n);
            }
            for (const auto& n : names) {
                try {
                    describe(stock, n);
                } catch (const std::exception& e) {
                    std::printf("%s MISSING %s\n", n.c_str(), e.what());
                }
            }
            return 0;
        }
        KeySampling sampling = KeySampling::Decoded;
        bool packed_phase_blend = false;
        for (int i = 3; i < argc; ++i) {
            const std::string option = argv[i];
            if (option == "--sampling" && i + 1 < argc) sampling = std::string(argv[++i]) == "vbr" ? KeySampling::VbrBlockBoundary : KeySampling::Decoded;
            else if (option == "--packed-phase-blend") packed_phase_blend = true;
            else throw std::runtime_error("unknown option " + option);
        }
        MotionAnimation animation(stock.tree_factory());
        animation.set_hierarchy(stock.frames().bone_names, stock.frames().mirror_indices);
        PoseEvaluator evaluator(stock, sampling);
        std::ifstream in(argv[2]);
        if (!in) throw std::runtime_error("missing scenario");
        std::string line;
        std::uint64_t tick = 0;
        const float dt = 1.f / 60.f;
        while (std::getline(in, line)) {
            std::istringstream row(line);
            std::string op;
            if (!(row >> op) || op[0] == '#') continue;
            if (op == "flags") {
                std::string hex;
                row >> hex;
                animation.skater_animation_flags = static_cast<std::uint32_t>(std::stoul(hex, nullptr, 16));
            } else if (op == "play") {
                PlaybackRequest r;
                row >> r.animation >> r.transition.kind >> r.transition.seconds >> r.transition.under >> r.transition.matching >> r.speed;
                if (!(row >> r.start_time)) r.start_time = 0.f;
                std::printf("PLAY %s %d\n", r.animation.c_str(), animation.play(r) ? 1 : 0);
            } else if (op == "param") {
                std::string name;
                float value;
                int normalized;
                row >> name >> value >> normalized;
                animation.set_attribute({encode_name(name), value, normalized != 0, -1});
            } else if (op == "tick") {
                int count;
                std::string cull = "3dcccccd";
                row >> count;
                row >> cull;
                for (int k = 0; k < count; ++k, ++tick) {
                    animation.apply_parameters();
                    animation.advance(dt, 0.f);
                    animation.refresh_tree_attributes();
                    const auto commands = animation.evaluate_pose({std::bit_cast<float>(static_cast<std::uint32_t>(std::stoul(cull, nullptr, 16))), true, packed_phase_blend});
                    const auto pose = evaluator.evaluate(commands);
                    std::printf("TICK %llu", static_cast<unsigned long long>(tick));
                    for (const auto& c : commands) {
                        switch (c.kind) {
                        case PoseCommand::Kind::Clip: std::printf(" C:%s:%08x:%08x:%u", c.name.c_str(), std::bit_cast<std::uint32_t>(c.previous_time), std::bit_cast<std::uint32_t>(c.time), c.loops); break;
                        case PoseCommand::Kind::Blend: std::printf(" B:%08x", std::bit_cast<std::uint32_t>(c.weight)); break;
                        case PoseCommand::Kind::ChannelBlend: std::printf(" CB:%08x:%d", std::bit_cast<std::uint32_t>(c.weight), c.flag ? 1 : 0); break;
                        case PoseCommand::Kind::WeightedBlend:
                            std::printf(" W");
                            for (const float w : c.weights) std::printf(":%08x", std::bit_cast<std::uint32_t>(w));
                            break;
                        case PoseCommand::Kind::Pose: std::printf(" P:%s", c.name.c_str()); break;
                        case PoseCommand::Kind::Add: std::printf(" A:%d", c.flag ? 1 : 0); break;
                        case PoseCommand::Kind::Mirror: std::printf(" M:%u", c.trajectory_mode); break;
                        }
                    }
                    std::printf("\nPOSE");
                    for (const auto& s : pose)
                        for (const auto* lane : {&s.scale, &s.rotation, &s.translation})
                            for (const float v : *lane) std::printf(" %08x", std::bit_cast<std::uint32_t>(v));
                    std::printf("\nATTR");
                    for (const auto& a : animation.tree_attributes()) {
                        std::printf(" %08x%08x:%u:%u:%08x:%08x", a.name.words[0], a.name.words[1], a.kind, a.status,
                                    std::bit_cast<std::uint32_t>(a.begin_time), std::bit_cast<std::uint32_t>(a.end_time));
                        for (const auto& p : a.payload) if (p) std::printf(":%08x", *p);
                    }
                    std::printf("\n");
                }
            } else {
                throw std::runtime_error("unknown scenario op " + op);
            }
        }
        return 0;
    } catch (const std::exception& e) {
        std::fprintf(stderr, "SCENARIO_ERROR %s\n", e.what());
        return 1;
    }
}
