//! Offline reference summary of the unchanged Skate 3 Rust graph decoder,
//! binding and runtime bridge (skate-data state_graph, skate-core graph,
//! skate-game graph_runtime.rs staged verbatim apart from its bevy derive), for
//! the C++ skate3_anim_graph parity test (anim_graph_stock_rust_parity).
//! Reads owned stock graphs; the printed summary stays in research/private.
//! Usage: rust-bridge-export ASSET_ROOT TICKS > rust-summary.txt
//! Format must match animation/graph/tests/graph_stock_tests.cpp exactly.
mod graph_runtime;

use graph_runtime::{CompiledGraph, OperationRemap};
use skate_core::animation::playback_parameters::intent_key;
use skate_core::graph::{
    activation::{Child, ConditionHost},
    controller::{BehaviorId, Controller, Frame, HookId, Host},
};
use skate_data::state_graph::{
    StateGraph,
    attributes::{byte_hash, key_hash},
    binding::{Binding, OperationKind, name_hash},
};
use std::collections::BTreeMap;
use std::fmt::Write;

macro_rules! w { ($s:expr, $($a:tt)*) => { writeln!($s, $($a)*).unwrap() } }

struct Fnv(u64);
impl Fnv {
    fn new() -> Self { Fnv(0xcbf2_9ce4_8422_2325) }
    fn feed(&mut self, text: &str) {
        for b in text.bytes() {
            self.0 ^= u64::from(b);
            self.0 = self.0.wrapping_mul(0x0000_0100_0000_01b3);
        }
    }
}

fn opt(v: Option<usize>) -> String { v.map_or_else(|| "-".to_owned(), |v| v.to_string()) }
fn list(v: &[usize]) -> String { v.iter().map(|x| x.to_string()).collect::<Vec<_>>().join(",") }

fn program_dump(c: &CompiledGraph) -> String {
    let p = &c.program;
    let mut s = String::new();
    w!(s, "root {}", p.root);
    for (i, st) in p.topology.states.iter().enumerate() {
        w!(s, "S {i} {} {} {} {} {} [{}] [{}] {} [{}]", opt(st.parent), st.enabled as u8, st.active as u8,
           st.interruptibility, opt(st.interrupt_ancestor), list(&st.children), list(&st.transitions),
           opt(p.activation.state_expressions[i]), list(&p.state_behaviors[i]));
    }
    for (i, t) in p.topology.transitions.iter().enumerate() {
        w!(s, "T {i} {} {} {} {} [{}]", t.enabled as u8, t.target, t.priority,
           opt(p.activation.transition_expressions[i]), list(&p.transition_hooks[i]));
    }
    for (i, e) in p.activation.expressions.iter().enumerate() {
        let children: Vec<String> = e.children.iter().map(|c| match c {
            Child::Expression(x) => format!("e{x}"),
            Child::Condition(x) => format!("c{x}"),
        }).collect();
        w!(s, "E {i} {} [{}]", e.operator, children.join(","));
    }
    for (i, c) in p.activation.conditions.iter().enumerate() { w!(s, "C {i} {} {}", c.enabled as u8, c.mask); }
    for (i, b) in p.behaviors.iter().enumerate() { w!(s, "B {i} {} {}", b.owner, b.enabled as u8); }
    w!(s, "RB [{}]", list(&c.operations.behaviors));
    w!(s, "RC [{}]", list(&c.operations.conditions));
    w!(s, "RH [{}]", list(&c.operations.hooks));
    s
}

/// Deterministic stand-in condition result for the parity simulation only.
fn sim_value(operation: u32, tick: u32) -> u32 {
    let mut x = operation.wrapping_mul(0x9E37_79B1) ^ tick.wrapping_mul(0x85EB_CA77);
    x ^= x >> 15;
    x = x.wrapping_mul(0x2C1B_3C6D);
    x ^= x >> 12;
    u32::from(x & 3 != 0)
}

struct SimHost<'a> {
    remap: &'a OperationRemap,
    tick: u32,
    next: u32,
    hash: Fnv,
    // allocate, begin, update, end, hook, release, condition
    counts: [u64; 7],
}
impl ConditionHost for SimHost<'_> {
    fn condition_activation(&mut self, condition: usize, _: &Frame) -> u32 {
        let op = self.remap.conditions[condition] as u32;
        let value = sim_value(op, self.tick);
        self.hash.feed(&format!("c {op} {value}\n"));
        self.counts[6] += 1;
        value
    }
}
impl Host for SimHost<'_> {
    fn context(&self) -> [u32; 6] { [0; 6] }
    fn allocate(&mut self, behavior: BehaviorId, _: &Frame) -> u32 {
        let handle = self.next;
        self.next = self.next.wrapping_add(1).max(1);
        self.hash.feed(&format!("a {} {handle}\n", self.remap.behaviors[behavior]));
        self.counts[0] += 1;
        handle
    }
    fn begin(&mut self, behavior: BehaviorId, context: [u32; 6], _: &Frame) {
        self.hash.feed(&format!("b {} {}\n", self.remap.behaviors[behavior], context[2]));
        self.counts[1] += 1;
    }
    fn update(&mut self, behavior: BehaviorId, context: [u32; 6], _: &Frame) {
        self.hash.feed(&format!("u {} {}\n", self.remap.behaviors[behavior], context[2]));
        self.counts[2] += 1;
    }
    fn end(&mut self, behavior: BehaviorId, context: [u32; 6], _: &Frame) {
        self.hash.feed(&format!("e {} {}\n", self.remap.behaviors[behavior], context[2]));
        self.counts[3] += 1;
    }
    fn hook(&mut self, hook: HookId, _: &Frame) {
        self.hash.feed(&format!("h {}\n", self.remap.hooks[hook]));
        self.counts[4] += 1;
    }
    fn release(&mut self, instance: u32) {
        self.hash.feed(&format!("r {instance}\n"));
        self.counts[5] += 1;
    }
}

