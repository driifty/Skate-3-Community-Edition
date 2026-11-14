// SPDX-License-Identifier: GPL-3.0-only
// Runs one challenge's retail state graph without the game (challenge/runtime.hpp): the mechanics are real (states,
// messages, ChangeState, vars, timers, the records behind `self`), every native the port has not bound is a stub that
// reports itself. Shows how far a graph gets and which natives it needs. No file is written.
//
//   skate3_challenge_run <game data folder> <challenge id> [--frames N] [--trace] [--no-dlc]
//                        [--post FRAME:cMsgClassName[:Field=number,...]] ...
//
// --post queues a message at a frame (e.g. --post 120:cMsgHudLoaded), to step a graph past the points where it waits for
// the game.
#include "skate3/assets/cas_sources.hpp"
#include "skate3/assets/challenge_db.hpp"
#include "skate3/challenge/natives.hpp"
#include "skate3/challenge/runtime.hpp"
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <iostream>
#include <map>
#include <string>
#include <vector>

using namespace skate3;

int main(int argc, char** argv) try {
    if (argc < 3) {
        std::cerr << "usage: skate3_challenge_run <game data folder> <challenge id> [--frames N] [--trace] [--no-dlc] [--post FRAME:cMsgName[:Field=n,...]]\n";
        return 2;
    }
    const std::filesystem::path data = argv[1];
    const std::string id = argv[2];
    int frames = 600;
    bool trace = false, no_dlc = false;
    std::multimap<int, challenge::Message> posts;
    for (int i = 3; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--trace") trace = true;
        else if (arg == "--no-dlc") no_dlc = true;
        else if (arg == "--frames" && i + 1 < argc) frames = std::atoi(argv[++i]);
        else if (arg == "--post" && i + 1 < argc) {
            const std::string spec = argv[++i];
            const auto colon = spec.find(':');
            if (colon == std::string::npos) continue;
            const auto rest = spec.substr(colon + 1);
            const auto second = rest.find(':');
            challenge::Message message;
            message.id = challenge::hash32(rest.substr(0, second));
            if (second != std::string::npos) {
                std::size_t at = second + 1;
                while (at < rest.size()) {
                    const auto comma = rest.find(',', at);
                    const auto field = rest.substr(at, comma == std::string::npos ? std::string::npos : comma - at);
                    if (const auto equals = field.find('='); equals != std::string::npos)
                        message.fields.emplace_back(field.substr(0, equals), static_cast<float>(std::atof(field.c_str() + equals + 1)));
                    if (comma == std::string::npos) break;
                    at = comma + 1;
                }
            }
            posts.emplace(std::atoi(spec.c_str()), std::move(message));
        }
    }
    const assets::ChallengeDb db(data / "big" / "db.big", no_dlc ? std::vector<std::filesystem::path>{} : assets::find_dlc_bigs());
    challenge::Runtime runtime(db);
    challenge::bind_offline_natives(runtime);
    runtime.trace = trace;
    std::size_t errors = 0;
    runtime.log = [&](std::string_view text) {
        if (text.starts_with("CHALLENGE_LUA")) ++errors;
        std::cout << "[" << runtime.frame() << "] " << text << '\n';
    };
    int completed_type = -1;
    runtime.on_complete = [&](challenge::Activity& activity, int type, bool is_main) {
        completed_type = type;
        std::cout << "[" << runtime.frame() << "] CHALLENGE_COMPLETE " << activity.id << " type=" << type << " main=" << is_main << '\n';
    };
    if (!runtime.start_main(id)) {
        std::cerr << "CHALLENGE_RUN no challenge with a state graph: " << id << '\n';
        return 1;
    }
    auto* activity = runtime.activity(id);
    std::cout << "CHALLENGE_RUN " << id << " graph=" << activity->graph.name << " states=" << activity->graph.tmpl->def.states.size() << '\n';
    std::string last_state;
    for (int frame = 1; frame <= frames; ++frame) {
        const auto range = posts.equal_range(frame);
        for (auto it = range.first; it != range.second; ++it) runtime.post(it->second);
        runtime.update();
        if (const auto state = activity->graph.state_name(); state != last_state) {
            std::cout << "[" << runtime.frame() << "] CHALLENGE_RUN state " << state << '\n';
            last_state = state;
        }
    }
    const auto missing = runtime.missing_natives();
    std::cout << "CHALLENGE_RUN end: state=" << activity->graph.state_name() << " active=" << activity->graph.active << " timers=" << runtime.timers().size()
              << " lua errors=" << errors << " completed type=" << completed_type << " missing natives=" << missing.size() << '\n';
    std::cout << "CHALLENGE_RUN missing:";
    for (const auto& name : missing) std::cout << ' ' << name;
    std::cout << '\n';
    return 0;
} catch (const std::exception& error) {
    std::cerr << "CHALLENGE_RUN error: " << error.what() << '\n';
    return 1;
}
