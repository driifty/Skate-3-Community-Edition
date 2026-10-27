// Stock graph checks against the owned install (private data, never committed):
//   1. decode MotionGraph_OnBoard / ActionGraph_OnBoard; element counts must be
//      16,297 and 1,608 and the re-encoded bytes must equal the file exactly;
//   2. bind and compile through the bridge;
//   3. register every authored behaviour/condition/hook name as a recording
//      stub, construct all operations through RegisteredGraph, run a
//      deterministic controller simulation and print a summary whose format is
//      identical to tools/rust_bridge_export (the unchanged Rust reference).
// Usage: skate3_anim_graph_stock_tests --stock ASSET_ROOT [--expect RUST_SUMMARY] [--ticks N] [--print]
#include "skate3/anim/graph_host.hpp"
#include "skate3/anim/graph_intents.hpp"
#include <bit>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
using namespace skate3::anim::graph;
unsigned checks = 0;
void require(bool ok, const std::string& why) {
    ++checks;
    if (!ok) throw std::runtime_error(why);
}

struct Fnv {
    std::uint64_t value{0xcbf29ce484222325ull};
    void feed(std::string_view text) {
        for (const char c : text) {
            value ^= static_cast<std::uint8_t>(c);
            value *= 0x00000100000001b3ull;
        }
    }
};

std::string hex8(std::uint32_t v) { char b[16]; std::snprintf(b, sizeof b, "%08X", v); return b; }
std::string hex16(std::uint64_t v) { char b[24]; std::snprintf(b, sizeof b, "%016llX", static_cast<unsigned long long>(v)); return b; }
std::string opt(std::optional<std::size_t> v) { return v ? std::to_string(*v) : std::string("-"); }
std::string list(const std::vector<std::size_t>& v) {
    std::string s;
    for (std::size_t i = 0; i < v.size(); ++i) s += (i ? "," : "") + std::to_string(v[i]);
    return s;
}

// Same canonical text as tools/rust_bridge_export program_dump.
std::string program_dump(const CompiledGraph& c) {
    const auto& p = c.program;
    std::ostringstream s;
    s << "root " << p.root << "\n";
    for (std::size_t i = 0; i < p.topology.states.size(); ++i) {
        const auto& st = p.topology.states[i];
        s << "S " << i << " " << opt(st.parent) << " " << int(st.enabled) << " " << int(st.active) << " " << st.interruptibility << " "
          << opt(st.interrupt_ancestor) << " [" << list(st.children) << "] [" << list(st.transitions) << "] "
          << opt(p.activation.state_expressions[i]) << " [" << list(p.state_behaviors[i]) << "]\n";
    }
    for (std::size_t i = 0; i < p.topology.transitions.size(); ++i) {
        const auto& t = p.topology.transitions[i];
        s << "T " << i << " " << int(t.enabled) << " " << t.target << " " << t.priority << " "
          << opt(p.activation.transition_expressions[i]) << " [" << list(p.transition_hooks[i]) << "]\n";
    }
    for (std::size_t i = 0; i < p.activation.expressions.size(); ++i) {
        const auto& e = p.activation.expressions[i];
        s << "E " << i << " " << e.operator_kind << " [";
        for (std::size_t k = 0; k < e.children.size(); ++k)
            s << (k ? "," : "") << (e.children[k].kind == ChildKind::Expression ? "e" : "c") << e.children[k].index;
        s << "]\n";
    }
    for (std::size_t i = 0; i < p.activation.conditions.size(); ++i)
        s << "C " << i << " " << int(p.activation.conditions[i].enabled) << " " << p.activation.conditions[i].mask << "\n";
    for (std::size_t i = 0; i < p.behaviors.size(); ++i)
        s << "B " << i << " " << p.behaviors[i].owner << " " << int(p.behaviors[i].enabled) << "\n";
    s << "RB [" << list(c.operations.behaviors) << "]\n";
    s << "RC [" << list(c.operations.conditions) << "]\n";
    s << "RH [" << list(c.operations.hooks) << "]\n";
    return s.str();
}

