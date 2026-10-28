// TU3 pose path under the listing interpreter vs the C++ animation evaluator.
//
// Executes the original TU3 code (ReXGlue listing of the closure, built by
// research/private/anim-pose-tu3/pose_closure.py) over the mapped TU3 image and
// both stock banks, and compares every SQT / matrix word with the C++ port
// (animation/playback PoseEvaluator, pose_math):
//
//   fetch  FetchSys::GetSQTs 82D20160 (GetClipHeader -> BatchFetch 82D20788 ->
//          Vector_ExtractPackedNVBR 82D1DE08 -> DecompressTwoConsecFrames
//          82E89B80 / DecompressFrame 82E89A60, TrajectoryCalculation 82D178D8)
//          vs PoseEvaluator::sample_clip (KeySampling::VbrBlockBoundary) and,
//          with the trajectory flag, vs the evaluator's Clip command.
//   ops    a real AnimCommandSystemImpl (TU3 ctor 828CF6D8, immediate mode)
//          running Fetch 828CAA00, FetchPose 828CA748, Blend 828CAE48, NBlend
//          828CB640, ChannelBlend 828CC210, AddSQT 828CCC08, Mirror 828CDAF8,
//          SQTtoLocal 828CE348 (-> 828D3800), LocaltoGlobal 828CE760 (-> 828D3B58)
//          and ExtractData 828C8E00 on sampled clip poses, vs pose_math; the
//          scalar TransitionBlend::GetBlend 82B963D8 and PhaseBlend::Eval 82D24D80
//          weight paths over sweeps.
//   ticks  recorded pose command lists (research/private/anim-graph-parity,
//          out.cmd) through the same ACS, in command order, vs
//          PoseEvaluator::evaluate + hierarchy (VbrBlockBoundary).
//   deferred  the same lists through an ACS in the game's DEFERRED mode
//          (ACSParams word 13 = 1 as Simulation::InitAnimation passes): command
//          encoding, EndCommandSet 828D19B8 -> Schedule 828D08B0 -> engines ->
//          jobs; compared with the C++, the immediate TU3 path, and both again
//          fed with the times / weights the deferred engines produced.
//
// Host stubs (no game arithmetic): the engine allocators (operator new[]
// 828AAC28 / XCore_EASTL_Category_Alloc 828AAE90 / 828AAD30 and the heap
// vtable they reach), memset 82EE5E80, XMemCpy 82EDF460, and the database
// lookups DataBaseManager::GetClipHeader 82D1A038 / GetPoseHeader 82D1A138,
// which return the clip/pose DataHeader (the record start in the mapped bank)
// for the id the caller passes. PhaseBlend::Eval's children (vtable +12) and
// its Blend call are host recorders in the scalar sweep only. Deferred mode
// adds a synchronous stand-in for Anim::AnimJobScheduler (make_scheduler).
// Host-built records (each replicating named TU3 code): the skeleton and
// ACSParams NewACS passes, the fetch EntryPoint, and the inlined
// BeginCommandSet (impl+52 += 1, impl+148 = 0).
//
// Usage: skate3_anim_pose_tu3 TU3_DIR CLOSURE.asm ASSET_ROOT GRAPH_PARITY_DIR OUT_DIR [--quick] [--policy rust|vmx|both]
//        [--tasks fetch,ops,ticks,deferred] [--debug]
// Skips (exit 0) when any private input is absent.
#include "interpreter.hpp"
#include "skate3/anim/animation_banks.hpp"
#include "skate3/anim/stock_animation.hpp"
#include "skate3/rotation_probe.hpp"
#include <algorithm>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <set>
#include <sstream>

using namespace skate3::research;
using namespace skate3::research::interp;
namespace anim = skate3::anim;

namespace {
std::vector<std::uint8_t> file(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) throw std::runtime_error("cannot open " + path.string());
    return {std::istreambuf_iterator<char>(in), {}};
}
std::uint32_t reference_dot4(const listing::V& a, const listing::V& b) { return reference_rotation_candidate().dot4(a, b); }
std::uint32_t rust_dot4(const listing::V& a, const listing::V& b) { // Rust host Dot4 (left to right)
    const auto f = [](std::uint32_t w) { return std::bit_cast<float>(w); };
    float sum = f(a[0]) * f(b[0]);
    for (unsigned i = 1; i < 4; ++i) sum = sum + f(a[i]) * f(b[i]);
    return std::bit_cast<std::uint32_t>(sum);
}
std::uint32_t u(float x) { return std::bit_cast<std::uint32_t>(x); }
float fw(std::uint32_t w) { return std::bit_cast<float>(w); }
std::string hex(std::uint32_t v) { char t[16]; std::snprintf(t, sizeof t, "%08x", v); return t; }

using Words12 = std::array<std::uint32_t, 12>;
using PoseWords = std::vector<Words12>;
using Matrix16 = std::array<std::uint32_t, 16>;
PoseWords words_of(const anim::Pose& pose) {
    PoseWords out(pose.size());
    for (std::size_t b = 0; b < pose.size(); ++b)
        for (int k = 0; k < 4; ++k) {
            out[b][k] = u(pose[b].scale[k]);
            out[b][4 + k] = u(pose[b].rotation[k]);
            out[b][8 + k] = u(pose[b].translation[k]);
        }
    return out;
}
std::vector<Matrix16> words_of(const std::vector<anim::Matrix>& m) {
    std::vector<Matrix16> out(m.size());
    for (std::size_t b = 0; b < m.size(); ++b)
        for (int r = 0; r < 4; ++r)
            for (int c = 0; c < 4; ++c) out[b][4 * r + c] = u(m[b][r][c]);
    return out;
}

// Word comparison tally.
struct Tally {
    std::uint64_t samples{}, exact_samples{}, words{}, exact{};
    std::uint64_t exact_samples_except_scale_w{}; // 12-word SQT samples equal apart from scale lane 3
    std::map<std::size_t, std::uint64_t> mismatched_by_word;
    std::size_t width{};
    // Pass rule: every word exact, except that SQT samples (12 words) may differ in scale lane 3
    // (TU3 fills it with scale.x, the C++ / reference pose with 1.0; no matrix or op consumes it).
    bool passes() const { return exact == words || (width == 12 && mismatched_by_word.size() == 1 && mismatched_by_word.contains(3)); }
    double worst{};
    std::vector<std::string> examples;
    template <std::size_t N>
    bool add(const std::vector<std::array<std::uint32_t, N>>& tu3, const std::vector<std::array<std::uint32_t, N>>& cpp, const std::string& what) {
        ++samples;
        width = N;
        bool all = tu3.size() == cpp.size(), all_but_scale_w = all;
        for (std::size_t b = 0; b < std::min(tu3.size(), cpp.size()); ++b)
            for (std::size_t k = 0; k < N; ++k) {
                ++words;
                if (tu3[b][k] == cpp[b][k]) { ++exact; continue; }
                all = false;
                ++mismatched_by_word[k];
                if constexpr (N == 12) { if (k != 3) all_but_scale_w = false; } else { all_but_scale_w = false; }
                const double e = std::abs(double(fw(tu3[b][k])) - double(fw(cpp[b][k])));
                if (std::isfinite(e)) worst = std::max(worst, e);
                if (examples.size() < 8)
                    examples.push_back(what + " bone " + std::to_string(b) + " word " + std::to_string(k) + " tu3 " + hex(tu3[b][k]) +
                                       " cpp " + hex(cpp[b][k]));
            }
        exact_samples += all;
        exact_samples_except_scale_w += all_but_scale_w;
        return all;
    }
    bool add_scalar(std::uint32_t tu3, std::uint32_t cpp, const std::string& what) {
        return add(std::vector<std::array<std::uint32_t, 1>>{{tu3}}, std::vector<std::array<std::uint32_t, 1>>{{cpp}}, what);
    }
    std::string line(const std::string& name) const {
        char t[512];
        std::snprintf(t, sizeof t, "%-34s samples %8llu exact %8llu | words %10llu exact %10llu mismatched %8llu worst_abs %g", name.c_str(),
                      static_cast<unsigned long long>(samples), static_cast<unsigned long long>(exact_samples),
                      static_cast<unsigned long long>(words), static_cast<unsigned long long>(exact),
                      static_cast<unsigned long long>(words - exact), worst);
        std::string out = t;
        if (!mismatched_by_word.empty()) {
            out += " | mismatches by word:";
            for (const auto& [k, n] : mismatched_by_word) out += " w" + std::to_string(k) + "=" + std::to_string(n);
            if (words / std::max<std::uint64_t>(samples, 1) % 12 == 0 && mismatched_by_word.size() == 1 && mismatched_by_word.contains(3))
                out += " (scale lane 3 only; samples exact in the other 11 words: " + std::to_string(exact_samples_except_scale_w) + ")";
        }
        return out;
    }
};

// ------------------------------------------------------------------ guest
constexpr std::uint32_t image_base = 0x82000000, heap_base = 0x40000000, heap_size = 96u << 20, stack_base = 0x70000000,
                        stack_size = 1u << 20, pcr_base = 0x7F000000, bank_bases[2] = {0x60000000, 0x61000000};
constexpr std::uint32_t alloc_stub = 0x50000000, aligned_alloc_stub = 0x50000004, child_stub = 0x50000008, blend_recorder = 0x5000000C;

struct Guest {
    Interpreter it;
    std::uint32_t heap_top = heap_base;
    std::uint32_t hierarchy{}, bones{}, xalloc{}, fetch_plain{}, fetch_traj{}, acs{}, out_ref{}, out_buffer{}, scratch{};
    std::vector<std::uint32_t> clip_headers, pose_headers;    // id -> DataHeader (record start)
    std::map<std::string, std::uint32_t> clip_ids, pose_ids;
    // PhaseBlend sweep recorders.
    std::vector<std::pair<std::uint32_t, bool>> child_calls;  // (child object, enabled)
    std::vector<std::uint32_t> blend_weights;
    // Deferred mode: synchronous stand-in for Anim::AnimJobScheduler (IJobScheduler).
    std::uint32_t scheduler{};
    std::map<std::uint32_t, std::vector<std::uint32_t>> job_deps; // job -> jobs it depends on (SetDepForJob)
    std::set<std::uint32_t> jobs_run;
    std::map<std::uint32_t, std::uint64_t> job_code_runs;         // job code address -> executions

