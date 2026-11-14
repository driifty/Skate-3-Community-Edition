// SPDX-License-Identifier: GPL-3.0-only
// Console check of TU3's challenge stategraphs: reads a challenge from the retail db.big (+ DLC packs) at run time, loads its
// Lua handlers into the challenge runtime and (with --party) plays a scripted Party Play game against the headless party game.
//   skate3_challenge_lab <db.big> <challenge> [--dlc pack.big ...] [--list] [--fields a,b] [--party N] [--script FILE]
//                        [--frames N] [--trace]
#include "skate3/missions/challenge_data.hpp"
#include "skate3/missions/challenge_natives.hpp"
#include "skate3/assets/park_world_data.hpp"

#include <chrono>
#include <cmath>

#include <fstream>
#include <iostream>
#include <sstream>

using namespace skate3::missions;

namespace {
std::string show(const ChallengeValue& v, int depth = 0) {
    switch (v.kind) {
    case ChallengeValue::Kind::Nil: return "nil";
    case ChallengeValue::Kind::Bool: return v.b ? "true" : "false";
    case ChallengeValue::Kind::Number: { std::ostringstream o; o << v.n; return o.str(); }
    case ChallengeValue::Kind::String: return "\"" + v.s + "\"";
    default: {
        if (depth > 2) return "{...}";
        std::string s = v.kind == ChallengeValue::Kind::Opaque ? "<" + v.s + ">{" : "{";
        bool first = true;
        for (const auto& i : v.items) { s += (first ? "" : ", ") + show(i, depth + 1); first = false; }
        for (const auto& [k, f] : v.fields) { s += (first ? "" : ", ") + k + "=" + show(f, depth + 1); first = false; }
        return s + "}";
    }
    }
}
} // namespace

