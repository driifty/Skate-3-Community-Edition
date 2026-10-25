// Physics-owned live viewer for the free-deck lab: the deck body is stepped by
// the recovered candidates (world dispatch 8277BC58 -> pair queries ->
// TempContactBuffer -> contact builder -> contact iteration -> body update) on
// the original collision, and drawn from its own world-space GP volumes.
//
// NOT gameplay: no skater, pushing, steering, truck/wheel joints or tuning
// beyond the explicit deck profile. Arrow keys add velocity as an explicit
// host TEST input. The renderer is used only through DebugViewer's public API.
#include "skate3/deck_lab.hpp"
#include "skate3/viewer/debug_viewer.hpp"
#include <windows.h>
#include <algorithm>
#include <bit>
#include <chrono>
#include <cstdio>
#include <exception>
#include <iostream>
#include <string>

using namespace skate3;
using namespace skate3::render;
using namespace skate3::research;

namespace {
float f(std::uint32_t w) { return std::bit_cast<float>(w); }
Vec3 at(const GpInstance& gp, unsigned word) { return {f(gp.words[word]), f(gp.words[word + 1]), f(gp.words[word + 2])}; }

// Draws a world-space GP instance from its own words (layouts: world_query.hpp).
void draw_volume(DebugDraw& draw, const GpInstance& gp, std::uint32_t rgba) {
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
} // namespace

int main(int argc, char** argv) {
    try {
        if (argc < 3) {
            std::cerr << "Usage: skate3_deck_viewer PROFILE.s3deck MAP(.skate|.s3collision) [--no-vsync] [--frames N] [--screenshot PNG]\n";
            return 2;
        }
        const auto profile = read_deck_profile(argv[1]);
        viewer::DebugViewerOptions options;
        options.map = argv[2];
        options.title = "skate3_deck_viewer [recovered deck physics candidate - not gameplay]";
        for (int i = 3; i < argc; ++i) {
            const std::string arg = argv[i];
            // Rendering only: physics stays on the profile's fixed timestep (accumulator below).
            if (arg == "--no-vsync") { options.vsync = false; continue; }
            if (i + 1 >= argc) throw std::invalid_argument(arg + " needs a value");
            if (arg == "--frames") options.frames = std::stoull(argv[++i]);
            else if (arg == "--screenshot") options.screenshot = argv[++i];
            else throw std::invalid_argument("unknown option " + arg);
        }
        if (options.screenshot && !options.frames) options.frames = 240;

        viewer::DebugViewer viewer(options);
        const CollisionWorld& world = viewer.collision();
        const Vec3 spawn = world.asset().spawn;
        DeckLab lab(profile);
        const auto drop = [&] { lab.reset({spawn.x, spawn.y + 1.f, spawn.z}); };
        drop();

        constexpr std::uint32_t deck_id = 1;
        viewer.set_body_shape(deck_id, {BodyShape::Kind::axes, {}, 0.f, 0.f, debug_colour::white, "deck body"});
        viewer.follow(deck_id);
        std::cout << "Deck viewer: Space pause | N step | T drop again | arrows add velocity (TEST input)\n"
                     "Orange: deck GP volumes | yellow: contact point A->B | green: contact normal\n";

        bool paused = false;
        double accumulator = 0.0;
        const double step = lab.timestep();
        auto previous = std::chrono::steady_clock::now();
        while (viewer.frame()) {
            const auto now = std::chrono::steady_clock::now();
            accumulator += std::min(std::chrono::duration<double>(now - previous).count(), 0.25);
            previous = now;
            if (viewer.key_pressed(VK_SPACE)) paused = !paused;
            if (viewer.key_pressed('T')) { drop(); accumulator = 0.0; }
            const float kick = 1.f;
            if (viewer.key_pressed(VK_UP)) lab.add_velocity({0.f, 0.f, kick});
            if (viewer.key_pressed(VK_DOWN)) lab.add_velocity({0.f, 0.f, -kick});
            if (viewer.key_pressed(VK_LEFT)) lab.add_velocity({kick, 0.f, 0.f});
            if (viewer.key_pressed(VK_RIGHT)) lab.add_velocity({-kick, 0.f, 0.f});

            int steps = 0;
            if (paused) {
                accumulator = 0.0;
                if (viewer.key_pressed('N')) { lab.tick(world); steps = 1; }
            } else {
                while (accumulator >= step && steps < 8) { lab.tick(world); accumulator -= step; ++steps; }
            }

            const auto& body = lab.body();
            TransformSnapshot snapshot;
            snapshot.sim_tick = lab.ticks();
            BodyTransform deck{};
            deck.stable_id = deck_id;
            for (unsigned i = 0; i < 3; ++i) deck.position[i] = f(body[4 + i]);
            for (unsigned i = 0; i < 4; ++i) deck.rotation[i] = f(body[i]);
            snapshot.bodies.push_back(deck);
            viewer.publish(snapshot);

            auto& draw = viewer.draw();
            for (const auto& gp : lab.volumes()) draw_volume(draw, gp, debug_colour::orange);
            for (const auto& c : lab.last_contacts()) {
                draw.line(c.a, c.b, debug_colour::yellow, DebugDepth::on_top);
                draw.arrow(c.b, c.b + c.normal * 0.1f, debug_colour::green, DebugDepth::on_top);
            }

            char status[200];
            std::snprintf(status, sizeof status, "tick %llu | contacts %zu | y %.3f | vy %.3f%s",
                          static_cast<unsigned long long>(lab.ticks()), lab.last_contacts().size(),
                          f(body[5]), f(body[9]), paused ? " | PAUSED" : "");
            viewer.set_status(status);
        }
        return viewer.validation_messages() == 0 ? 0 : 5;
    } catch (const std::exception& e) {
        std::cerr << "ERROR: " << e.what() << '\n';
        return 1;
    }
}