    Guest(JointBuildOps ops, std::uint32_t (*dot4)(const listing::V&, const listing::V&)) : it(ops, dot4) {}
    std::uint32_t allocate(std::uint32_t size, std::uint32_t align = 128) {
        if (align > 128 || (align & (align - 1))) throw std::runtime_error("unsupported allocation alignment");
        heap_top = (heap_top + 127u) & ~127u;
        const auto at = heap_top;
        heap_top += (size + 127u) & ~127u; // whole 128-byte lines (dcbzl granularity)
        if (heap_top > heap_base + heap_size) throw std::runtime_error("guest heap exhausted");
        std::memset(it.mem.at(at, size ? size : 1), 0, size);
        return at;
    }
    void reset_stack() { it.r[1] = stack_base + stack_size - 8192; }
    void set_f(int k, float v) { it.f[k] = static_cast<double>(v); }
};

void setup(Guest& g, const std::filesystem::path& tu3_dir, const std::filesystem::path& closure, const anim::AnimationBanks& banks) {
    auto& it = g.it;
    it.load_listing(closure.string());
    it.mem.map(image_base, file(tu3_dir / "tu3-mapped.bin"));
    it.mem.map(heap_base, std::vector<std::uint8_t>(heap_size));
    it.mem.map(stack_base, std::vector<std::uint8_t>(stack_size));
    it.mem.map(pcr_base, std::vector<std::uint8_t>(0x10000));
    for (int b = 0; b < 2; ++b) {
        const auto bytes = banks.banks[static_cast<std::size_t>(b)]->bytes();
        it.mem.map(bank_bases[b], std::vector<std::uint8_t>(bytes.begin(), bytes.end()));
    }
    it.r[13] = pcr_base; // GetCurrentProcessorNumber 82EE2110 reads PCR+268 -> hardware thread 0
    // Engine heap: XAllocator singleton [830CFEEC] -> +4 -> [+0xC1B4] = category table;
    // category (globals 83036208 / 8303620C, zeroed) * 108 + 12 is the heap object,
    // whose vtable +4 is the aligned allocation and +8 the plain allocation.
    it.stub(alloc_stub, [&g](Interpreter& x) { x.r[3] = g.allocate(static_cast<std::uint32_t>(x.r[4])); });
    it.stub(aligned_alloc_stub, [&g](Interpreter& x) { x.r[3] = g.allocate(static_cast<std::uint32_t>(x.r[4]), static_cast<std::uint32_t>(x.r[7])); });
    // Every category slot (eastl::allocator 823D0F70 uses category 29) reaches the same host heap.
    const auto a = g.allocate(16), b = g.allocate(0xC1B8), table = g.allocate(64 * 108), vtable = g.allocate(16);
    it.mem.put32(0x830CFEEC, a); it.mem.put32(a + 4, b); it.mem.put32(b + 0xC1B4, table);
    it.mem.put32(0x83036208, 0); it.mem.put32(0x8303620C, 0);
    for (std::uint32_t category = 0; category < 64; ++category) it.mem.put32(table + 108 * category + 12, vtable);
    it.mem.put32(vtable + 4, aligned_alloc_stub); it.mem.put32(vtable + 8, alloc_stub);
    g.xalloc = table + 36; it.mem.put32(g.xalloc, table + 12); // NewACS 82474464..6C: XVectorAllocator -> heap object
    const auto new_array = [&g](Interpreter& x) { x.r[3] = g.allocate(static_cast<std::uint32_t>(x.r[3])); };
    it.stub(0x828AAC28, new_array); // operator new[](size, category, name, flags)
    it.stub(0x828AAE90, new_array); // XCore_EASTL_Category_Alloc(size, category, name, flags)
    it.stub(0x828AAD30, new_array); // operator new[](size, category, name, flags, align, offset)
    it.stub(0x82EE5E80, [](Interpreter& x) { // memset(dst, value, size)
        const auto dst = static_cast<std::uint32_t>(x.r[3]);
        for (std::uint32_t k = 0; k < static_cast<std::uint32_t>(x.r[5]); ++k) x.mem.put8(dst + k, static_cast<std::uint8_t>(x.r[4]));
    });
    it.stub(0x82EDF460, [](Interpreter& x) { // XMemCpy(dst, src, size)
        const auto dst = static_cast<std::uint32_t>(x.r[3]), src = static_cast<std::uint32_t>(x.r[4]);
        for (std::uint32_t k = 0; k < static_cast<std::uint32_t>(x.r[5]); ++k) x.mem.put8(dst + k, x.mem.u8(src + k));
    });
    it.stub(0x82D1A038, [&g](Interpreter& x) { x.r[3] = g.clip_headers.at(static_cast<std::uint32_t>(x.r[4])); });
    it.stub(0x82D1A138, [&g](Interpreter& x) { x.r[3] = g.pose_headers.at(static_cast<std::uint32_t>(x.r[4])); });
    it.stub(child_stub, [&g](Interpreter& x) { // PhaseBlend child Eval(this, params, enabled): Clip::Eval returns enabled
        g.child_calls.emplace_back(static_cast<std::uint32_t>(x.r[3]), (x.r[5] & 0xFF) != 0);
        x.r[3] = x.r[5] & 0xFF;
    });
    it.stub(blend_recorder, [&g](Interpreter& x) { g.blend_weights.push_back(u(static_cast<float>(x.f[1]))); });
    for (std::uint32_t init : {0x82F96D58u, 0x82F96D70u, 0x82F96D90u, 0x82F96DB0u, 0x82F96DC8u, 0x82F96DE0u, 0x82F96DF8u}) {
        g.reset_stack(); it.call(init);
    }
    // Ids for the stubbed database lookups: the record start of every clip / pose.
    for (std::size_t bank = 0; bank < 2; ++bank)
        for (const auto& record : banks.banks[bank]->records()) {
            if (std::holds_alternative<anim::abin::Clip>(record.data)) {
                if (g.clip_ids.contains(record.header.name)) throw std::runtime_error("clip name in both banks " + record.header.name);
                g.clip_ids[record.header.name] = static_cast<std::uint32_t>(g.clip_headers.size());
                g.clip_headers.push_back(bank_bases[bank] + static_cast<std::uint32_t>(record.header.offset));
            } else if (bank == 0 && std::holds_alternative<anim::abin::Pose>(record.data)) {
                // AddBindPose / named_pose use the actor's initial database (bank 0); later same-name records replace earlier.
                const auto id = static_cast<std::uint32_t>(g.pose_headers.size());
                g.pose_ids[record.header.name] = id;
                g.pose_headers.push_back(bank_bases[bank] + static_cast<std::uint32_t>(record.header.offset));
            }
        }
    const auto* h = banks.banks[0]->hierarchy();
    g.hierarchy = bank_bases[0] + static_cast<std::uint32_t>(h->offset);
    g.bones = h->bone_count;
    // Host-made SQT output buffer sized like the game's (SQTList 828D32C4..D8: whole
    // 128-byte lines + 256 bytes, which absorbs the decoder's dcbzl look-ahead).
    g.out_buffer = g.allocate(((g.bones * 48 + 127u) & ~127u) + 256);
    g.out_ref = g.allocate(4);
    it.mem.put32(g.out_ref, g.out_buffer);
    g.scratch = g.allocate(64 * 1024);
}

// FetchSys::FetchSys 82D20298 with the arguments NewACS 82474408 passes for the
// Simulation::InitAnimation ACS (82858A30): r7 = 1, r8 = ACSParams word 1 (100),
// f1 = 0.5 (8209975C), trajectory bool, codec VBR (1) on the stack; then +24 as
// NewACS 8247472C stores it.
std::uint32_t make_fetch(Guest& g, bool trajectory) {
    auto& it = g.it;
    // The fetch job's EntryPoint as NewACS 82474510..45C0 builds it for the VBR codec
    // (+16 = 128, +20 = 63, +32 = 1, +40 = job code 82D1E648); its name (EntryPoint::SetName) is omitted.
    const auto fetch = g.allocate(40), database = g.allocate(1024), entry = g.allocate(44), job = g.allocate(16);
    it.mem.put32(entry + 16, 128); it.mem.put32(entry + 20, 63); it.mem.put32(entry + 32, 1); it.mem.put32(entry + 40, 0x82D1E648);
    it.mem.put32(job, entry);
    g.reset_stack();
    it.mem.put32(static_cast<std::uint32_t>(it.r[1]) + 84, 1);
    it.r[3] = fetch; it.r[4] = database; it.r[5] = g.hierarchy; it.r[6] = job; it.r[7] = 1; it.r[8] = 100; it.r[10] = trajectory ? 1 : 0;
    it.f[1] = static_cast<double>(fw(it.mem.u32(0x8209975C)));
    it.call(0x82D20298);
    it.mem.put32(fetch + 24, it.mem.u32(0x822F88A4));
    if (it.mem.u32(fetch + 36) == 0) throw std::runtime_error("FetchSys did not create the VBR decoder");
    return fetch;
}

// AnimCommandSystemImpl 828CF6D8 with NewACS's skeleton (82474480..E0: parents +
// mirrors copied from the hierarchy) and the ACSParams of Simulation::InitAnimation
// 82858924..89C8 (words 0..15), except word 13 (impl+100, deferred mode) which
// selects the immediate paths here (0); word 14 (impl+104 default fetch mode) = 1.
std::uint32_t make_acs(Guest& g, std::uint32_t fetch, std::uint32_t mode, std::uint32_t scheduler = 0) {
    auto& it = g.it;
    const auto skeleton = g.allocate(16), parents = g.allocate(8 * g.bones), skeleton_ref = g.allocate(4);
    for (std::uint32_t k = 0; k < 2 * g.bones; ++k) it.mem.put32(parents + 4 * k, it.mem.u32(g.hierarchy + 8 + 4 * k));
    it.mem.put32(skeleton, parents); it.mem.put32(skeleton + 4, g.bones); it.mem.put32(skeleton + 8, 0); it.mem.put32(skeleton + 12, g.xalloc);
    it.mem.put32(skeleton_ref, skeleton);
    const std::uint32_t params[16] = {200, 100, 0, 0, 2, it.mem.u32(0x820D4924), it.mem.u32(0x820996EC), it.mem.u32(0x82165A10),
                                      it.mem.u32(0x82165A10), it.mem.u32(0x82060C50), 4, 6, 0, mode, 1, 0};
    const auto impl = g.allocate(232);
    g.reset_stack();
    const auto sp = static_cast<std::uint32_t>(it.r[1]);
    for (int k = 2; k < 16; ++k) it.mem.put32(sp + 88 + 4 * static_cast<std::uint32_t>(k - 2), params[k]); // NewACS 824746B0 copy
    it.r[3] = impl; it.r[4] = skeleton_ref; it.r[5] = 1; it.r[6] = fetch; it.r[7] = scheduler; it.r[8] = g.xalloc; it.r[9] = g.xalloc;
    it.r[10] = std::uint64_t{params[0]} << 32 | params[1];
    it.call(0x828CF6D8);
    if (it.mem.u32(impl + 100) != mode || it.mem.u32(impl + 104) != 1) throw std::runtime_error("ACS mode words not as passed");
    const auto acs = g.allocate(4);
    it.mem.put32(acs, impl);
    return acs;
}