// Deterministic stand-in condition result for the parity simulation only.
std::uint32_t sim_value(std::uint32_t operation, std::uint32_t tick) {
    std::uint32_t x = (operation * 0x9E3779B1u) ^ (tick * 0x85EBCA77u);
    x ^= x >> 15;
    x *= 0x2C1B3C6Du;
    x ^= x >> 12;
    return (x & 3u) != 0 ? 1u : 0u;
}

struct Sink {
    Fnv hash;
    std::uint32_t tick{};
    std::uint64_t counts[7]{}; // allocate, begin, update, end, hook, release, condition
    std::size_t parameters{};
    std::map<std::pair<OperationKind, std::string>, std::size_t> constructed;
    void event(char kind, std::size_t a) { hash.feed(std::string(1, kind) + " " + std::to_string(a) + "\n"); }
    void event(char kind, std::size_t a, std::uint64_t b) {
        hash.feed(std::string(1, kind) + " " + std::to_string(a) + " " + std::to_string(b) + "\n");
    }
};

struct Recording {
    Sink& sink;
    std::uint32_t op;
};
struct StubBehaviour final : BehaviourNode, Recording {
    StubBehaviour(Sink& s, std::size_t o) : Recording{s, static_cast<std::uint32_t>(o)} {}
    void add_parameter(const Attributes&) override { ++sink.parameters; }
    void allocate(std::uint32_t instance, const Frame&) override { sink.event('a', op, instance); ++sink.counts[0]; }
    void begin(const Context& c, const Frame&) override { sink.event('b', op, c[2]); ++sink.counts[1]; }
    void update(const Context& c, const Frame&) override { sink.event('u', op, c[2]); ++sink.counts[2]; }
    void end(const Context& c, const Frame&) override { sink.event('e', op, c[2]); ++sink.counts[3]; }
    void release(std::uint32_t instance) override { sink.event('r', instance); ++sink.counts[5]; }
};
struct StubCondition final : ConditionNode, Recording {
    StubCondition(Sink& s, std::size_t o) : Recording{s, static_cast<std::uint32_t>(o)} {}
    void add_parameter(const Attributes&) override { ++sink.parameters; }
    std::uint32_t activation(const Frame&) override {
        const std::uint32_t value = sim_value(op, sink.tick);
        sink.event('c', op, value);
        ++sink.counts[6];
        return value;
    }
};
struct StubHook final : HookNode, Recording {
    StubHook(Sink& s, std::size_t o) : Recording{s, static_cast<std::uint32_t>(o)} {}
    void add_parameter(const Attributes&) override { ++sink.parameters; }
    void fire(const Frame&) override { sink.event('h', op); ++sink.counts[4]; }
};

// Every distinct authored name of each kind, registered as a recording stub.
OperationRegistry stub_registry(const Binding& binding, Sink& sink, std::optional<std::pair<OperationKind, std::string>> omit = {}) {
    OperationRegistry registry;
    std::map<std::pair<OperationKind, std::string>, bool> seen;
    for (const auto& operation : binding.operations) {
        const std::pair key{operation.kind, operation.name};
        if (seen[key] || key == omit) continue;
        seen[key] = true;
        const auto count = [&sink, key](const OperationDefinition&) { ++sink.constructed[key]; };
        switch (operation.kind) {
        case OperationKind::Behavior:
            registry.register_behaviour(operation.name, [&sink, count](const OperationDefinition& d) {
                count(d);
                return std::make_unique<StubBehaviour>(sink, d.operation);
            });
            break;
        case OperationKind::Condition:
            registry.register_condition(operation.name, [&sink, count](const OperationDefinition& d) {
                count(d);
                return std::make_unique<StubCondition>(sink, d.operation);
            });
            break;
        case OperationKind::Hook:
            registry.register_hook(operation.name, [&sink, count](const OperationDefinition& d) {
                count(d);
                return std::make_unique<StubHook>(sink, d.operation);
            });
            break;
        }
    }
    return registry;
}