int main(int argc, char** argv) {
    if (argc < 3) {
        std::cerr << "usage: skate3_challenge_lab <db.big> <challenge> [--dlc pack] [--list] [--fields a,b] [--party N] [--script F]"
                     " [--frames N] [--trace]\n";
        return 2;
    }
    std::vector<std::filesystem::path> dlc;
    bool list = false, trace = false, auto_play = false;
    std::string fields, script, spatial;
    int party = 0, frames = 60 * 60 * 10;
    for (int i = 3; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--dlc" && i + 1 < argc) dlc.emplace_back(argv[++i]);
        else if (a == "--list") list = true;
        else if (a == "--trace") trace = true;
        else if (a == "--auto") auto_play = true;
        else if (a == "--spatial" && i + 1 < argc) spatial = argv[++i];
        else if (a == "--fields" && i + 1 < argc) fields = argv[++i];
        else if (a == "--party" && i + 1 < argc) party = std::stoi(argv[++i]);
        else if (a == "--script" && i + 1 < argc) script = argv[++i];
        else if (a == "--frames" && i + 1 < argc) frames = std::stoi(argv[++i]);
    }
    try {
        ChallengeDatabase db(argv[1], dlc);
        for (const auto& w : db.warnings()) std::cout << "WARNING " << w << '\n';
        const auto ch = db.challenge(argv[2]);
        if (!ch) { std::cerr << "no challenge " << argv[2] << '\n'; return 1; }
        std::cout << "CHALLENGE " << ch->name << " graph=" << ch->graph << " type=" << ch->type << " title=" << ch->title_id
                  << " world=" << ch->world << " start=" << ch->start_locator << '\n';
        const auto graph = db.graph(*ch);
        std::size_t handlers = 0;
        for (const auto& s : graph.states) {
            handlers += s.handlers.size();
            if (list) {
                std::cout << "  STATE " << s.name << ':';
                for (const auto& h : s.handlers) std::cout << ' ' << h.message << '(' << h.bytecode.size() << ')';
                std::cout << '\n';
            }
        }
        std::cout << "GRAPH " << graph.states.size() << " states, " << handlers << " handlers\n";
        const auto self = db.data(*ch);
        if (!spatial.empty()) { // where the challenge's locators and volumes come from at run time
            const auto t0 = std::chrono::steady_clock::now();
            const auto index = skate3::assets::load_mission_spatial_index(spatial, dlc);
            std::cout << "SPATIAL " << index.groups << " groups, " << index.locations.size() << " locations, " << index.volumes.size() << " volumes in "
                      << std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count() << " s\n";
            for (const char* f : {"TurnBasedAttemptSpawnPoint", "TurnBasedWaitingLocation", "StartLocation", "StartLocationRotation", "WaitLocationRotation"}) {
                const auto v = self->field(f);
                if (!v) continue;
                std::vector<ChallengeValue> items = v->items;
                if (items.empty()) items.push_back(*v);
                for (const auto& i : items)
                    if (const auto* l = i.get("Locator")) {
                        const auto it = index.locations.find(l->s);
                        std::cout << "  " << f << " " << l->s << (it == index.locations.end() ? " MISSING" : " at " + std::to_string(it->second.rows[3][0]) + "," + std::to_string(it->second.rows[3][1]) + "," + std::to_string(it->second.rows[3][2]) + " heading " + std::to_string(std::atan2(it->second.rows[2][0], it->second.rows[2][2]) * 57.29578f)) << '\n';
                    }
            }
            for (const char* f : {"SpotVolumes", "TurnBasedStartVolume", "ScoringBoundary"}) {
                const auto v = self->field(f);
                if (!v) continue;
                std::vector<ChallengeValue> items = v->items;
                if (items.empty()) items.push_back(*v);
                for (const auto& i : items) {
                    if (i.kind != ChallengeValue::Kind::String) continue;
                    const auto id = std::stoull(i.s, nullptr, 16);
                    const auto it = index.volumes.find(id);
                    std::cout << "  " << f << " " << i.s << (it == index.volumes.end() ? " MISSING" : " " + it->second.name.substr(0, it->second.name.find("_0x")) + " (" + index.volume_group.at(id) + ")") << '\n';
                    if (it != index.volumes.end()) {
                        const auto& v = it->second;
                        std::cout << "    centre " << v.rows[3][0] << ',' << v.rows[3][1] << ',' << v.rows[3][2] << " half " << v.half_extent[0] << ',' << v.half_extent[1] << ',' << v.half_extent[2]
                                  << " x-axis " << v.rows[0][0] << ',' << v.rows[0][1] << ',' << v.rows[0][2] << " z-axis " << v.rows[2][0] << ',' << v.rows[2][1] << ',' << v.rows[2][2] << '\n';
                    }
                }
            }
        }
        if (!fields.empty()) {
            std::stringstream ss(fields);
            for (std::string f; std::getline(ss, f, ',');) {
                const auto v = self->field(f);
                std::cout << "  self." << f << " [" << db.field_type(*ch, f) << "] = " << (v ? show(*v) : "nil") << '\n';
            }
        }
        if (party <= 0) {
            ChallengeRuntime rt(graph, self, ch->key);
            for (const auto& l : rt.take_log()) std::cout << l << '\n';
            return rt.failed() ? 1 : 0;
        }
        HeadlessPartyGame game(party);
        game.auto_play = auto_play;
        game.self = self;
        if (!script.empty()) {
            std::ifstream in(script);
            std::string line;
            while (std::getline(in, line)) game.add_script_line(line);
        }
        ChallengeRuntime rt(graph, self, ch->key);
        ChallengeContext ctx;
        ctx.game_mode = 2; // Challenge.GameMode.PartyPlay
        ctx.challenge_name = ch->name;
        ctx.challenge_type = ch->type;
        game.context = &ctx;
        register_challenge_natives(rt, game, ctx);
        rt.start();
        std::string last_state;
        for (int f = 0; f < frames; ++f) {
            game.frame(rt, f);
            rt.tick();
            for (const auto& l : rt.take_log())
                if (trace || l.starts_with("STATE") || l.starts_with("ERROR") || l.starts_with("MISSING") || l.starts_with("print"))
                    std::cout << "[" << f << "] " << l << '\n';
            for (const auto& l : game.take_log()) std::cout << "[" << f << "] GAME " << l << '\n';
            if (game.finished()) { std::cout << "FINISHED at frame " << f << '\n'; break; }
        }
        std::cout << "VARS " << show(rt.vars_snapshot(2)) << '\n';
        return rt.failed() ? 1 : 0;
    } catch (const std::exception& e) {
        std::cerr << "ERROR " << e.what() << '\n';
        return 1;
    }
}