PoseWords read_pose(Guest& g, std::uint32_t at) {
    PoseWords out(g.bones);
    for (std::uint32_t b = 0; b < g.bones; ++b)
        for (std::uint32_t k = 0; k < 12; ++k) out[b][k] = g.it.mem.u32(at + 48 * b + 4 * k);
    return out;
}
void write_pose(Guest& g, std::uint32_t at, const PoseWords& p) {
    for (std::uint32_t b = 0; b < g.bones; ++b)
        for (std::uint32_t k = 0; k < 12; ++k) g.it.mem.put32(at + 48 * b + 4 * k, p[b][k]);
}

// FetchSys::GetSQTs 82D20160(this, id, f1 previous, f2 time, loops, blend, XVectorPtr out).
PoseWords get_sqts(Guest& g, std::uint32_t fetch, const std::string& clip, float previous, float time, std::uint32_t loops, bool blend) {
    auto& it = g.it;
    if (it.mem.u32(g.out_ref) != g.out_buffer) throw std::runtime_error("GetSQTs output reference overwritten");
    for (std::uint32_t k = 0; k < g.bones * 12; ++k) it.mem.put32(g.out_buffer + 4 * k, 0x7FC0DEADu); // poison
    g.reset_stack();
    it.r[3] = fetch; it.r[4] = g.clip_ids.at(clip); g.set_f(1, previous); g.set_f(2, time); it.r[7] = loops; it.r[8] = blend ? 1 : 0;
    it.r[9] = g.out_ref;
    it.call(0x82D20160);
    return read_pose(g, g.out_buffer);
}

// ---- ACS (immediate) ----
std::uint32_t impl_of(Guest& g) { return g.it.mem.u32(g.acs); }
void check_errors(Guest& g, const char* where) {
    const auto flags = g.it.mem.u32(impl_of(g) + 108);
    if (flags) throw std::runtime_error(std::string("ACS error flags ") + hex(flags) + " after " + where);
}
void acs_call(Guest& g, std::uint32_t address) { g.reset_stack(); g.it.r[3] = g.acs; g.it.call(address); }
// One command set per evaluation, as the callers do (e.g. 825340D8..41C4):
// BeginCommandSet is inlined there (impl+52 += 1, impl+148 = 0), then
// BeginCommands 828D1830 ... EndCommands 828D1890, EndCommandSet 828D19B8, Sync 828D1B80.
void begin(Guest& g) {
    const auto impl = impl_of(g);
    g.it.mem.put32(impl + 52, g.it.mem.u32(impl + 52) + 1);
    g.it.mem.put32(impl + 148, 0);
    acs_call(g, 0x828D1830);
}
void end_commands(Guest& g) {
    acs_call(g, 0x828D1890); // EndCommands
    acs_call(g, 0x828D19B8); // EndCommandSet
    acs_call(g, 0x828D1B80); // Sync (-> ReInitForNewCommandSet 828D1C00)
}
std::uint32_t stack_count(Guest& g) { return g.it.mem.u32(g.it.mem.u32(g.it.mem.u32(impl_of(g) + 8) + 32) + 8); }
// Stack entry k (0 = bottom): Data+32 {+0 types, +4 locations, +8 count}; type 0 -> Data+0 SQT list, 1 -> Data+24.
std::uint32_t stack_buffer(Guest& g, std::uint32_t k) {
    auto& m = g.it.mem;
    const auto data = m.u32(impl_of(g) + 8), stack = m.u32(data + 32);
    if (k >= m.u32(stack + 8)) throw std::runtime_error("ACS stack index out of range");
    const auto type = m.u32(m.u32(stack) + 4 * k), loc = m.u32(m.u32(stack + 4) + 4 * k);
    if (type > 1) throw std::runtime_error("unexpected ACS buffer type");
    const auto list = m.u32(data + (type == 0 ? 0 : 24));
    return m.u32(m.u32(list) + 4 * loc);
}
void acs_fetch(Guest& g, const std::string& clip, float previous, float time, std::uint32_t loops) {
    auto& it = g.it;
    g.reset_stack();
    it.r[3] = g.acs; it.r[4] = g.clip_ids.at(clip); g.set_f(1, previous); g.set_f(2, time); it.r[7] = loops;
    it.r[8] = 2; // EvalCurrAnim 82D18D8C: mode 2 -> ACS default (impl+104 = 1, frame blending)
    it.call(0x828CAA00);
    check_errors(g, "Fetch");
}
void acs_pose(Guest& g, const std::string& name) {
    g.reset_stack(); g.it.r[3] = g.acs; g.it.r[4] = g.pose_ids.at(name); g.it.call(0x828CA748); check_errors(g, "FetchPose");
}
void acs_blend(Guest& g, float w) { g.reset_stack(); g.it.r[3] = g.acs; g.set_f(1, w); g.it.call(0x828CAE48); check_errors(g, "Blend"); }
void acs_channel_blend(Guest& g, float w, bool flag) {
    g.reset_stack(); g.it.r[3] = g.acs; g.set_f(1, w); g.it.r[5] = flag ? 1 : 0; g.it.call(0x828CC210); check_errors(g, "ChannelBlend");
}
void acs_nblend(Guest& g, const std::vector<float>& w) {
    for (std::size_t k = 0; k < w.size(); ++k) g.it.mem.put32(g.scratch + 4 * static_cast<std::uint32_t>(k), u(w[k]));
    g.reset_stack(); g.it.r[3] = g.acs; g.it.r[4] = g.scratch; g.it.r[5] = w.size(); g.it.call(0x828CB640); check_errors(g, "NBlend");
}
void acs_add(Guest& g, bool flag) { g.reset_stack(); g.it.r[3] = g.acs; g.it.r[4] = flag ? 1 : 0; g.it.call(0x828CCC08); check_errors(g, "AddSQT"); }
void acs_mirror(Guest& g, std::uint32_t mode) { g.reset_stack(); g.it.r[3] = g.acs; g.it.r[4] = mode; g.it.call(0x828CDAF8); check_errors(g, "Mirror"); }
// SQTtoLocal / LocaltoGlobal, each followed by ExtractData(1, buffer, 0) as EvalCurrAnim 82D18DF4..8E9C does.
std::vector<Matrix16> read_matrices(Guest& g, std::uint32_t buffer) {
    std::vector<Matrix16> out(g.bones);
    for (std::uint32_t b = 0; b < g.bones; ++b)
        for (std::uint32_t k = 0; k < 16; ++k) out[b][k] = g.it.mem.u32(buffer + 64 * b + 4 * k);
    return out;
}
// ExtractData 828C8E00(impl, type, dst, 0): type 0 = SQTs (ExtractSQT 828C8BD0), 1 = matrices (ExtractMatrix 828C8C20).
// Immediate mode copies at once; deferred mode enqueues the copy (it lands when the jobs run).
void extract(Guest& g, std::uint32_t type, std::uint32_t buffer, std::uint32_t words) {
    for (std::uint32_t k = 0; k < words; ++k) g.it.mem.put32(buffer + 4 * k, 0x7FC0DEADu);
    g.reset_stack(); g.it.r[3] = impl_of(g); g.it.r[4] = type; g.it.r[5] = buffer; g.it.r[6] = 0; g.it.call(0x828C8E00);
}
std::vector<Matrix16> extract_matrices(Guest& g) {
    const auto buffer = g.scratch + 4096;
    extract(g, 1, buffer, g.bones * 16);
    return read_matrices(g, buffer);
}

// ---- Deferred mode (impl+100 = 1, every in-game NewACS caller except SceneCharacterAnim) ----
// Synchronous stand-in for Anim::AnimJobScheduler (vtable 822FBAF8; ACS calls it
// through impl+152): no game arithmetic happens in the scheduler. Jobs run on
// their own register file and stack when scheduled, dependencies first; the
// pure-store methods (+40 82474370, +48 824743A8, +52 82474380) run as TU3 code.
constexpr std::uint32_t scheduler_stubs = 0x50000100;
struct SavedRegisters {
    std::uint64_t r[32]; double f[32]; std::array<listing::V, 128> v; std::uint64_t ctr; std::uint32_t lr; bool ca; Cr cr[8];
};
void run_job(Guest& g, std::uint32_t job) {
    if (g.jobs_run.contains(job)) return;
    for (const auto dep : g.job_deps[job]) run_job(g, dep);
    g.jobs_run.insert(job);
    auto& it = g.it;
    const auto code = it.mem.u32(job + 44); // EntryPoint copied to job+4 by SetCodeForJob; +40 = code
    if (!code) { ++g.job_code_runs[0]; return; } // dependency-only ("null") job, cf. UpdateNullJobDependencies 828D1448
    SavedRegisters s;
    std::copy(std::begin(it.r), std::end(it.r), s.r); std::copy(std::begin(it.f), std::end(it.f), s.f);
    s.v = it.m.v; s.ctr = it.ctr; s.lr = it.lr; s.ca = it.ca; std::copy(std::begin(it.cr), std::end(it.cr), s.cr);
    it.r[1] = stack_base + 0x80000; it.r[13] = pcr_base;
    for (int k = 0; k < 4; ++k) it.r[3 + k] = it.mem.u32(job + 48 + 4 * static_cast<std::uint32_t>(k)); // job arguments (uint, void*, uint, uint)
    it.call(code);
    std::copy(std::begin(s.r), std::end(s.r), it.r); std::copy(std::begin(s.f), std::end(s.f), it.f);
    it.m.v = s.v; it.ctr = s.ctr; it.lr = s.lr; it.ca = s.ca; std::copy(std::begin(s.cr), std::end(s.cr), it.cr);
    ++g.job_code_runs[code];
}
std::uint32_t make_scheduler(Guest& g) {
    auto& it = g.it;
    const auto object = g.allocate(16), vtable = g.allocate(64);
    it.mem.put32(object, vtable);
    const auto slot = [&](std::uint32_t offset, std::function<void(Interpreter&)> fn) {
        const auto address = scheduler_stubs + offset;
        it.stub(address, std::move(fn));
        it.mem.put32(vtable + offset, address);
    };
    const auto refuse = [](const char* what) { return [what](Interpreter&) { throw std::runtime_error(std::string("unmodelled AnimJobScheduler call ") + what); }; };
    slot(0, refuse("+0 destructor"));
    slot(4, [&g](Interpreter& x) { x.r[3] = g.allocate(848); });                       // CreateJob (EA::Jobs::Job, 848 bytes)
    slot(8, [](Interpreter&) {});                                                       // DestroyJob
    slot(12, [&g](Interpreter& x) {                                                     // LoadJobCode(code, name) -> EntryPoint
        const auto entry = g.allocate(44); x.mem.put32(entry + 40, static_cast<std::uint32_t>(x.r[4])); x.r[3] = entry;
    });
    slot(16, refuse("+16")); slot(20, refuse("+20"));
    slot(24, [&g](Interpreter& x) { run_job(g, static_cast<std::uint32_t>(x.r[4])); x.r[3] = 1; }); // ScheduleJobWithNoDep
    slot(28, [&g](Interpreter& x) {                                                     // ScheduleTree: the job and every job linked to it
        const auto root = static_cast<std::uint32_t>(x.r[4]);
        std::set<std::uint32_t> component{root};
        for (bool grew = true; grew;) {
            grew = false;
            for (const auto& [job, deps] : g.job_deps)
                for (const auto dep : deps)
                    if (component.contains(job) != component.contains(dep)) { component.insert(job); component.insert(dep); grew = true; }
        }
        for (const auto job : component) run_job(g, job);
        x.r[3] = 1;
    });
    slot(32, [&g](Interpreter& x) {                                                     // WaitForJob(job, category)
        if (!g.jobs_run.contains(static_cast<std::uint32_t>(x.r[4]))) throw std::runtime_error("WaitForJob on a job that was never scheduled");
    });
    slot(36, [&g](Interpreter& x) { g.job_deps[static_cast<std::uint32_t>(x.r[4])].push_back(static_cast<std::uint32_t>(x.r[5])); }); // SetDepForJob -> Job::DependsOn(dep)
    it.mem.put32(vtable + 40, 0x82474370);                                              // SetJobParams: job+52/+56
    slot(44, [](Interpreter& x) {                                                       // SetCodeForJob(job, entry): 44 bytes to job+4
        for (std::uint32_t k = 0; k < 44; ++k) x.mem.put8(static_cast<std::uint32_t>(x.r[4]) + 4 + k, x.mem.u8(static_cast<std::uint32_t>(x.r[5]) + k));
    });
    it.mem.put32(vtable + 48, 0x824743A8);                                              // SetJobArg(job, index, value)
    it.mem.put32(vtable + 52, 0x82474380);                                              // job category
    slot(56, [&g](Interpreter& x) {                                                     // EA::Jobs::Job::Clear 82908FC0 (via 82474400)
        const auto job = static_cast<std::uint32_t>(x.r[4]);
        for (std::uint32_t k = 4; k < 64; k += 4) x.mem.put32(job + k, 0);              // EntryPoint (code) and arguments
        g.job_deps.erase(job); g.jobs_run.erase(job);
    });
    slot(60, [&g](Interpreter& x) { x.r[3] = g.jobs_run.contains(static_cast<std::uint32_t>(x.r[4])) ? 1 : 0; }); // IsJobDone
    return object;
}