// Aggregates printed by the unchanged Rust reference (tools/rust_bridge_export,
// 2026-10-27) for the owned TU3 stock graphs; pinned so anim_graph_stock is
// self-checking without the private summary. Counts and digests, no game bytes.
struct Expected {
    const char* name;
    std::size_t elements, params, states, transitions, expressions, operations, behaviors, conditions, hooks;
    std::size_t distinct_behaviours, distinct_conditions, distinct_hooks;
    std::uint64_t program_digest, sim_digest_1200;
};
constexpr Expected motion_graph{"MotionGraph_OnBoard", 16'297, 267, 2'088, 2'390, 3'247, 8'305, 3'942, 4'106, 257,
                                94, 94, 3, 0x5EAD661E45763A33ull, 0x51B39F6A81704B28ull};
constexpr Expected action_graph{"ActionGraph_OnBoard", 1'608, 0, 234, 128, 370, 876, 368, 508, 0,
                                8, 23, 0, 0xC2425B1FD5B13A33ull, 0x6A3EE818236B05A9ull};

void graph_summary(std::ostream& out, const std::filesystem::path& root, const Expected& expected, std::uint32_t ticks) {
    const auto path = root / "private/stock/data/state" / (std::string(expected.name) + ".stategraph");
    std::ifstream in(path, std::ios::binary);
    require(static_cast<bool>(in), "cannot read " + path.string());
    const std::vector<std::uint8_t> bytes{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    const auto graph = load_graph(path);
    require(graph.source.elements.size() == expected.elements,
            std::string(expected.name) + " element count " + std::to_string(graph.source.elements.size()));
    require(graph.source.encode() == bytes, std::string(expected.name) + " re-encode differs from the file");

    Sink sink;
    {   // One unregistered name must be reported, with all of its uses.
        const auto& first = graph.binding.operations.front();
        Sink scratch;
        const auto partial = stub_registry(graph.binding, scratch, std::pair{first.kind, first.name});
        std::size_t uses = 0;
        for (const auto& o : graph.binding.operations) uses += o.kind == first.kind && o.name == first.name;
        try {
            RegisteredGraph refused(graph, partial);
            throw std::runtime_error("unregistered stock name accepted");
        } catch (const UnregisteredOperationsError& e) {
            require(e.missing().size() == 1 && e.missing()[0].name == first.name && e.missing()[0].count == uses
                        && e.missing()[0].first_operation == 0,
                    "missing-name report on stock data");
            require(scratch.constructed.empty(), "nothing constructed before the registration check");
        }
    }
    const auto registry = stub_registry(graph.binding, sink);
    require(registry.missing(graph.source, graph.binding).empty(), "all names registered");
    RegisteredGraph host(graph, registry, ControllerSemantics::Reference);
    const auto& program = graph.runtime.program;
    require(host.behaviour_count() == graph.runtime.operations.behaviors.size() && host.condition_count() == graph.runtime.operations.conditions.size()
                && host.hook_count() == graph.runtime.operations.hooks.size(),
            "every operation constructed");

    const std::string n = expected.name;
    require(sink.parameters == expected.params, n + " params");
    require(program.topology.states.size() == expected.states, n + " states");
    require(program.topology.transitions.size() == expected.transitions, n + " transitions");
    require(program.activation.expressions.size() == expected.expressions, n + " expressions");
    require(graph.binding.operations.size() == expected.operations, n + " operations");
    require(graph.runtime.operations.behaviors.size() == expected.behaviors, n + " behaviours");
    require(graph.runtime.operations.conditions.size() == expected.conditions, n + " conditions");
    require(graph.runtime.operations.hooks.size() == expected.hooks, n + " hooks");
    std::size_t distinct[3]{};
    std::size_t constructed = 0;
    for (const auto& [key, count] : sink.constructed) {
        ++distinct[static_cast<std::size_t>(key.first)];
        constructed += count;
    }
    require(distinct[0] == expected.distinct_behaviours && distinct[1] == expected.distinct_conditions
                && distinct[2] == expected.distinct_hooks,
            n + " distinct operation names");
    require(constructed == expected.operations, n + " every operation constructed once");
    std::size_t enabled = 0;
    for (const auto& t : program.topology.transitions) enabled += t.enabled;
    out << "GRAPH " << expected.name << "\n";
    out << "elements " << graph.source.elements.size() << "\n";
    out << "params " << sink.parameters << "\n";
    out << "states " << program.topology.states.size() << "\n";
    out << "transitions " << program.topology.transitions.size() << "\n";
    out << "transitions_enabled " << enabled << "\n";
    out << "expressions " << program.activation.expressions.size() << "\n";
    out << "operations " << graph.binding.operations.size() << "\n";
    out << "behaviors " << graph.runtime.operations.behaviors.size() << "\n";
    out << "conditions " << graph.runtime.operations.conditions.size() << "\n";
    out << "hooks " << graph.runtime.operations.hooks.size() << "\n";
    for (const auto kind : {OperationKind::Behavior, OperationKind::Condition, OperationKind::Hook}) {
        std::map<std::string, std::size_t> names; // byte order, as the reference BTreeMap<&str>
        for (const auto& [key, count] : sink.constructed)
            if (key.first == kind) names[key.second] = count;
        out << "distinct " << operation_kind_name(kind) << " " << names.size() << "\n";
        for (const auto& [name, count] : names) out << "OP " << operation_kind_name(kind) << " " << count << " [" << name << "]\n";
    }
    Fnv dump;
    dump.feed(program_dump(graph.runtime));
    out << "PROGRAM " << hex16(dump.value) << "\n";
    require(dump.value == expected.program_digest, n + " compiled program digest differs from the Rust bridge");

    const float dt = std::bit_cast<float>(0x3c888889u);
    for (std::uint32_t tick = 0; tick < ticks; ++tick) {
        sink.tick = tick;
        host.update(dt);
        const auto& frame = host.frame();
        const auto time = frame.current && frame.state_times[*frame.current]
            ? hex8(std::bit_cast<std::uint32_t>(*frame.state_times[*frame.current])) : std::string("-");
        sink.hash.feed("t " + std::to_string(tick) + " " + opt(frame.current) + " " + opt(frame.last) + " " + time + "\n");
    }
    for (std::size_t i = 0; i < host.frame().state_times.size(); ++i)
        if (const auto t = host.frame().state_times[i]) sink.hash.feed("s " + std::to_string(i) + " " + hex8(std::bit_cast<std::uint32_t>(*t)) + "\n");
    const auto c = sink.counts;
    out << "SIM ticks " << ticks << " current " << opt(host.frame().current) << " active " << host.controller().active.size()
        << " allocs " << c[0] << " begins " << c[1] << " updates " << c[2] << " ends " << c[3] << " hooks " << c[4] << " releases "
        << c[5] << " conditions " << c[6] << " digest " << hex16(sink.hash.value) << "\n";
    if (ticks == 1200) require(sink.hash.value == expected.sim_digest_1200, n + " simulation digest differs from the Rust controller");
    const auto ends = sink.counts[3], releases = sink.counts[5];
    host.end_all_behaviors();
    require(host.controller().active.empty(), "end_all_behaviors empties the active list");
    out << "END_ALL ends " << sink.counts[3] - ends << " releases " << sink.counts[5] - releases << " digest " << hex16(sink.hash.value) << "\n";
}

std::string hash_lines() {
    std::ostringstream out;
    for (const std::string_view text : {"", "a", "state", "transition", "expression", "behaviour", "condition", "hook", "param",
                                        "abcdefghijk", "abcdefghijkl", "abcdefghijklm", "abcdefghijklmnopqrstuvw", "interruptable",
                                        "Kickflip_MikeCarroll", "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmn_0123456789", "~!x.y-z"}) {
        const std::span<const std::uint8_t> bytes(reinterpret_cast<const std::uint8_t*>(text.data()), text.size());
        out << "HASH " << hex8(key_hash(text)) << " " << hex8(byte_hash(bytes)) << " " << hex8(name_hash(text)) << " [" << text << "]\n";
        const auto key = intent_key(text);
        out << "INTENT";
        for (const auto w : key) out << " " << hex8(w);
        out << " [" << text << "]\n";
    }
    return out.str();
}

std::vector<std::string> lines(const std::string& text) {
    std::vector<std::string> result;
    std::istringstream in(text);
    for (std::string line; std::getline(in, line);) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        result.push_back(line);
    }
    return result;
}

} // namespace