fn kind_name(kind: OperationKind) -> &'static str {
    match kind {
        OperationKind::Behavior => "behaviour",
        OperationKind::Condition => "condition",
        OperationKind::Hook => "hook",
    }
}

fn graph(out: &mut String, root: &std::path::Path, name: &str, ticks: u32) {
    let source = StateGraph::load(&root.join(format!("private/stock/data/state/{name}.stategraph"))).unwrap();
    let binding = Binding::from_graph(&source).unwrap();
    let compiled = CompiledGraph::from_binding(&binding).unwrap();
    w!(out, "GRAPH {name}");
    w!(out, "elements {}", source.elements.len());
    w!(out, "params {}", binding.operations.iter().map(|o| o.parameters.len()).sum::<usize>());
    w!(out, "states {}", compiled.program.topology.states.len());
    w!(out, "transitions {}", compiled.program.topology.transitions.len());
    w!(out, "transitions_enabled {}", compiled.program.topology.transitions.iter().filter(|t| t.enabled).count());
    w!(out, "expressions {}", compiled.program.activation.expressions.len());
    w!(out, "operations {}", binding.operations.len());
    w!(out, "behaviors {}", compiled.operations.behaviors.len());
    w!(out, "conditions {}", compiled.operations.conditions.len());
    w!(out, "hooks {}", compiled.operations.hooks.len());
    for kind in [OperationKind::Behavior, OperationKind::Condition, OperationKind::Hook] {
        let mut names: BTreeMap<&str, usize> = BTreeMap::new();
        for op in binding.operations.iter().filter(|o| o.kind == kind) {
            *names.entry(op.name.as_str()).or_default() += 1;
        }
        w!(out, "distinct {} {}", kind_name(kind), names.len());
        for (n, count) in names {
            w!(out, "OP {} {count} [{n}]", kind_name(kind));
        }
    }
    let mut program = Fnv::new();
    program.feed(&program_dump(&compiled));
    w!(out, "PROGRAM {:016X}", program.0);

    let mut host = SimHost { remap: &compiled.operations, tick: 0, next: 1, hash: Fnv::new(), counts: [0; 7] };
    let mut controller = Controller::new(compiled.program.topology.states.len());
    let dt = f32::from_bits(0x3c88_8889);
    for tick in 0..ticks {
        host.tick = tick;
        controller.update(&compiled.program, dt, &mut host);
        let current = controller.frame.current;
        let time = current
            .and_then(|s| controller.frame.state_times[s])
            .map_or_else(|| "-".to_owned(), |t| format!("{:08X}", t.to_bits()));
        host.hash.feed(&format!("t {tick} {} {} {time}\n", opt(current), opt(controller.frame.last)));
    }
    for (i, t) in controller.frame.state_times.iter().enumerate() {
        if let Some(t) = t { host.hash.feed(&format!("s {i} {:08X}\n", t.to_bits())); }
    }
    let c = host.counts;
    w!(out, "SIM ticks {ticks} current {} active {} allocs {} begins {} updates {} ends {} hooks {} releases {} conditions {} digest {:016X}",
       opt(controller.frame.current), controller.active.len(), c[0], c[1], c[2], c[3], c[4], c[5], c[6], host.hash.0);
    controller.end_all_behaviors(&mut host);
    w!(out, "END_ALL ends {} releases {} digest {:016X}", host.counts[3] - c[3], host.counts[5] - c[5], host.hash.0);
}

fn main() {
    let args: Vec<String> = std::env::args().collect();
    if args.len() != 3 {
        eprintln!("Usage: rust-bridge-export ASSET_ROOT TICKS");
        std::process::exit(2);
    }
    let root = std::path::Path::new(&args[1]);
    let ticks: u32 = args[2].parse().unwrap();
    let mut out = String::new();
    for text in ["", "a", "state", "transition", "expression", "behaviour", "condition", "hook", "param",
                 "abcdefghijk", "abcdefghijkl", "abcdefghijklm", "abcdefghijklmnopqrstuvw", "interruptable",
                 "Kickflip_MikeCarroll", "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmn_0123456789", "~!x.y-z"] {
        w!(out, "HASH {:08X} {:08X} {:08X} [{text}]", key_hash(text), byte_hash(text.as_bytes()), name_hash(text));
        let key = intent_key(text);
        w!(out, "INTENT {:08X} {:08X} {:08X} {:08X} {:08X} {:08X} [{text}]", key[0], key[1], key[2], key[3], key[4], key[5]);
    }
    for name in ["MotionGraph_OnBoard", "ActionGraph_OnBoard"] {
        graph(&mut out, root, name, ticks);
    }
    print!("{out}");
}