// ---- C++ side ----
struct Cpp {
    const anim::StockAnimation& source;
    anim::PoseEvaluator evaluator;
    anim::PoseEvaluator deferred; // CommandEncoding::Deferred: the C++ port of the deferred input encoding
};

anim::Pose pose_from(const PoseWords& w) {
    anim::Pose p(w.size());
    for (std::size_t b = 0; b < w.size(); ++b)
        for (int k = 0; k < 4; ++k) { p[b].scale[k] = fw(w[b][k]); p[b].rotation[k] = fw(w[b][4 + k]); p[b].translation[k] = fw(w[b][8 + k]); }
    return p;
}

std::uint32_t lcg_state = 12345;
std::uint32_t next_random() { lcg_state = lcg_state * 1664525u + 1013904223u; return lcg_state >> 8; }
float random_unit() { return static_cast<float>(next_random() & 0xFFFF) / 65536.f; }

// ------------------------------------------------------------------ task 1
struct FetchCase { std::string clip; float previous, time; std::uint32_t loops; std::string kind; };

std::vector<FetchCase> fetch_cases(const anim::StockAnimation& source, bool quick) {
    std::vector<FetchCase> cases;
    const auto names = source.frames().clip_names();
    std::vector<std::string> chosen;
    if (quick) {
        // A spread over both banks.
        std::vector<std::string> on, off;
        for (const auto n : names) (source.frames().clip_bank(n) == 0 ? on : off).emplace_back(n);
        for (std::size_t k = 0; k < on.size(); k += on.size() / 6 + 1) chosen.push_back(on[k]);
        for (std::size_t k = 0; k < off.size(); k += off.size() / 4 + 1) chosen.push_back(off[k]);
    } else {
        for (const auto n : names) chosen.emplace_back(n);
    }
    for (const auto& name : chosen) {
        const auto& clip = source.clip(name);
        const float fps = fw(clip.fps_bits);
        const auto n = clip.frames.size();
        const float length = static_cast<float>(n - 1) / fps;
        const auto at = [&](float frame) { return frame / fps; };
        const auto add = [&](float t, const char* kind) { cases.push_back({name, t, t, 0, kind}); };
        for (std::size_t k = 0; k < n; k += quick ? 1 : 3) add(at(static_cast<float>(k)), "exact");
        add(length, "exact");
        for (std::size_t k = 0; k + 1 < n; k += quick ? 1 : 5) add(at(static_cast<float>(k) + 0.5f), "mid");
        for (std::size_t k = 0; k + 1 < n; k += quick ? 2 : 9) add(at(static_cast<float>(k) + random_unit()), "random");
        for (std::size_t j = 7; j + 1 < n; j += 8) // every block boundary 8k+7 -> 8k+8
            for (float frac : {0.f, 1e-4f, 0.25f, 0.5f, 0.75f, 0.9999f}) add(at(static_cast<float>(j) + frac), "boundary");
        add(length * 1.0001f + 0.01f, "clamp"); add(length + 1.f, "clamp"); add(0.f, "start"); add(1e-6f, "start");
        // Loop wrap: previous time near the end, time near the start, loops 1 (trajectory form).
        cases.push_back({name, std::max(0.f, length - at(0.6f)), at(0.3f), 1, "wrap"});
        cases.push_back({name, std::max(0.f, length - at(7.5f)), at(8.5f), 1, "wrap"});
        cases.push_back({name, at(2.25f), at(3.75f), 0, "advance"});
    }
    return cases;
}

void task_fetch(Guest& g, const Cpp& cpp, bool quick, std::ostream& report, const std::string& policy, bool expect_exact,
                bool& ok) {
    const auto cases = fetch_cases(cpp.source, quick);
    Tally plain, boundary, traj, wrap;
    std::uint64_t lane3_copy = 0, lane3_one = 0, lane3_other = 0;
    std::uint64_t boundary_cases = 0;
    const auto start = std::chrono::steady_clock::now();
    for (const auto& c : cases) {
        const auto& clip = cpp.source.clip(c.clip);
        if (c.kind == "wrap" || c.kind == "advance") {
            // Trajectory form: the evaluator's Clip command (sample + trajectory delta) vs GetSQTs with FetchSys+12 set.
            const anim::PoseCommand cmd{.kind = anim::PoseCommand::Kind::Clip, .name = c.clip, .previous_time = c.previous, .time = c.time, .loops = c.loops};
            const auto expected = words_of(cpp.evaluator.evaluate(std::span<const anim::PoseCommand>(&cmd, 1)));
            (c.kind == "wrap" ? wrap : traj).add(get_sqts(g, g.fetch_traj, c.clip, c.previous, c.time, c.loops, true), expected, c.clip + " " + c.kind);
            continue;
        }
        const auto expected = words_of(cpp.evaluator.sample_clip(clip, c.time));
        const auto got = get_sqts(g, g.fetch_plain, c.clip, c.time, c.time, 0, true);
        // TU3 scale lane 3: the two-frame path (82D1E1E0..E240, vperm control 822FB890 = lanes 0,1,0,0
        // then lane 2 inserted) interpolates a copy of lane 0, so scale.w == scale.x; the one-frame path
        // keeps the identity prefill (82D1DF60..E054, 1.0).
        for (const auto& bone : got) {
            if (bone[3] == bone[0]) ++lane3_copy;
            else if (bone[3] == 0x3F800000u) ++lane3_one;
            else ++lane3_other;
        }
        if (c.kind == "boundary") { ++boundary_cases; boundary.add(got, expected, c.clip + " t=" + hex(u(c.time))); }
        else plain.add(got, expected, c.clip + " " + c.kind + " t=" + hex(u(c.time)));
    }
    const double s = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    report << "[fetch " << policy << "] " << cases.size() << " (clip, time) cases, " << s << " s; TU3 scale lane 3 per bone (plain fetches): copy of lane 0 "
           << lane3_copy << ", identity 1.0 " << lane3_one << ", other " << lane3_other << "\n";
    if (expect_exact && lane3_other) ok = false;
    for (const auto& [t, name] : {std::pair{&plain, "sample_clip exact/mid/random/clamp"}, std::pair{&boundary, "sample_clip block boundary"},
                                  std::pair{&traj, "Clip+trajectory (advance)"}, std::pair{&wrap, "Clip+trajectory (loop wrap)"}}) {
        report << "  " << t->line(name) << "\n";
        for (const auto& e : t->examples) report << "    " << e << "\n";
        if (expect_exact && !t->passes()) ok = false;
    }
}
} // namespace