int main(int argc, char** argv) {
    std::filesystem::path root, expect;
    std::uint32_t ticks = 1200;
    bool print = false;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--stock" && i + 1 < argc) root = argv[++i];
        else if (arg == "--expect" && i + 1 < argc) expect = argv[++i];
        else if (arg == "--ticks" && i + 1 < argc) ticks = static_cast<std::uint32_t>(std::stoul(argv[++i]));
        else if (arg == "--print") print = true;
        else { std::cerr << "Usage: skate3_anim_graph_stock_tests --stock ASSET_ROOT [--expect FILE] [--ticks N] [--print]\n"; return 2; }
    }
    if (root.empty()) { std::cerr << "--stock ASSET_ROOT is required\n"; return 2; }
    try {
        std::ostringstream summary;
        summary << hash_lines();
        graph_summary(summary, root, motion_graph, ticks);
        graph_summary(summary, root, action_graph, ticks);
        if (print) std::cout << summary.str();
        if (!expect.empty()) {
            std::ifstream in(expect, std::ios::binary);
            require(static_cast<bool>(in), "cannot read " + expect.string());
            std::stringstream reference;
            reference << in.rdbuf();
            const auto ours = lines(summary.str()), theirs = lines(reference.str());
            std::size_t mismatches = 0;
            for (std::size_t i = 0; i < std::max(ours.size(), theirs.size()); ++i) {
                const std::string a = i < ours.size() ? ours[i] : "<missing>", b = i < theirs.size() ? theirs[i] : "<missing>";
                if (a != b && mismatches++ < 20) std::cerr << "line " << i + 1 << "\n  C++:  " << a << "\n  Rust: " << b << "\n";
            }
            require(mismatches == 0, std::to_string(mismatches) + " summary lines differ from the Rust reference");
            std::cout << "Rust reference summary matched: " << ours.size() << " lines\n";
        }
        for (const auto& line : lines(summary.str()))
            if (line.rfind("GRAPH", 0) == 0 || line.rfind("elements", 0) == 0 || line.rfind("states", 0) == 0
                || line.rfind("transitions", 0) == 0 || line.rfind("behaviors", 0) == 0 || line.rfind("conditions", 0) == 0
                || line.rfind("hooks", 0) == 0 || line.rfind("distinct", 0) == 0 || line.rfind("PROGRAM", 0) == 0
                || line.rfind("SIM", 0) == 0 || line.rfind("END_ALL", 0) == 0 || line.rfind("params", 0) == 0
                || line.rfind("expressions", 0) == 0 || line.rfind("operations", 0) == 0)
                std::cout << line << "\n";
    } catch (const std::exception& e) {
        std::cerr << "FAIL: " << e.what() << "\n";
        return 1;
    }
    std::cout << "ok " << checks << " checks\n";
    return 0;
}