namespace {
// ------------------------------------------------------------------ task 2
anim::PoseCommand clip_cmd(const std::string& name, float t) {
    return {.kind = anim::PoseCommand::Kind::Clip, .name = name, .previous_time = t, .time = t, .loops = 0};
}


void task_ops(Guest& g, const Cpp& cpp, bool quick, std::ostream& report, const std::string& policy, bool expect_exact, bool& ok) {
    const auto start = std::chrono::steady_clock::now();
    std::map<std::string, Tally> tallies;
    // Inputs: real sampled poses. Channel-animation clips feed ChannelBlend.
    std::vector<std::string> clips, channel_clips;
    for (const auto n : cpp.source.frames().clip_names()) {
        const auto& c = cpp.source.clip(std::string(n));
        bool channel = false;
        for (auto w : c.channel_weights) channel = channel || w != 0x3F800000u;
        (channel ? channel_clips : clips).emplace_back(n);
    }
    const std::size_t stride = quick ? 397 : 37;
    std::vector<std::pair<std::string, float>> samples; // (clip, time)
    for (std::size_t k = 0; k < clips.size(); k += stride) {
        const auto& c = cpp.source.clip(clips[k]);
        samples.emplace_back(clips[k], static_cast<float>(c.frames.size() - 1) / fw(c.fps_bits) * random_unit());
    }
    std::vector<std::pair<std::string, float>> channel_samples;
    for (std::size_t k = 0; k < channel_clips.size(); k += quick ? channel_clips.size() / 4 + 1 : 1) {
        const auto& c = cpp.source.clip(channel_clips[k]);
        channel_samples.emplace_back(channel_clips[k], static_cast<float>(c.frames.size() - 1) / fw(c.fps_bits) * random_unit());
    }
    report << "[ops " << policy << "] " << samples.size() << " sampled poses, " << channel_samples.size() << " channel-animation poses\n";

    // TU3 smoothstep weights (GetBlend) as blend inputs, plus edges.
    std::vector<float> weights = {0.f, 1.f, 0.5f, 1e-7f, std::nextafter(1.f, 0.f), 0.25f, 0.75f, 0.0123f, 0.987f};
    for (int k = 1; k < (quick ? 4 : 16); ++k) {
        const float w = static_cast<float>(k) / (quick ? 4.f : 16.f);
        weights.push_back(std::fma(w * w, 3.f, -((w * w * w) * 2.f)));
    }

    const auto run = [&](const std::vector<anim::PoseCommand>& commands, const std::string& name, bool inject) {
        // C++
        const auto expected_pose = cpp.evaluator.evaluate(commands);
        // TU3
        begin(g);
        std::size_t fetched = 0;
        std::vector<PoseWords> clip_words;
        for (const auto& c : commands) {
            switch (c.kind) {
            case anim::PoseCommand::Kind::Clip:
                acs_fetch(g, c.name, c.previous_time, c.time, c.loops);
                if (inject) // the C++ Clip result (sample + trajectory delta on bone 0) replaces TU3's fetched words
                    write_pose(g, stack_buffer(g, stack_count(g) - 1), words_of(cpp.evaluator.evaluate(std::span<const anim::PoseCommand>(&c, 1))));
                ++fetched;
                break;
            case anim::PoseCommand::Kind::Pose: acs_pose(g, c.name); break;
            case anim::PoseCommand::Kind::Blend: acs_blend(g, c.weight); break;
            case anim::PoseCommand::Kind::ChannelBlend: acs_channel_blend(g, c.weight, c.flag); break;
            case anim::PoseCommand::Kind::WeightedBlend: acs_nblend(g, c.weights); break;
            case anim::PoseCommand::Kind::Add: acs_add(g, c.flag); break;
            case anim::PoseCommand::Kind::Mirror: acs_mirror(g, c.trajectory_mode); break;
            }
        }
        if (stack_count(g) != 1) throw std::runtime_error("TU3 ACS stack holds " + std::to_string(stack_count(g)) + " entries after " + name);
        const auto got = read_pose(g, stack_buffer(g, 0));
        tallies[name].add(got, words_of(expected_pose), name);
        // Hierarchy: SQTtoLocal + extract, LocaltoGlobal + extract.
        acs_call(g, 0x828CE348); check_errors(g, "SQTtoLocal");
        const auto local = extract_matrices(g);
        acs_call(g, 0x828CE760); check_errors(g, "LocaltoGlobal");
        const auto global = extract_matrices(g);
        end_commands(g);
        std::vector<anim::Matrix> locals;
        const auto pose = pose_from(got); // the hierarchy is checked on the TU3 pose words themselves
        for (const auto& s : pose) locals.push_back(anim::sqt_to_matrix(s));
        tallies["SQTtoLocal 828D3800"].add(local, words_of(locals), name + " local");
        tallies["LocaltoGlobal 828D3B58"].add(global, words_of(cpp.evaluator.hierarchy(pose)), name + " global");
    };

    using K = anim::PoseCommand::Kind;
    for (std::size_t s = 0; s + 1 < samples.size(); ++s) {
        const auto& [a, ta] = samples[s];
        const auto& [b, tb] = samples[s + 1];
        // Blend over the weight set.
        for (const float w : weights) run({clip_cmd(a, ta), clip_cmd(b, tb), {.kind = K::Blend, .weight = w}}, "Blend 828CAE48", true);
        // NBlend with 2..4 inputs.
        if (s + 3 < samples.size()) {
            const auto& [c, tc] = samples[s + 2];
            const auto& [d, td] = samples[s + 3];
            // NBlend validates its weights (828CB650..7F8: each in [-1e-4, 1.0001], sum in [0.9999, 1.0001],
            // else ACS error bit 2 and no blend); the sets here are normalised as blend spaces produce them.
            std::vector<float> rnd = {random_unit() + 0.01f, random_unit() + 0.01f, random_unit() + 0.01f, random_unit() + 0.01f};
            const float sum = rnd[0] + rnd[1] + rnd[2] + rnd[3];
            for (auto& r : rnd) r /= sum;
            for (const auto& ws : std::vector<std::vector<float>>{{0.5f, 0.5f}, {0.2f, 0.3f, 0.5f}, {0.1f, 0.2f, 0.3f, 0.4f}, {1.f, 0.f, 0.f}, rnd}) {
                std::vector<anim::PoseCommand> cmds;
                const std::pair<std::string, float> in[4] = {samples[s], samples[s + 1], {c, tc}, {d, td}};
                for (std::size_t k = 0; k < ws.size(); ++k) cmds.push_back(clip_cmd(in[k].first, in[k].second));
                cmds.push_back({.kind = K::WeightedBlend, .weights = ws});
                run(cmds, "NBlend 828CB640", true);
            }
        }
        // AddSQT with the bind poses AddBindPose uses.
        run({clip_cmd(a, ta), {.kind = K::Pose, .name = "RIG_TPOSE"}, {.kind = K::Add, .flag = true}}, "AddSQT 828CCC08", true);
        run({clip_cmd(a, ta), {.kind = K::Pose, .name = "BOARD_BACKWARDS"}, {.kind = K::Add, .flag = false}}, "AddSQT 828CCC08", true);
        run({clip_cmd(a, ta), clip_cmd(b, tb), {.kind = K::Add, .flag = true}}, "AddSQT 828CCC08", true);
        run({clip_cmd(a, ta), clip_cmd(b, tb), {.kind = K::Add, .flag = false}}, "AddSQT 828CCC08", true);
        // Mirror, each trajectory mode.
        for (std::uint32_t mode : {0u, 1u, 2u}) run({clip_cmd(a, ta), {.kind = K::Mirror, .trajectory_mode = mode}}, "Mirror 828CDAF8 mode " + std::to_string(mode), true);
    }
    for (std::size_t s = 0; s < channel_samples.size(); ++s) {
        const auto& [a, ta] = channel_samples[s];
        const auto& [b, tb] = samples[s % samples.size()];
        for (const float w : weights)
            for (const bool flag : {false, true}) {
                run({clip_cmd(b, tb), clip_cmd(a, ta), {.kind = K::ChannelBlend, .weight = w, .flag = flag}}, std::string("ChannelBlend 828CC210 ") + (flag ? "flag 1" : "flag 0"), true);
                run({clip_cmd(a, ta), clip_cmd(b, tb), {.kind = K::ChannelBlend, .weight = w, .flag = flag}}, std::string("ChannelBlend 828CC210 ") + (flag ? "flag 1" : "flag 0"), true);
            }
    }
    const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    for (const auto& [name, t] : tallies) {
        report << "  " << t.line(name) << "\n";
        for (const auto& e : t.examples) report << "    " << e << "\n";
        if (expect_exact && !t.passes()) ok = false;
    }
    report << "  (" << secs << " s)\n";

    // ---- scalar weight paths ----
    Tally transition, phase_weight, phase_gate;
    // TransitionBlend::GetBlend 82B963D8: object +20 time, +24 elapsed -> f1.
    const auto object = g.scratch + 8192;
    std::vector<float> times = {0.f, 0.01f, 0.04999f, 0.05f, std::bit_cast<float>(0x3D4CCCCCu), std::bit_cast<float>(0x3D4CCCCDu), 0.1f, 0.2f, 0.25f, 1.f / 3.f, 0.5f, 1.f, 2.f};
    std::vector<float> elapsed_values = {-0.1f, 0.f, 1e-6f};
    for (int k = 0; k <= (quick ? 40 : 400); ++k) elapsed_values.push_back(static_cast<float>(k) / (quick ? 20.f : 200.f) * 1.2f);
    for (const float t : times)
        for (const float e : elapsed_values) {
            g.it.mem.put32(object + 20, u(t)); g.it.mem.put32(object + 24, u(e));
            g.reset_stack(); g.it.r[3] = object; g.it.call(0x82B963D8);
            const auto got = u(static_cast<float>(g.it.f[1]));
            anim::PlaybackTransition tr{anim::PlaybackTree{anim::ClipNode{"A", {}}}, anim::PlaybackTree{anim::ClipNode{"B", {}}},
                                        anim::TransitionSettings{.kind = 2, .seconds = t}};
            tr.elapsed = e;
            transition.add_scalar(got, u(tr.weight()), "GetBlend time " + hex(u(t)) + " elapsed " + hex(u(e)));
        }
    // PhaseBlend::Eval 82D24D80: weight +32, children +52/+56, sorted {value, child} vector +64..+68,
    // params r4 (+0 ACS, +16 cull), enabled r5. Children and Blend are host recorders here.
    g.it.stub(0x828CAE48, [&g](Interpreter& x) { g.blend_weights.push_back(u(static_cast<float>(x.f[1]))); });
    const auto pb = g.scratch + 9000, params = g.scratch + 9200, vtab = g.scratch + 9300, kids = g.scratch + 9400, vec = g.scratch + 9600;
    g.it.mem.put32(vtab + 12, child_stub);
    for (std::uint32_t k = 0; k < 3; ++k) g.it.mem.put32(kids + 16 * k, vtab);
    std::vector<float> phase_weights = {-0.25f, 0.f, 1e-7f, 1.f, 1.0001f, 1.5f, std::nextafter(1.f, 0.f), 0.5f, std::nextafter(0.5f, 1.f)};
    for (int k = 0; k <= (quick ? 50 : 1000); ++k) phase_weights.push_back(static_cast<float>(k) / (quick ? 50.f : 1000.f));
    for (const std::uint32_t children : {2u, 3u})
        for (const auto [left, right] : std::vector<std::pair<std::uint32_t, std::uint32_t>>{{0, 1}, {1, 2}, {0, 2}}) {
            if (right >= children) continue;
            for (const float cull : {0.f, 0.05f, 0.1f, 0.25f, 0.3f, 0.45f})
                for (const float w : phase_weights)
                    for (const bool enabled : {true, false}) {
                        for (std::uint32_t k = 0; k < children; ++k) { g.it.mem.put32(vec + 8 * k, u(static_cast<float>(k))); g.it.mem.put32(vec + 8 * k + 4, kids + 16 * k); }
                        g.it.mem.put32(pb + 32, u(w)); g.it.mem.put32(pb + 52, kids + 16 * left); g.it.mem.put32(pb + 56, kids + 16 * right);
                        g.it.mem.put32(pb + 64, vec); g.it.mem.put32(pb + 68, vec + 8 * children);
                        g.it.mem.put32(params, g.acs); g.it.mem.put32(params + 16, u(cull));
                        g.child_calls.clear(); g.blend_weights.clear();
                        g.reset_stack(); g.it.r[3] = pb; g.it.r[4] = params; g.it.r[5] = enabled ? 1 : 0; g.it.call(0x82D24D80);
                        // C++: PhaseBlend over ClipNode children; enabled children emit Clip commands, blend emits Blend.
                        std::vector<anim::PlaybackTree> tree_children;
                        for (std::uint32_t k = 0; k < children; ++k) tree_children.push_back(anim::PlaybackTree{anim::ClipNode{std::string(1, char('A' + k)), {}}});
                        anim::PhaseBlend phase(anim::AttributeName{}, std::move(tree_children));
                        phase.left = left; phase.right = right; phase.weight = w;
                        std::vector<anim::PoseCommand> out;
                        anim::Evaluation evaluation{.cull_threshold = cull};
                        phase.evaluate(evaluation, enabled, out);
                        std::string cpp_gate, tu3_gate;
                        std::vector<std::uint32_t> cpp_blends;
                        for (const auto& c : out) {
                            if (c.kind == anim::PoseCommand::Kind::Clip) cpp_gate += c.name;
                            else if (c.kind == anim::PoseCommand::Kind::Blend) cpp_blends.push_back(u(c.weight));
                        }
                        for (const auto& [child, en] : g.child_calls) if (en) tu3_gate += char('A' + (child - kids) / 16);
                        const std::string what = "phase cull " + hex(u(cull)) + " w " + hex(u(w)) + " L" + std::to_string(left) + " R" + std::to_string(right) + "/" +
                                                 std::to_string(children) + (enabled ? " on" : " off");
                        phase_gate.add_scalar(tu3_gate == cpp_gate && g.blend_weights.size() == cpp_blends.size() ? 1u : 0u, 1u, what + " gate tu3 " + tu3_gate + " cpp " + cpp_gate);
                        if (g.blend_weights.size() == 1 && cpp_blends.size() == 1) phase_weight.add_scalar(g.blend_weights[0], cpp_blends[0], what);
                    }
        }
    g.it.unstub(0x828CAE48);
    for (const auto& [t, name] : {std::pair{&transition, "TransitionBlend::GetBlend 82B963D8"}, std::pair{&phase_weight, "PhaseBlend::Eval weight 82D24D80"},
                                  std::pair{&phase_gate, "PhaseBlend::Eval gating 82D24D80"}}) {
        report << "  " << t->line(name) << "\n";
        for (const auto& e : t->examples) report << "    " << e << "\n";
        if (expect_exact && !t->passes()) ok = false;
    }
}
} // namespace

namespace {
// ------------------------------------------------------------------ task 3
struct RecordedTick {
    std::uint64_t tick{};
    std::vector<anim::PoseCommand> commands;
    PoseWords reference_pose; // out.pose: the reference production evaluator (plain key sampling)
};

std::vector<std::string> split(const std::string& line) {
    std::vector<std::string> out; std::istringstream s(line); std::string t;
    while (s >> t) out.push_back(t);
    return out;
}
float hexf(const std::string& t) { return fw(static_cast<std::uint32_t>(std::stoul(t, nullptr, 16))); }

anim::PoseCommand parse_command(const std::vector<std::string>& t) { // t[0] = "out.cmd.e"
    using K = anim::PoseCommand::Kind;
    const auto& k = t.at(1);
    if (k == "clip") return {.kind = K::Clip, .name = t.at(2), .previous_time = hexf(t.at(3)), .time = hexf(t.at(4)), .loops = static_cast<std::uint32_t>(std::stoul(t.at(5)))};
    if (k == "blend") return {.kind = K::Blend, .weight = hexf(t.at(2))};
    if (k == "wblend") {
        anim::PoseCommand c{.kind = K::WeightedBlend};
        const auto n = std::stoul(t.at(2));
        for (std::size_t i = 0; i < n; ++i) c.weights.push_back(hexf(t.at(3 + i)));
        return c;
    }
    if (k == "cblend") return {.kind = K::ChannelBlend, .weight = hexf(t.at(2)), .flag = t.at(3) == "1"};
    if (k == "pose") return {.kind = K::Pose, .name = t.at(2)};
    if (k == "add") return {.kind = K::Add, .flag = t.at(2) == "1"};
    if (k == "mirror") return {.kind = K::Mirror, .trajectory_mode = static_cast<std::uint32_t>(std::stoul(t.at(2)))};
    throw std::runtime_error("unknown recorded pose command " + k);
}

std::vector<RecordedTick> read_recording(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    std::string line;
    std::vector<RecordedTick> ticks;
    std::vector<anim::PoseCommand> commands;
    PoseWords pose;
    bool in_out = false, ok = false;
    std::uint64_t tick = 0;
    const auto flush = [&] {
        if (in_out && ok && !commands.empty()) ticks.push_back({tick, commands, pose});
    };
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.starts_with("TICK ")) { flush(); in_out = false; ok = false; tick = std::stoull(line.substr(5)); continue; }
        if (line.starts_with("OUT ")) { in_out = true; continue; }
        if (!in_out) continue;
        if (line == "out.ok 1") { ok = true; continue; }
        if (line.starts_with("out.cmd ")) { commands.clear(); continue; }
        if (line.starts_with("out.cmd.e ")) { commands.push_back(parse_command(split(line))); continue; }
        if (line.starts_with("out.pose ")) { pose.clear(); continue; }
        if (line.starts_with("out.pose.e ")) {
            const auto t = split(line);
            Words12 w{};
            for (std::size_t k = 0; k < 12; ++k) w[k] = static_cast<std::uint32_t>(std::stoul(t.at(2 + k), nullptr, 16));
            pose.push_back(w);
        }
    }
    flush();
    return ticks;
}

struct TickTotals {
    Tally pose, local, global, extract_layout;
    std::uint64_t ticks_considered{}, ticks_run{}, differing_from_reference{}, differing_run{}, scenarios_run{};
    std::map<std::string, std::uint64_t> mismatched_by_scenario;
};

struct TickResult { PoseWords pose; std::vector<Matrix16> local, global; };
// One pose command list through the ACS in command order, then SQTtoLocal /
// LocaltoGlobal with ExtractData as EvalCurrAnim 82D18D58 does. Immediate mode
// reads the SQT stack top directly (and checks ExtractData type 0 gives the same
// words); deferred mode extracts SQTs with ExtractData type 0 (filled by the jobs).
TickResult tu3_commands(Guest& g, const std::vector<anim::PoseCommand>& commands, bool deferred, Tally* sqt_extract_check = nullptr) {
    begin(g);
    for (const auto& c : commands) {
        using K = anim::PoseCommand::Kind;
        switch (c.kind) {
        case K::Clip: acs_fetch(g, anim::abin::to_ascii_upper(c.name), c.previous_time, c.time, c.loops); break;
        case K::Pose: acs_pose(g, anim::abin::to_ascii_upper(c.name)); break;
        case K::Blend: acs_blend(g, c.weight); break;
        case K::ChannelBlend: acs_channel_blend(g, c.weight, c.flag); break;
        case K::WeightedBlend: acs_nblend(g, c.weights); break;
        case K::Add: acs_add(g, c.flag); break;
        case K::Mirror: acs_mirror(g, c.trajectory_mode); break;
        }
    }
    const auto sqt = g.scratch + 16384, local = g.scratch + 20480, global = g.scratch + 24576;
    TickResult out;
    if (!deferred) {
        if (stack_count(g) != 1) throw std::runtime_error("TU3 ACS stack holds " + std::to_string(stack_count(g)) + " entries");
        out.pose = read_pose(g, stack_buffer(g, 0));
    }
    extract(g, 0, sqt, g.bones * 12); check_errors(g, "ExtractData SQT");
    acs_call(g, 0x828CE348); check_errors(g, "SQTtoLocal");
    extract(g, 1, local, g.bones * 16); check_errors(g, "ExtractData local");
    acs_call(g, 0x828CE760); check_errors(g, "LocaltoGlobal");
    extract(g, 1, global, g.bones * 16); check_errors(g, "ExtractData global");
    end_commands(g);
    if (deferred) out.pose = read_pose(g, sqt);
    else if (sqt_extract_check) sqt_extract_check->add(read_pose(g, sqt), out.pose, "ExtractData type 0 layout");
    out.local = read_matrices(g, local);
    out.global = read_matrices(g, global);
    return out;
}

void run_tick(Guest& g, const Cpp& cpp, const RecordedTick& t, const std::string& scenario, TickTotals& totals, std::ostream& detail) {
    const auto expected_pose = cpp.evaluator.evaluate(t.commands);
    const auto r = tu3_commands(g, t.commands, false, &totals.extract_layout);
    std::vector<anim::Matrix> locals;
    for (const auto& s : expected_pose) locals.push_back(anim::sqt_to_matrix(s));
    const std::string what = scenario + " tick " + std::to_string(t.tick);
    const bool a = totals.pose.add(r.pose, words_of(expected_pose), what + " pose");
    const bool b = totals.local.add(r.local, words_of(locals), what + " local");
    const bool c = totals.global.add(r.global, words_of(cpp.evaluator.hierarchy(expected_pose)), what + " global");
    if (!(a && b && c)) { ++totals.mismatched_by_scenario[scenario]; detail << "MISMATCH " << what << "\n"; }
}

void task_ticks(Guest& g, const Cpp& cpp, const std::filesystem::path& recordings_root, bool quick, std::ostream& report,
                std::ostream& detail, const std::string& policy, bool expect_exact, bool& ok) {
    const auto start = std::chrono::steady_clock::now();
    TickTotals totals;
    std::vector<std::filesystem::path> files;
    for (const char* corpus : {"recordings", "actor"}) {
        const auto dir = recordings_root / corpus;
        if (!std::filesystem::is_directory(dir)) continue;
        for (const auto& e : std::filesystem::directory_iterator(dir))
            if (e.path().filename().string().ends_with(".rec.txt")) files.push_back(e.path());
    }
    std::sort(files.begin(), files.end());
    if (quick) { // a spread of trick scenarios, both corpora
        std::vector<std::filesystem::path> picked;
        for (std::size_t k = 0; k < files.size(); k += files.size() / 12 + 1) picked.push_back(files[k]);
        files = picked;
    }
    std::set<std::string> scenarios_with_runs;
    for (const auto& path : files) {
        const auto stem = path.filename().string();
        const auto scenario = path.parent_path().filename().string() + "/" + stem.substr(0, stem.size() - 8);
        const auto ticks = read_recording(path);
        std::size_t run_here = 0;
        for (std::size_t k = 0; k < ticks.size(); ++k) {
            const auto& t = ticks[k];
            ++totals.ticks_considered;
            // Does the game configuration (VbrBlockBoundary) differ from the recorded reference pose?
            const bool differs = words_of(cpp.evaluator.evaluate(t.commands)) != t.reference_pose;
            totals.differing_from_reference += differs;
            const bool take = quick ? (run_here < 24 && (differs || k % 17 == 0)) : true;
            if (!take) continue;
            run_tick(g, cpp, t, scenario, totals, detail);
            ++totals.ticks_run; totals.differing_run += differs; ++run_here;
            scenarios_with_runs.insert(scenario);
        }
    }
    totals.scenarios_run = scenarios_with_runs.size();
    const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    report << "[ticks " << policy << "] " << files.size() << " recordings, " << totals.ticks_considered << " recorded ticks with a pose ("
           << totals.differing_from_reference << " where VbrBlockBoundary differs from the recorded reference pose); ran "
           << totals.ticks_run << " ticks of " << totals.scenarios_run << " scenarios through TU3 (" << totals.differing_run
           << " of them differing ticks), " << secs << " s\n";
    for (const auto& [t, name] : {std::pair{&totals.pose, "pose SQT words (stack top)"}, std::pair{&totals.local, "SQTtoLocal + ExtractData"},
                                  std::pair{&totals.global, "LocaltoGlobal + ExtractData"}, std::pair{&totals.extract_layout, "ExtractData type 0 = stack top"}}) {
        report << "  " << t->line(name) << "\n";
        for (const auto& e : t->examples) report << "    " << e << "\n";
        if (expect_exact && !t->passes()) ok = false;
    }
    for (const auto& [s, n] : totals.mismatched_by_scenario) report << "  mismatching ticks in " << s << ": " << n << "\n";
}
} // namespace

namespace {
// ------------------------------------------------------------------ deferred mode (game ACS configuration)
// The same recorded command lists through an ACS built in deferred mode
// (ACSParams word 13 = 1, as Simulation::InitAnimation 82858A30 and every other
// in-game NewACS caller except SceneCharacterAnim pass): the ops encode
// commands (times and weights quantised), EndCommandSet 828D19B8 -> Schedule
// 828D08B0 hands them to the engines and the jobs (VBR fetch job 82D1E648,
// ACSsqtBlend_job 828D6A58, pose / reuse / set-data jobs) do the arithmetic.
void task_deferred(Guest& immediate, Guest& deferred, const Cpp& cpp, const std::filesystem::path& recordings_root, bool quick,
                   std::ostream& report, std::ostream& detail, const std::string& policy, bool expect_exact, bool& ok) {
    const auto start = std::chrono::steady_clock::now();
    Tally vs_cpp_pose, vs_cpp_local, vs_cpp_global, vs_immediate_pose, vs_immediate_global;
    Tally replay_vs_immediate, replay_vs_immediate_global, replay_vs_cpp, replay_vs_cpp_global;
    // The C++ CommandEncoding::Deferred evaluator on the recorded commands: its own encoding, nothing taken from TU3.
    Tally own_pose, own_local, own_global, own_times, own_weights;
    std::uint64_t ticks_equal_own = 0;
    std::uint64_t not_replayed = 0;
    std::map<std::uint32_t, std::uint64_t> weight_types;
    std::vector<std::filesystem::path> files;
    for (const char* corpus : {"recordings", "actor"}) {
        const auto dir = recordings_root / corpus;
        if (!std::filesystem::is_directory(dir)) continue;
        for (const auto& e : std::filesystem::directory_iterator(dir))
            if (e.path().filename().string().ends_with(".rec.txt")) files.push_back(e.path());
    }
    std::sort(files.begin(), files.end());
    std::vector<std::filesystem::path> picked;
    for (std::size_t k = 0; k < files.size(); k += quick ? files.size() / 6 + 1 : 1) picked.push_back(files[k]);
    std::uint64_t ticks_run = 0, ticks_equal_cpp = 0, ticks_equal_immediate = 0;
    std::map<std::string, std::uint64_t> commands_seen;
    for (const auto& path : picked) {
        const auto stem = path.filename().string();
        const auto scenario = path.parent_path().filename().string() + "/" + stem.substr(0, stem.size() - 8);
        const auto ticks = read_recording(path);
        for (std::size_t k = 0; k < ticks.size(); k += quick ? 9 : 1) {
            const auto& t = ticks[k];
            for (const auto& c : t.commands) ++commands_seen[std::to_string(static_cast<int>(c.kind))];
            const auto expected_pose = cpp.evaluator.evaluate(t.commands);
            std::vector<anim::Matrix> locals;
            for (const auto& s : expected_pose) locals.push_back(anim::sqt_to_matrix(s));
            const auto imm = tu3_commands(immediate, t.commands, false);
            const std::string what = scenario + " tick " + std::to_string(t.tick);
            std::vector<std::pair<float, float>> fetch_times; // (previous, time) as BatchFetch 82D20788 receives them
            std::vector<std::pair<std::uint32_t, float>> job_weights; // (command type, weight) SQTProcessEngine 828D6708 stores for the job
            deferred.it.watch(0x82D20788, [&fetch_times](Interpreter& x) { fetch_times.emplace_back(static_cast<float>(x.f[1]), static_cast<float>(x.f[2])); });
            deferred.it.watch(0x828D6708, [&job_weights](Interpreter& x) { job_weights.emplace_back(static_cast<std::uint32_t>(x.r[6]), static_cast<float>(x.f[0])); });
            const auto def = tu3_commands(deferred, t.commands, true);
            deferred.it.unwatch(0x82D20788);
            deferred.it.unwatch(0x828D6708);
            // Only the blend commands carry a weight (command type 0 Blend, 1 ChannelBlend; 8 is AddSQT with field 0).
            const auto all_job_weights = job_weights;
            std::erase_if(job_weights, [](const auto& e) { return e.first != 0 && e.first != 1; });
            // Replay: the same list with the times / weights the deferred engines handed to BatchFetch and
            // the blend jobs, through the immediate TU3 path and the C++ evaluator.
            {
                std::vector<anim::PoseCommand> replay = t.commands;
                std::size_t next_time = 0, next_weight = 0;
                bool replayable = true;
                for (auto& c : replay) {
                    using K = anim::PoseCommand::Kind;
                    if (c.kind == K::Clip) {
                        if (next_time >= fetch_times.size()) { replayable = false; break; }
                        c.previous_time = fetch_times[next_time].first; c.time = fetch_times[next_time].second; ++next_time;
                    } else if (c.kind == K::Blend || c.kind == K::ChannelBlend) {
                        if (next_weight >= job_weights.size() || job_weights[next_weight].first != (c.kind == K::Blend ? 0u : 1u)) { replayable = false; break; }
                        ++weight_types[job_weights[next_weight].first];
                        c.weight = job_weights[next_weight].second; ++next_weight;
                    } // NBlend: the deferred encoding copies the float weights (XMemCpy at 828CB930), kept as recorded

                }
                if (replayable && next_time == fetch_times.size() && next_weight == job_weights.size()) {
                    const auto imm_q = tu3_commands(immediate, replay, false);
                    replay_vs_immediate.add(def.pose, imm_q.pose, what + " deferred vs immediate(quantised inputs) pose");
                    replay_vs_immediate_global.add(def.global, imm_q.global, what + " deferred vs immediate(quantised inputs) global");
                    const auto cpp_q = cpp.evaluator.evaluate(replay);
                    replay_vs_cpp.add(def.pose, words_of(cpp_q), what + " deferred vs C++(quantised inputs) pose");
                    replay_vs_cpp_global.add(def.global, words_of(cpp.evaluator.hierarchy(cpp_q)), what + " deferred vs C++(quantised inputs) global");
                } else {
                    ++not_replayed;
                    if (not_replayed <= 6) {
                        detail << "NOT-REPLAYED " << what << " types:";
                        for (const auto& [type, w] : all_job_weights) detail << " " << type << "/" << hex(u(w));
                        detail << " commands:";
                        for (const auto& c : t.commands) detail << " " << static_cast<int>(c.kind);
                        detail << "\n";
                    }
                }
            }
            {
                // Encoded inputs: deferred_command_inputs vs the (previous, time) BatchFetch received and the
                // weights SQTProcessEngine stored, in command order.
                std::size_t next_time = 0, next_weight = 0;
                for (const auto& c : t.commands) {
                    using K = anim::PoseCommand::Kind;
                    const auto encoded = anim::deferred_command_inputs(c);
                    if (c.kind == K::Clip && next_time < fetch_times.size()) {
                        own_times.add_scalar(u(fetch_times[next_time].first), u(encoded.previous_time), what + " " + c.name + " previous");
                        own_times.add_scalar(u(fetch_times[next_time].second), u(encoded.time), what + " " + c.name + " time");
                        ++next_time;
                    } else if ((c.kind == K::Blend || c.kind == K::ChannelBlend) && next_weight < job_weights.size()) {
                        own_weights.add_scalar(u(job_weights[next_weight].second), u(encoded.weight), what + " weight");
                        ++next_weight;
                    }
                }
                const auto own = cpp.deferred.evaluate(t.commands);
                std::vector<anim::Matrix> own_locals;
                for (const auto& s : own) own_locals.push_back(anim::sqt_to_matrix(s));
                own_pose.add(def.pose, words_of(own), what + " deferred vs C++ CommandEncoding::Deferred pose");
                const bool l = own_local.add(def.local, words_of(own_locals), what + " deferred vs C++ CommandEncoding::Deferred local");
                const bool gl = own_global.add(def.global, words_of(cpp.deferred.hierarchy(own)), what + " deferred vs C++ CommandEncoding::Deferred global");
                ticks_equal_own += l && gl;
            }
            [[maybe_unused]] const bool a = vs_cpp_pose.add(def.pose, words_of(expected_pose), what + " deferred pose vs C++");
            const bool b = vs_cpp_local.add(def.local, words_of(locals), what + " deferred local vs C++");
            const bool c = vs_cpp_global.add(def.global, words_of(cpp.evaluator.hierarchy(expected_pose)), what + " deferred global vs C++");
            const bool d = vs_immediate_pose.add(def.pose, imm.pose, what + " deferred vs immediate pose");
            const bool e = vs_immediate_global.add(def.global, imm.global, what + " deferred vs immediate global");
            double worst = 0;
            for (std::size_t bone = 0; bone < def.global.size(); ++bone)
                for (std::size_t w = 0; w < 16; ++w) worst = std::max(worst, std::abs(double(fw(def.global[bone][w])) - double(fw(imm.global[bone][w]))));
            if (worst > 1e-3) {
                detail << "DEFERRED-WORST " << worst << " " << what << " BatchFetch(prev,time):";
                for (const auto& [p0, t0] : fetch_times) detail << " " << hex(u(p0)) << "," << hex(u(t0));
                detail << " |";
                for (const auto& cmd : t.commands) {
                    using K = anim::PoseCommand::Kind;
                    switch (cmd.kind) {
                    case K::Clip: detail << " clip " << cmd.name << " " << hex(u(cmd.previous_time)) << " " << hex(u(cmd.time)) << " " << cmd.loops; break;
                    case K::Blend: detail << " blend " << cmd.weight; break;
                    case K::ChannelBlend: detail << " cblend " << cmd.weight << " " << cmd.flag; break;
                    case K::WeightedBlend: detail << " wblend " << cmd.weights.size(); break;
                    case K::Pose: detail << " pose " << cmd.name; break;
                    case K::Add: detail << " add " << cmd.flag; break;
                    case K::Mirror: detail << " mirror " << cmd.trajectory_mode; break;
                    }
                }
                detail << "\n";
            }
            ++ticks_run;
            ticks_equal_cpp += b && c;
            ticks_equal_immediate += d && e;
            if (!(b && c)) detail << "DEFERRED " << what << "\n";
        }
    }
    const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    report << "[deferred " << policy << "] " << picked.size() << " recordings, " << ticks_run << " ticks through the deferred ACS ("
           << ticks_equal_immediate << " equal to the immediate TU3 path in every SQT and global word; " << ticks_equal_cpp
           << " whose local and global matrices equal the C++ evaluator on the recorded times and weights; " << ticks_equal_own
           << " whose local and global matrices equal the C++ CommandEncoding::Deferred evaluator), " << secs << " s\n";
    for (const auto& [t, name] : {std::pair{&own_times, "C++ encoded clip times vs BatchFetch"}, std::pair{&own_weights, "C++ encoded weights vs blend jobs"},
                                  std::pair{&own_pose, "deferred vs C++ Deferred mode, pose"}, std::pair{&own_local, "  same, local matrices"},
                                  std::pair{&own_global, "  same, global matrices"}}) {
        report << "  " << t->line(name) << "\n";
        for (const auto& ex : t->examples) report << "    " << ex << "\n";
    }
    if (expect_exact && (own_times.exact != own_times.words || own_weights.exact != own_weights.words || !own_pose.passes() ||
                         own_local.exact != own_local.words || own_global.exact != own_global.words || ticks_equal_own != ticks_run))
        ok = false;
    for (const auto& [t, name] : {std::pair{&vs_cpp_pose, "deferred pose vs C++"}, std::pair{&vs_cpp_local, "deferred local vs C++"},
                                  std::pair{&vs_cpp_global, "deferred global vs C++"}, std::pair{&vs_immediate_pose, "deferred vs immediate pose"},
                                  std::pair{&vs_immediate_global, "deferred vs immediate global"},
                                  std::pair{&replay_vs_immediate, "deferred vs immediate, quantised in"}, std::pair{&replay_vs_immediate_global, "  same, global matrices"},
                                  std::pair{&replay_vs_cpp, "deferred vs C++, quantised in"}, std::pair{&replay_vs_cpp_global, "  same, global matrices"}}) {
        report << "  " << t->line(name) << "\n";
        for (const auto& ex : t->examples) report << "    " << ex << "\n";
    }
    if (expect_exact && (!replay_vs_immediate.passes() || replay_vs_immediate.exact != replay_vs_immediate.words || !replay_vs_immediate_global.passes() ||
                         !replay_vs_cpp.passes() || !replay_vs_cpp_global.passes()))
        ok = false;
    report << "  ticks not replayed (unmatched time or weight counts): " << not_replayed << "; blend job command types:";
    for (const auto& [type, n] : weight_types) report << " " << type << "x" << n;
    report << "\n";
    report << "  jobs executed by code address:";
    for (const auto& [code, n] : deferred.job_code_runs) report << " " << hex(code) << "x" << n;
    report << "\n";
}
} // namespace

int main(int argc, char** argv) {
    if (argc < 6) {
        std::cerr << "Usage: skate3_anim_pose_tu3 TU3_DIR CLOSURE.asm ASSET_ROOT GRAPH_PARITY_DIR OUT_DIR [--quick] [--policy rust|vmx|both] "
                     "[--tasks fetch,ops,ticks,deferred] [--debug]\n";
        return 2;
    }
    const std::filesystem::path tu3 = argv[1], closure = argv[2], root = argv[3], recordings = argv[4], out_dir = argv[5];
    bool quick = false, debug = false;
    std::string policy = "both", tasks = "fetch,ops,ticks,deferred";
    for (int i = 6; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--quick") quick = true;
        else if (a == "--policy" && i + 1 < argc) policy = argv[++i];
        else if (a == "--tasks" && i + 1 < argc) tasks = argv[++i];
        else if (a == "--debug") debug = true;
        else { std::cerr << "unknown argument " << a << "\n"; return 2; }
    }
    if (!std::filesystem::exists(tu3 / "tu3-mapped.bin") || !std::filesystem::exists(closure) ||
        !std::filesystem::exists(root / "private/stock/data/anim/OnBoard.abin") || !std::filesystem::exists(root / "private/stock/data/anim/OffBoard.abin") ||
        (tasks.find("ticks") != std::string::npos && !std::filesystem::is_directory(recordings / "recordings"))) {
        std::printf("anim pose TU3 interpreter check skipped: private TU3 image, closure listing, stock banks or recordings absent\n");
        return 0;
    }
    try {
        const auto banks = anim::AnimationBanks::load(root);
        const anim::StockAnimation source(root);
        if (!source.has_trajectory()) throw std::runtime_error("hierarchy without trajectory: Clip commands would not use 82D178D8");
        const Cpp cpp{source, anim::PoseEvaluator(source, anim::KeySampling::VbrBlockBoundary),
                      anim::PoseEvaluator(source, anim::KeySampling::VbrBlockBoundary, anim::CommandEncoding::Deferred)};
        std::filesystem::create_directories(out_dir);
        bool all_ok = true;
        for (const std::string p : {std::string("rust"), std::string("vmx")}) {
            if (policy != "both" && policy != p) continue;
            const bool rust = p == "rust";
            Guest g(rust ? rust_policy_joint_build_candidate() : reference_joint_build_candidate(), rust ? rust_dot4 : reference_dot4);
            g.it.debug_registers = debug;
            setup(g, tu3, closure, banks);
            g.fetch_plain = make_fetch(g, false);
            g.fetch_traj = make_fetch(g, true);
            g.acs = make_acs(g, g.fetch_traj, 0);
            if (debug) { // BatchFetch 82D20788 alone: dump the ExtractType records
                auto& it = g.it;
                const auto name = std::string(source.frames().clip_names().front());
                const auto ext = g.allocate(64 * 16), outp = g.allocate(16);
                it.mem.put32(outp, g.out_buffer);
                g.reset_stack();
                it.r[3] = g.fetch_plain; it.r[4] = g.clip_headers.at(g.clip_ids.at(name)); g.set_f(1, 0.1f); g.set_f(2, 0.1f); it.r[7] = 0; it.r[8] = 1;
                it.r[9] = outp; it.r[10] = ext;
                it.call(0x82D20788);
                std::printf("BatchFetch %s returned %llu; hierarchy %08x bones %u\n", name.c_str(), static_cast<unsigned long long>(it.r[3]), g.hierarchy, g.bones);
                for (std::uint32_t e = 0; e < 9; ++e) {
                    std::printf("  entry %u:", e);
                    for (std::uint32_t k = 0; k < 16; ++k) std::printf(" %08x", it.mem.u32(ext + 64 * e + 4 * k));
                    std::printf("\n");
                }
            }
            const std::string label = rust ? "Rust host arithmetic" : "Xenon VMX reference candidate";
            std::string prefix = quick ? "quick-" : "";
            if (tasks != "fetch,ops,ticks,deferred") { std::string t = tasks; std::replace(t.begin(), t.end(), ',', '-'); prefix += t + "-"; }
            std::ostringstream report;
            std::ofstream detail(out_dir / (prefix + "mismatches-" + p + ".txt"));
            report << "== policy: " << label << (quick ? " (quick subset)" : " (full run)") << "\n";
            bool ok = true;
            lcg_state = 12345;
            if (tasks.find("fetch") != std::string::npos) task_fetch(g, cpp, quick, report, p, rust, ok);
            lcg_state = 777;
            if (tasks.find("ops") != std::string::npos) task_ops(g, cpp, quick, report, p, rust, ok);
            if (tasks.find("ticks") != std::string::npos) task_ticks(g, cpp, recordings, quick, report, detail, p, rust, ok);
            if (tasks.find("deferred") != std::string::npos) {
                Guest gd(rust ? rust_policy_joint_build_candidate() : reference_joint_build_candidate(), rust ? rust_dot4 : reference_dot4);
                gd.it.debug_registers = debug;
                setup(gd, tu3, closure, banks);
                gd.fetch_traj = make_fetch(gd, true);
                gd.scheduler = make_scheduler(gd);
                gd.acs = make_acs(gd, gd.fetch_traj, 1, gd.scheduler);
                task_deferred(g, gd, cpp, recordings, quick, report, detail, p, rust, ok);
                report << "deferred guest instructions " << gd.it.executed << "\n";
            }
            report << "guest instructions " << g.it.executed << ", distinct mnemonics " << g.it.histogram().size() << ":";
            for (const auto& [name, n] : g.it.histogram()) report << " " << name;
            const bool ran_deferred = tasks.find("deferred") != std::string::npos;
            report << "\n" << (rust ? (ok ? std::string("RESULT pass under host arithmetic: every compared word exact except SQT scale lane 3 (TU3 rule above)") +
                                                (ran_deferred ? "; the deferred path equals both evaluators on its quantised inputs\n" : "\n")
                                          : std::string("RESULT MISMATCH under host arithmetic\n"))
                                    : std::string("RESULT reported (VMX candidate)\n"));
            std::cout << report.str() << std::flush;
            std::ofstream(out_dir / (prefix + "results-" + p + ".txt")) << report.str();
            if (rust && !ok) all_ok = false;
        }
        return all_ok ? 0 : 3;
    } catch (const std::exception& e) {
        std::cerr << "ERROR " << e.what() << '\n';
        return 1;
    }
}
