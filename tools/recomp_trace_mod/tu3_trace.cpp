// TU3 trace / replay mod for the ReXGlue Skate 3 recomp (Skate3Recomp-Windows). HOST tooling: nothing here is game data.
//
// Loaded by the recomp's XInput1_4.dll proxy modloader (it LoadLibrary's every DLL under Mods\). It:
//  - finds guest memory through rexruntime's exported rex::Runtime::instance() / virtual_membase();
//  - hooks guest functions that the game reaches through INDIRECT calls (vtables / bctrl) by swapping their entry in the
//    recomp's function table (guest image end 0x831B0000, one 8-byte host pointer per guest instruction from the code base
//    0x82380000; skate3.exe's indirect calls load [base + 0x831B0000 + (target - 0x82380000) * 2]);
//  - records, once per call of the tick hook, the pad the game last read and skater fields read from guest memory
//    (big-endian) into recordings\tu3-<time>.trace.tsv (the port's --pad-record columns, then the configured watches) and
//    recordings\tu3-<time>.script.txt (the port's `TICK pad BUTTONS_HEX LT RT LX LY RX RY` lines, replayable there);
//  - F8 (game window focused): replays the configured pad script from the next tick, overriding pad 0 through the proxy's
//    XInputGetState function-pointer slot; F7 writes a marker comment; F6 starts a new recording pair.
//
// Configuration: tu3_trace.ini next to the DLL (see the default written on first run).
#include <windows.h>
#include <xinput.h>

#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace {

constexpr std::uint32_t kImageEnd = 0x831B0000u;  // function table start (guest)
constexpr std::uint32_t kCodeBase = 0x82380000u;
constexpr std::uint32_t kCodeSize = 0x00C2E16Cu;  // 82380000-82F9E16C (skate3.log "Function table initialized")
constexpr std::uint32_t kGetIdGrindTrick = 0x82D33160u; // li r3,202; blr: the self test of the table and of PPCContext.r3

using PPCFunc = void (*)(void* ctx, std::uint8_t* base);
using XInputGetStateFn = DWORD(WINAPI*)(DWORD, XINPUT_STATE*);

std::filesystem::path g_dir;  // the mod folder
std::ofstream g_log;
std::mutex g_log_mutex;
std::uint8_t* g_base = nullptr;

void log(const std::string& s) {
    std::lock_guard lock(g_log_mutex);
    if (!g_log.is_open()) return;
    std::time_t t = std::time(nullptr);
    char stamp[32];
    std::strftime(stamp, sizeof stamp, "%H:%M:%S", std::localtime(&t));
    g_log << '[' << stamp << "] " << s << std::endl;
}

std::string hex32(std::uint32_t v) {
    char b[16];
    std::snprintf(b, sizeof b, "%08X", v);
    return b;
}

// ---- guest memory (big-endian) ----
// skate3.exe's loads and stores add 0x1000 for guest addresses >= 0xE0000000 (`cmp edx,0E0000000h; setae r9b; shl r9d,0Ch`).
std::uint8_t* host(std::uint32_t a) { return g_base + a + (a >= 0xE0000000u ? 0x1000u : 0u); }
// Readability per 64 KB guest granule, cached: VirtualQuery walks the page tables of the whole (huge) committed guest
// region to size it and cost ~0.5 ms per call here, which slowed the game to ~35 ticks/s when it ran ~25 times a tick.
// 0 unknown, 1 readable, 2 not readable (2 is forgotten every few seconds by the worker). Stale entries are covered by
// the __try around every hot-path reader.
std::atomic<std::uint8_t> g_granule[0x10000];
bool granule_ok(std::uint32_t g) {
    const auto s = g_granule[g].load(std::memory_order_relaxed);
    if (s) return s == 1;
    const std::uint32_t a = g << 16;
    MEMORY_BASIC_INFORMATION mbi{};
    bool ok = VirtualQuery(host(a), &mbi, sizeof mbi) && mbi.State == MEM_COMMIT && !(mbi.Protect & (PAGE_NOACCESS | PAGE_GUARD)) &&
              reinterpret_cast<std::uintptr_t>(host(a)) + 0x10000u <= reinterpret_cast<std::uintptr_t>(mbi.BaseAddress) + mbi.RegionSize;
    g_granule[g].store(ok ? 1 : 2, std::memory_order_relaxed);
    return ok;
}
bool guest_ok(std::uint32_t a, std::uint32_t n = 4) {
    if (!g_base || a < 0x00010000u || a + n < a) return false;
    for (std::uint32_t g = a >> 16; g <= (a + n - 1) >> 16; ++g)
        if (!granule_ok(g)) return false;
    return true;
}
void forget_unreadable_granules() {
    for (auto& g : g_granule) {
        std::uint8_t two = 2;
        g.compare_exchange_strong(two, 0, std::memory_order_relaxed);
    }
}
// Uncached (VirtualQuery every call): only for the startup wait, where the answer changes while the runtime maps memory.
// (Cached, the first "not mapped yet" stuck and the worker never got past the wait: F8 did nothing, 2026-10-30.)
bool guest_committed(std::uint32_t a, std::uint32_t n) {
    if (!g_base || a < 0x00010000u || a + n < a) return false;
    MEMORY_BASIC_INFORMATION mbi{};
    if (!VirtualQuery(host(a), &mbi, sizeof mbi) || mbi.State != MEM_COMMIT || (mbi.Protect & (PAGE_NOACCESS | PAGE_GUARD))) return false;
    return reinterpret_cast<std::uintptr_t>(host(a)) + n <= reinterpret_cast<std::uintptr_t>(mbi.BaseAddress) + mbi.RegionSize;
}
std::uint32_t be32(std::uint32_t a) { return _byteswap_ulong(*reinterpret_cast<const std::uint32_t*>(host(a))); }
std::uint16_t be16(std::uint32_t a) { return _byteswap_ushort(*reinterpret_cast<const std::uint16_t*>(host(a))); }
float bef(std::uint32_t a) { const std::uint32_t u = be32(a); float f; std::memcpy(&f, &u, 4); return f; }
PPCFunc* table_slot(std::uint32_t guest) {
    return reinterpret_cast<PPCFunc*>(g_base + kImageEnd + static_cast<std::uint64_t>(guest - kCodeBase) * 2u);
}

// ---- address chains: "this +6B4 * +10" = r3 of the hook, add, dereference (u32 guest pointer), add ... ----
struct Chain {
    bool from_this = true;
    bool from_gm = false;  // "gm": the GameModule captured by the context hook
    std::uint32_t start = 0;
    std::vector<std::int64_t> ops;  // >= 0: add; -1: dereference
    bool valid = false;
};
Chain parse_chain(const std::string& text) {
    Chain c;
    std::istringstream in(text);
    std::string tok;
    if (!(in >> tok)) return c;
    if (tok == "this") c.from_this = true;
    else if (tok == "gm") { c.from_this = false; c.from_gm = true; }
    else { c.from_this = false; c.start = static_cast<std::uint32_t>(std::stoul(tok, nullptr, 16)); }
    while (in >> tok) {
        if (tok == "*") c.ops.push_back(-1);
        else if (tok[0] == '+') c.ops.push_back(static_cast<std::int64_t>(std::stoul(tok.substr(1), nullptr, 16)));
        else if (tok[0] == '-') c.ops.push_back(static_cast<std::int64_t>(0x100000000ll - std::stoll(tok.substr(1), nullptr, 16)));
        else return c;
    }
    c.valid = true;
    return c;
}
// GameModule (r3 of GameModule::Update 826D78B0, reached only through vtables 8230C764 / 823451B8), captured by the
// context hook: +4 SimController, +8 Simulation (+184 the gesture driver 82696030 runs on in SimUpdate1 82859EB4).
std::atomic<std::uint32_t> g_gm{0};
std::optional<std::uint32_t> resolve(const Chain& c, std::uint32_t self) {
    if (!c.valid) return std::nullopt;
    if (c.from_gm && !g_gm.load()) return std::nullopt;
    std::uint32_t a = c.from_this ? self : c.from_gm ? g_gm.load() : c.start;
    for (const auto op : c.ops) {
        if (op < 0) {
            if (!guest_ok(a)) return std::nullopt;
            a = be32(a);
        } else a = static_cast<std::uint32_t>(a + static_cast<std::uint32_t>(op));
    }
    return a;
}

struct Watch {
    std::string name, type;
    Chain chain;
};

// ---- configuration ----
struct Config {
    std::vector<std::uint32_t> tick_hooks;  // guest functions whose (indirect) calls mark a tick; r3 = this
    std::uint32_t tick_hook_filter_vtable = 0; // optional: only count calls whose *this == this vtable
    Chain filter;                            // optional: only count calls whose u32 at the chain == filter_value
    std::uint32_t filter_value = 0;
    std::uint32_t pad_hook = 0;              // optional: cXenonPadDevice::SampleButtons
    std::uint32_t context_hook = 0;          // optional: GameModule::Update 826D78B0, its r3 becomes the chain start "gm"
    Chain deck;                             // the deck body (position +16, velocity +32, rows +64 / +80 / +96)
    Chain phys;                              // u32 physics state id
    std::vector<Watch> watches;
    std::filesystem::path replay_script;
} g_cfg;

const char* kDefaultIni =
    "# tu3_trace.ini - TU3 trace / replay mod (see tools/recomp_trace_mod in the port repo).\n"
    "# Chains: 'this' (= r3 of the tick hook) or a guest hex address, then '+HEX' (add) and '*' (read a u32 guest pointer).\n"
    "# tick_hook=GUEST_HEX       a guest function reached through an indirect call, once per skater tick (repeatable)\n"
    "# tick_vtable=GUEST_HEX     optional: only calls whose this->vtable is this value count\n"
    "# filter=CHAIN VALUE        optional: only calls whose u32 at CHAIN equals VALUE (decimal) count\n"
    "# deck=CHAIN                the deck physics body (TU3 body: position +16, velocity +32, rotation rows +64/+80/+96)\n"
    "# phys=CHAIN                the current physical state object's vtable, written as its id (100 PhysicsGround ... 201 KnownAir)\n"
    "# watch=NAME TYPE CHAIN     extra column; TYPE u32 s32 f32 u16 u8 hex\n"
    "# pad_hook=GUEST_HEX        optional: cXenonPadDevice::SampleButtons (r3 device, user at +8; r4 float[24] out), logged per poll\n"
    "# replay=FILE               pad script for F8 (relative to this folder)\n"
    "#\n"
    "# Player = Sk8::Physics::PhysicalPlayerHiLOD (vtable 82328688). Slot 16 (+64) 82DB6CB0 = 'Post 5-Jobs', the last per-tick\n"
    "# call, reached from RunPhysicsJobs 8275F1E8 through the vcall thunk 829CC608 (bctr). Player+1796 current state object,\n"
    "# Player+1804 Processed (+2500 new state id, +2504 previous, +2528 physics mode, +2604 timestep), Player+8 Actor\n"
    "# (+1768 skater index), Player+1344 state time, Player+1880 Skateboard -> +12 SkateboardBody -> +24 parts container ->\n"
    "# +8 parts (96 B each) -> part 6 +76 = +652 deck body. (TU3 listing, 2026-10-30.)\n"
    "tick_hook=82DB6CB0\n"
    "tick_vtable=82328688\n"
    "filter=this +8 * +6E8 0\n"
    "deck=this +758 * +C * +18 * +8 * +28C *\n"
    "phys=this +704 * +0\n"
    "watch=prev_phys u32 this +70C * +9C8\n"
    "watch=state_vt hex this +704 *\n"
    "watch=state_time f32 this +540\n"
    "watch=dt f32 this +70C * +A2C\n"
    "watch=phys_mode hex this +70C * +9E0\n"
    "watch=actor_index u32 this +8 * +6E8\n"
    "# The selector's animated-board test 82BDC6C8 (Skeleton = Player+1884): mode Skeleton+16420 (2 = animated), else\n"
    "# |Z.y| of the animation board (lane 1 of the vector at Skeleton+12656 = +12660) > MaxDeckZAxisYForAnimatedDeck.\n"
    "watch=skel_mode u32 this +75C * +4024\n"
    "watch=skel_board_zy f32 this +75C * +3174\n"
    "# Processed flag words (Processed = Player+1804): 2468 (bit 20 = AnimOut stance byte, board flipped), 2472, 2476.\n"
    "watch=proc_2468 hex this +70C * +9A4\n"
    "watch=proc_2472 hex this +70C * +9A8\n"
    "watch=proc_2476 hex this +70C * +9AC\n"
    "# The skater animation service's transition-node pool (Actor+1804 = service+14960, Actor::UpdatePhase2 82593128;\n"
    "# SkaterAnim 82B97F50 sizes it 4 nodes / 3 blends): live nodes service+14172, live blends service+14428.\n"
    "watch=anim_nodes u32 this +8 * +70C * -314\n"
    "watch=anim_blends u32 this +8 * +70C * -214\n"
    "# The animated board target (UpdateAnimatedSkateboard 82BDDA38 stores it at Processed+0..63, 82BDDB5C): Z column.\n"
    "watch=target_zx f32 this +70C * +20\n"
    "watch=target_zy f32 this +70C * +24\n"
    "watch=target_zz f32 this +70C * +28\n"
    "# ... and its position row (Processed+48..56; during BipedAir the board hook target before the fast blend).\n"
    "watch=target_px f32 this +70C * +30\n"
    "watch=target_py f32 this +70C * +34\n"
    "watch=target_pz f32 this +70C * +38\n"
    "# CharacterGesture's publication (8258FB30 on the MotionGraph interface = *(actor +1800), actor = *(Player+8)): gesture\n"
    "# catalog id +3300, active byte +3304, down byte +3305; the busy-hand counts select_hands 82BAB258 reads (+3160 / +3164).\n"
    "watch=gesture_id u32 this +8 * +708 * +CE4\n"
    "watch=gesture_on u8 this +8 * +708 * +CE8\n"
    "watch=gesture_down u8 this +8 * +708 * +CE9\n"
    "watch=busy_hand0 u32 this +8 * +708 * +C58\n"
    "watch=busy_hand1 u32 this +8 * +708 * +C5C\n"
    "# The 24 physical skater parts the game renders (render pose job 82DB95E8 param+640 <- 82DB6AB4..6AC0: Skeleton\n"
    "# (Player+1884, Player vtable slot 31 82DB1670) +8016, 64 B per part): part i position = Skeleton +8064 +64*i.\n"
    "watch=part00_x f32 this +75C * +1F80\n"
    "watch=part00_y f32 this +75C * +1F84\n"
    "watch=part00_z f32 this +75C * +1F88\n"
    "watch=part01_x f32 this +75C * +1FC0\n"
    "watch=part01_y f32 this +75C * +1FC4\n"
    "watch=part01_z f32 this +75C * +1FC8\n"
    "watch=part02_x f32 this +75C * +2000\n"
    "watch=part02_y f32 this +75C * +2004\n"
    "watch=part02_z f32 this +75C * +2008\n"
    "watch=part03_x f32 this +75C * +2040\n"
    "watch=part03_y f32 this +75C * +2044\n"
    "watch=part03_z f32 this +75C * +2048\n"
    "watch=part04_x f32 this +75C * +2080\n"
    "watch=part04_y f32 this +75C * +2084\n"
    "watch=part04_z f32 this +75C * +2088\n"
    "watch=part05_x f32 this +75C * +20C0\n"
    "watch=part05_y f32 this +75C * +20C4\n"
    "watch=part05_z f32 this +75C * +20C8\n"
    "watch=part06_x f32 this +75C * +2100\n"
    "watch=part06_y f32 this +75C * +2104\n"
    "watch=part06_z f32 this +75C * +2108\n"
    "watch=part07_x f32 this +75C * +2140\n"
    "watch=part07_y f32 this +75C * +2144\n"
    "watch=part07_z f32 this +75C * +2148\n"
    "watch=part08_x f32 this +75C * +2180\n"
    "watch=part08_y f32 this +75C * +2184\n"
    "watch=part08_z f32 this +75C * +2188\n"
    "watch=part09_x f32 this +75C * +21C0\n"
    "watch=part09_y f32 this +75C * +21C4\n"
    "watch=part09_z f32 this +75C * +21C8\n"
    "watch=part10_x f32 this +75C * +2200\n"
    "watch=part10_y f32 this +75C * +2204\n"
    "watch=part10_z f32 this +75C * +2208\n"
    "watch=part11_x f32 this +75C * +2240\n"
    "watch=part11_y f32 this +75C * +2244\n"
    "watch=part11_z f32 this +75C * +2248\n"
    "watch=part12_x f32 this +75C * +2280\n"
    "watch=part12_y f32 this +75C * +2284\n"
    "watch=part12_z f32 this +75C * +2288\n"
    "watch=part13_x f32 this +75C * +22C0\n"
    "watch=part13_y f32 this +75C * +22C4\n"
    "watch=part13_z f32 this +75C * +22C8\n"
    "watch=part14_x f32 this +75C * +2300\n"
    "watch=part14_y f32 this +75C * +2304\n"
    "watch=part14_z f32 this +75C * +2308\n"
    "watch=part15_x f32 this +75C * +2340\n"
    "watch=part15_y f32 this +75C * +2344\n"
    "watch=part15_z f32 this +75C * +2348\n"
    "watch=part16_x f32 this +75C * +2380\n"
    "watch=part16_y f32 this +75C * +2384\n"
    "watch=part16_z f32 this +75C * +2388\n"
    "watch=part17_x f32 this +75C * +23C0\n"
    "watch=part17_y f32 this +75C * +23C4\n"
    "watch=part17_z f32 this +75C * +23C8\n"
    "watch=part18_x f32 this +75C * +2400\n"
    "watch=part18_y f32 this +75C * +2404\n"
    "watch=part18_z f32 this +75C * +2408\n"
    "watch=part19_x f32 this +75C * +2440\n"
    "watch=part19_y f32 this +75C * +2444\n"
    "watch=part19_z f32 this +75C * +2448\n"
    "watch=part20_x f32 this +75C * +2480\n"
    "watch=part20_y f32 this +75C * +2484\n"
    "watch=part20_z f32 this +75C * +2488\n"
    "watch=part21_x f32 this +75C * +24C0\n"
    "watch=part21_y f32 this +75C * +24C4\n"
    "watch=part21_z f32 this +75C * +24C8\n"
    "watch=part22_x f32 this +75C * +2500\n"
    "watch=part22_y f32 this +75C * +2504\n"
    "watch=part22_z f32 this +75C * +2508\n"
    "watch=part23_x f32 this +75C * +2540\n"
    "watch=part23_y f32 this +75C * +2544\n"
    "watch=part23_z f32 this +75C * +2548\n"
    "# The wipeout checks (CheckForAirWipeout 82D90358 -> bad landing 82D90D08; requests = current state object +12):\n"
    "# reason bytes at +20 + r (wo_r0_3 = reasons 0..3, byte 0 first), request values +56 + 4r (wo_v6 = reason 6, speed into\n"
    "# ground), cooldown +192, contact frames +196, request count +200, check mode +208. Their inputs: Processed+400 deck\n"
    "# velocity (SkateboardMotion 80), +592 / +608 COM position / velocity, +2736 landing angle, 2480 / 2484 flags; PhysOut\n"
    "# State (+1800 -> +28) +65 IsWipeout 82DB9100, +78 IsRunout (Fill 82DB6EC0 at 82DB7554..756C).\n"
    "watch=wo_r0_3 hex this +704 * +C * +14\n"
    "watch=wo_r4_7 hex this +704 * +C * +18\n"
    "watch=wo_r8_11 hex this +704 * +C * +1C\n"
    "watch=wo_r16_19 hex this +704 * +C * +24\n"
    "watch=wo_v6 f32 this +704 * +C * +50\n"
    "watch=wo_cool f32 this +704 * +C * +C0\n"
    "watch=wo_cframes u32 this +704 * +C * +C4\n"
    "watch=wo_count u32 this +704 * +C * +C8\n"
    "watch=wo_mode u32 this +704 * +C * +D0\n"
    "watch=p400_x f32 this +70C * +190\n"
    "watch=p400_y f32 this +70C * +194\n"
    "watch=p400_z f32 this +70C * +198\n"
    "watch=com_x f32 this +70C * +250\n"
    "watch=com_y f32 this +70C * +254\n"
    "watch=com_z f32 this +70C * +258\n"
    "watch=com_vx f32 this +70C * +260\n"
    "watch=com_vy f32 this +70C * +264\n"
    "watch=com_vz f32 this +70C * +268\n"
    "watch=landing_angle f32 this +70C * +AB0\n"
    "watch=proc_2480 hex this +70C * +9B0\n"
    "watch=proc_2484 hex this +70C * +9B4\n"
    "watch=is_wipeout u8 this +708 * +1C * +41\n"
    "watch=is_runout u8 this +708 * +1C * +4E\n"
    "# The physical skater (PhysOut +20 PhysOutSkeleton: +64 the physical COM, Skeleton 16144; +416 the root position) and the\n"
    "# board's released bit (SkateboardBody = Player+1880 -> +12, +8384 bit 7: set by LetGoOfSkateboard 82D75440, cleared by\n"
    "# SetStandard 82C03AF8 / TeleportPlayerNow 82DB8998).\n"
    "watch=pcom_x f32 this +708 * +14 * +40\n"
    "watch=pcom_y f32 this +708 * +14 * +44\n"
    "watch=pcom_z f32 this +708 * +14 * +48\n"
    "watch=root_x f32 this +708 * +14 * +1A0\n"
    "watch=root_y f32 this +708 * +14 * +1A4\n"
    "watch=root_z f32 this +708 * +14 * +1A8\n"
    "watch=board_8384 hex this +758 * +C * +20C0\n"
    "pad_hook=8296D3D0\n"
    "# The gesture recogniser's newest right-stick sample (what 82696030 fed the per-stick manager 826962D8 this tick,\n"
    "# after the 0.1 component deadzone, Y negated): GameModule +4 SimController +8 Simulation +184 gesture driver, +4 device\n"
    "# list -> device 0, +36 stick-1 history ring (82699738 push-front: head pointer +16 -> x +0, y +4).\n"
    "context_hook=826D78B0\n"
    "watch=gesture_rx f32 gm +4 * +8 * +B8 * +4 * * +24 * +10 * +0\n"
    "watch=gesture_ry f32 gm +4 * +8 * +B8 * +4 * * +24 * +10 * +4\n"
    "replay=replay.txt\n";

void load_config() {
    const auto path = g_dir / "tu3_trace.ini";
    if (!std::filesystem::exists(path)) std::ofstream(path) << kDefaultIni;
    std::ifstream in(path);
    std::string line;
    while (std::getline(in, line)) {
        if (const auto h = line.find('#'); h != std::string::npos) line.resize(h);
        const auto eq = line.find('=');
        if (eq == std::string::npos) continue;
        std::string key = line.substr(0, eq), value = line.substr(eq + 1);
        while (!key.empty() && key.back() == ' ') key.pop_back();
        while (!value.empty() && (value.back() == ' ' || value.back() == '\r')) value.pop_back();
        while (!value.empty() && value.front() == ' ') value.erase(0, 1);
        try {
            if (key == "tick_hook") g_cfg.tick_hooks.push_back(static_cast<std::uint32_t>(std::stoul(value, nullptr, 16)));
            else if (key == "tick_vtable") g_cfg.tick_hook_filter_vtable = static_cast<std::uint32_t>(std::stoul(value, nullptr, 16));
            else if (key == "filter") {
                const auto sp = value.find_last_of(' ');
                if (sp == std::string::npos) throw std::runtime_error("filter");
                g_cfg.filter = parse_chain(value.substr(0, sp));
                g_cfg.filter_value = static_cast<std::uint32_t>(std::stoul(value.substr(sp + 1)));
            } else if (key == "pad_hook") g_cfg.pad_hook = static_cast<std::uint32_t>(std::stoul(value, nullptr, 16));
            else if (key == "context_hook") g_cfg.context_hook = static_cast<std::uint32_t>(std::stoul(value, nullptr, 16));
            else if (key == "deck") g_cfg.deck = parse_chain(value);
            else if (key == "phys") g_cfg.phys = parse_chain(value);
            else if (key == "replay") g_cfg.replay_script = g_dir / value;
            else if (key == "watch") {
                std::istringstream w(value);
                Watch watch;
                w >> watch.name >> watch.type;
                std::string rest;
                std::getline(w, rest);
                watch.chain = parse_chain(rest);
                if (!watch.chain.valid) log("bad watch chain: " + value);
                else g_cfg.watches.push_back(watch);
            } else log("unknown ini key: " + key);
        } catch (...) { log("bad ini line: " + line); }
    }
    log("config: " + std::to_string(g_cfg.tick_hooks.size()) + " tick hook(s), " + std::to_string(g_cfg.watches.size()) + " watch(es)");
}

// ---- pad: what the game last read for user 0, and the replay ----
struct Pad {
    std::uint16_t buttons = 0;
    std::uint8_t lt = 0, rt = 0;
    std::int16_t lx = 0, ly = 0, rx = 0, ry = 0;
    bool operator==(const Pad&) const = default;
};
XInputGetStateFn g_xinput_original = nullptr;
std::mutex g_pad_mutex;
Pad g_last_pad;             // the last state returned to the game for user 0
std::uint64_t g_pad_reads = 0;
std::vector<Pad> g_replay;   // per tick
std::atomic<bool> g_replay_armed{false};
std::atomic<std::int64_t> g_replay_tick{-1}; // index of the next replayed tick, -1 = off
DWORD g_packet = 1;

DWORD WINAPI hooked_xinput_get_state(DWORD user, XINPUT_STATE* state) {
    DWORD r = g_xinput_original ? g_xinput_original(user, state) : ERROR_DEVICE_NOT_CONNECTED;
    if (user != 0 || !state) return r;
    std::lock_guard lock(g_pad_mutex);
    const auto t = g_replay_tick.load();
    if (t >= 0 && t < static_cast<std::int64_t>(g_replay.size())) {
        const Pad& p = g_replay[static_cast<std::size_t>(t)];
        Pad old{state->Gamepad.wButtons, state->Gamepad.bLeftTrigger, state->Gamepad.bRightTrigger, state->Gamepad.sThumbLX,
                state->Gamepad.sThumbLY, state->Gamepad.sThumbRX, state->Gamepad.sThumbRY};
        state->Gamepad.wButtons = p.buttons;
        state->Gamepad.bLeftTrigger = p.lt;
        state->Gamepad.bRightTrigger = p.rt;
        state->Gamepad.sThumbLX = p.lx;
        state->Gamepad.sThumbLY = p.ly;
        state->Gamepad.sThumbRX = p.rx;
        state->Gamepad.sThumbRY = p.ry;
        if (!(old == p) || r != ERROR_SUCCESS) state->dwPacketNumber = ++g_packet;
        r = ERROR_SUCCESS;
    }
    if (r == ERROR_SUCCESS)
        g_last_pad = Pad{state->Gamepad.wButtons, state->Gamepad.bLeftTrigger, state->Gamepad.bRightTrigger, state->Gamepad.sThumbLX,
                         state->Gamepad.sThumbLY, state->Gamepad.sThumbRX, state->Gamepad.sThumbRY};
    else g_last_pad = Pad{};
    ++g_pad_reads;
    return r;
}

// The proxy's XInputGetState keeps the real function in a function-local static and ends in `jmp rax`:
//   +0x33  48 8B 05 disp32   mov rax,[rip+disp32]   (the slot)
//   +0x3A  48 85 C0 74 12    test rax,rax / je
// Swapping that slot reroutes every caller of the proxy export without patching code.
bool install_xinput_hook() {
    wchar_t exe[MAX_PATH];
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    const auto proxy_path = std::filesystem::path(exe).parent_path() / L"XInput1_4.dll";
    HMODULE proxy = GetModuleHandleW(proxy_path.c_str());
    if (!proxy) proxy = LoadLibraryW(proxy_path.c_str());
    if (!proxy) { log("xinput: proxy not loaded"); return false; }
    auto* fn = reinterpret_cast<std::uint8_t*>(GetProcAddress(proxy, "XInputGetState"));
    if (!fn) { log("xinput: no XInputGetState export"); return false; }
    static const std::uint8_t expect[] = {0x48, 0x8B, 0x05};
    static const std::uint8_t expect2[] = {0x48, 0x85, 0xC0, 0x74, 0x12};
    if (std::memcmp(fn + 0x33, expect, 3) != 0 || std::memcmp(fn + 0x3A, expect2, 5) != 0) {
        log("xinput: unexpected proxy code, replay disabled");
        return false;
    }
    std::int32_t disp;
    std::memcpy(&disp, fn + 0x36, 4);
    auto** slot = reinterpret_cast<XInputGetStateFn*>(fn + 0x3A + disp);
    XINPUT_STATE dummy{};
    reinterpret_cast<XInputGetStateFn>(fn)(0, &dummy); // runs the static's initialisation if nobody has yet
    if (!*slot) { log("xinput: slot empty after init"); return false; }
    g_xinput_original = *slot;
    *slot = &hooked_xinput_get_state;
    log("xinput: hooked the proxy slot");
    return true;
}

bool load_replay(const std::filesystem::path& path) {
    std::ifstream in(path);
    if (!in) { log("replay: cannot read " + path.string()); return false; }
    std::vector<Pad> pads;
    std::optional<std::uint64_t> end;
    std::string line;
    while (std::getline(in, line)) {
        if (const auto h = line.find('#'); h != std::string::npos) line.resize(h);
        std::istringstream row(line);
        std::uint64_t tick;
        std::string cmd;
        if (!(row >> tick >> cmd)) continue;
        if (cmd == "end") { end = tick; continue; }
        if (cmd != "pad") { log("replay: only 'pad' and 'end' lines are supported, skipped: " + line); continue; }
        std::string buttons;
        long lt, rt, lx, ly, rx, ry;
        std::uint64_t count = 1;
        if (!(row >> buttons >> lt >> rt >> lx >> ly >> rx >> ry)) { log("replay: bad line " + line); continue; }
        row >> count;
        if (tick + count > 1000000) continue;
        if (pads.size() < tick + count) pads.resize(static_cast<std::size_t>(tick + count));
        const Pad p{static_cast<std::uint16_t>(std::stoul(buttons, nullptr, 16)), static_cast<std::uint8_t>(lt), static_cast<std::uint8_t>(rt),
                    static_cast<std::int16_t>(lx), static_cast<std::int16_t>(ly), static_cast<std::int16_t>(rx), static_cast<std::int16_t>(ry)};
        for (std::uint64_t k = 0; k < count; ++k) pads[static_cast<std::size_t>(tick + k)] = p;
    }
    if (end) pads.resize(static_cast<std::size_t>(*end));
    std::lock_guard lock(g_pad_mutex);
    g_replay = std::move(pads);
    log("replay: " + std::to_string(g_replay.size()) + " ticks from " + path.string());
    return !g_replay.empty();
}

std::string pad_floats_column(); // the pad sampler's last 24 floats for user 0 (defined with the hook below)

// Physical state vtable -> id: each vtable's slot +28 (GetId) is `li r3,N; blr` (all 26 read from the TU3 image). The
// `phys` chain points at the current state object's vtable (Player+1796 -> +0); Processed+2500 is only set on the tick a
// state is entered.
std::uint32_t state_id(std::uint32_t vtable) {
    static const std::pair<std::uint32_t, std::uint32_t> kIds[] = {
        {0x82327244u, 100}, {0x823285B4u, 101}, {0x82327330u, 102}, {0x823271A8u, 103}, {0x82327398u, 104}, {0x82328650u, 105},
        {0x823271DCu, 200}, {0x82327210u, 201}, {0x82327174u, 202}, {0x82327278u, 300}, {0x82328380u, 400}, {0x823283D0u, 401},
        {0x82328420u, 402}, {0x82328470u, 403}, {0x823284C0u, 404}, {0x82328330u, 405}, {0x82327140u, 500}, {0x8232710Cu, 501},
        {0x82327364u, 502}, {0x82327468u, 503}, {0x823273CCu, 600}, {0x82327400u, 601}, {0x82327434u, 602}, {0x823285E8u, 700},
        {0x8232861Cu, 701}, {0x823272FCu, 702}};
    for (const auto& [vt, id] : kIds) if (vt == vtable) return id;
    return 0;
}

// ---- recording ----
struct Recorder {
    std::ofstream trace, script;
    std::uint64_t count = 0, start_ms = 0;
    std::string base;
} g_rec;
std::mutex g_rec_mutex;
std::atomic<int> g_marker{0};
std::atomic<bool> g_new_pair{false};

void open_pair() {
    if (g_rec.script.is_open()) g_rec.script << g_rec.count << " end\n";
    g_rec.trace.close();
    g_rec.script.close();
    std::time_t t = std::time(nullptr);
    char stamp[32];
    std::strftime(stamp, sizeof stamp, "%Y%m%d-%H%M%S", std::localtime(&t));
    std::filesystem::create_directories(g_dir / "recordings");
    g_rec.base = (g_dir / "recordings" / (std::string("tu3-") + stamp)).string();
    g_rec.trace.open(g_rec.base + ".trace.tsv");
    g_rec.script.open(g_rec.base + ".script.txt");
    g_rec.count = 0;
    g_rec.start_ms = GetTickCount64();
    g_rec.script << "# Skate 3 TU3 (ReXGlue recomp) pad recording " << stamp
                 << ": the pad the game last read before each tick hook call. Replay in the port with --script-input (different world / start).\n";
    g_rec.trace << "tick\tbuttons\tlt\trt\tlx\tly\trx\try\tphys\tphase\ttrick_active\tstate\ttree\taction\ttrick\tx\ty\tz\tvx\tvy\tvz\tspeed\tpitch_deg\troll_deg\tyaw_deg"
                   "\tthis\tpad_reads\treplay_tick\tms";
    for (const auto& w : g_cfg.watches) g_rec.trace << '\t' << w.name;
    if (g_cfg.pad_hook) g_rec.trace << "\tpad_polls\tpad_floats";
    g_rec.trace << '\n';
    log("recording " + g_rec.base);
}

std::string watch_value(const Watch& w, std::uint32_t self) {
    const auto a = resolve(w.chain, self);
    if (!a) return "-";
    const std::uint32_t n = w.type == "u8" ? 1u : w.type == "u16" ? 2u : 4u;
    if (!guest_ok(*a, n)) return "-";
    char b[32];
    if (w.type == "f32") std::snprintf(b, sizeof b, "%.6g", bef(*a));
    else if (w.type == "s32") std::snprintf(b, sizeof b, "%d", static_cast<std::int32_t>(be32(*a)));
    else if (w.type == "u16") std::snprintf(b, sizeof b, "%u", be16(*a));
    else if (w.type == "u8") std::snprintf(b, sizeof b, "%u", *host(*a));
    else if (w.type == "hex") std::snprintf(b, sizeof b, "%08X", be32(*a));
    else std::snprintf(b, sizeof b, "%u", be32(*a));
    return b;
}

void on_tick(std::uint32_t self) {
    std::lock_guard lock(g_rec_mutex);
    if (g_new_pair.exchange(false) || !g_rec.trace.is_open()) open_pair();
    Pad pad;
    std::uint64_t reads;
    std::int64_t replay_tick;
    {
        std::lock_guard pl(g_pad_mutex);
        pad = g_last_pad;
        reads = g_pad_reads;
        replay_tick = g_replay_tick.load();
        // The replay advances per tick: the next pad read serves the next scripted tick.
        if (g_replay_armed.exchange(false)) { g_replay_tick = 0; replay_tick = -1; g_rec.script << "# tick " << g_rec.count << ": replay starts\n"; }
        else if (replay_tick >= 0) {
            if (replay_tick + 1 >= static_cast<std::int64_t>(g_replay.size())) { g_replay_tick = -1; g_rec.script << "# tick " << g_rec.count << ": replay ended\n"; }
            else g_replay_tick = replay_tick + 1;
        }
    }
    if (g_marker.exchange(0)) g_rec.script << "# tick " << g_rec.count << ": marker (F7)\n";
    const auto t = g_rec.count++;
    if (pad.buttons || pad.lt || pad.rt || pad.lx || pad.ly || pad.rx || pad.ry)
        g_rec.script << t << " pad " << std::hex << pad.buttons << std::dec << ' ' << int(pad.lt) << ' ' << int(pad.rt) << ' ' << pad.lx << ' ' << pad.ly
                     << ' ' << pad.rx << ' ' << pad.ry << '\n';
    std::string phys = "-";
    if (const auto a = resolve(g_cfg.phys, self); a && guest_ok(*a)) phys = std::to_string(state_id(be32(*a)));
    char deck[256] = "-\t-\t-\t-\t-\t-\t-\t-\t-\t-";
    if (const auto b = resolve(g_cfg.deck, self); b && guest_ok(*b, 112)) {
        const float x = bef(*b + 16), y = bef(*b + 20), z = bef(*b + 24), vx = bef(*b + 32), vy = bef(*b + 36), vz = bef(*b + 40);
        const auto clamp1 = [](float v) { return v < -1.f ? -1.f : v > 1.f ? 1.f : v; };
        const float pitch = std::asin(clamp1(bef(*b + 100))) * 57.29578f, roll = std::asin(clamp1(bef(*b + 68))) * 57.29578f;
        const float yaw = std::atan2(bef(*b + 96), bef(*b + 104)) * 57.29578f;
        std::snprintf(deck, sizeof deck, "%g\t%g\t%g\t%g\t%g\t%g\t%g\t%g\t%g\t%g", x, y, z, vx, vy, vz, std::hypot(vx, vz), pitch, roll, yaw);
    }
    g_rec.trace << t << '\t' << std::hex << pad.buttons << std::dec << '\t' << int(pad.lt) << '\t' << int(pad.rt) << '\t' << pad.lx << '\t' << pad.ly << '\t'
                << pad.rx << '\t' << pad.ry << '\t' << phys << "\t-\t-\t-\t-\t-\t-\t" << deck << '\t' << hex32(self) << '\t' << reads << '\t' << replay_tick
                << '\t' << (GetTickCount64() - g_rec.start_ms);
    for (const auto& w : g_cfg.watches) g_rec.trace << '\t' << watch_value(w, self);
    if (g_cfg.pad_hook) g_rec.trace << '\t' << pad_floats_column();
    g_rec.trace << '\n';
    if (t % 60 == 0) { g_rec.trace.flush(); g_rec.script.flush(); }
}

// ---- tick hooks: one thunk per slot, swapped into the function table ----
constexpr int kMaxHooks = 8;
PPCFunc g_original[kMaxHooks]{};
std::atomic<std::uint64_t> g_hook_calls[kMaxHooks]{};

// The recording runs on the game's thread: a fault in it (a bad read) must not take the game down. Built with /EHa so the
// unwinding releases on_tick's locks; after 3 faults recording stops.
// Distinct objects seen by the tick hook (vtable-matched), with their filter value, for the log.
std::mutex g_seen_mutex;
std::vector<std::pair<std::uint32_t, std::uint32_t>> g_seen;
std::uint64_t g_filtered_out = 0;

// After the original call: is this the local Player, and record it.
void process_tick(std::uint32_t self) {
    if (g_cfg.tick_hook_filter_vtable && (!guest_ok(self) || be32(self) != g_cfg.tick_hook_filter_vtable)) return;
    std::uint32_t fv = 0xFFFFFFFFu;
    if (g_cfg.filter.valid) if (const auto a = resolve(g_cfg.filter, self); a && guest_ok(*a)) fv = be32(*a);
    {
        std::lock_guard lock(g_seen_mutex);
        bool known = false;
        for (auto& s : g_seen) if (s.first == self) { s.second = fv; known = true; }
        if (!known && g_seen.size() < 64) g_seen.emplace_back(self, fv);
        if (g_cfg.filter.valid && fv != g_cfg.filter_value) { ++g_filtered_out; return; }
    }
    on_tick(self);
}

std::atomic<int> g_tick_faults{0};
void note_tick_fault() {
    if (++g_tick_faults >= 3) log("recording stopped after 3 faults");
    else log("fault while recording a tick (ignored)");
}
void guarded_tick(std::uint32_t self) {
    if (g_tick_faults.load() >= 3) return;
    __try {
        process_tick(self);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        note_tick_fault();
    }
}

// The mod's own cost on the game thread (QueryPerformanceCounter ticks), reported every 10 s.
std::atomic<std::uint64_t> g_cost_total{0}, g_cost_max{0}, g_cost_calls{0};

template <int I>
void tick_thunk(void* ctx, std::uint8_t* base) {
    const auto self = static_cast<std::uint32_t>(*static_cast<std::uint64_t*>(ctx)); // PPCContext.r3 (offset 0)
    g_original[I](ctx, base);
    ++g_hook_calls[I];
    LARGE_INTEGER t0, t1;
    QueryPerformanceCounter(&t0);
    guarded_tick(self);
    QueryPerformanceCounter(&t1);
    const auto c = static_cast<std::uint64_t>(t1.QuadPart - t0.QuadPart);
    g_cost_total += c;
    ++g_cost_calls;
    for (auto m = g_cost_max.load(); c > m && !g_cost_max.compare_exchange_weak(m, c);) {}
}

// ---- pad sampler hook (cXenonPadDevice::SampleButtons): the 24 floats the game made of user 0's pad ----
// PPCContext layout, read from skate3.exe's code for 82D33168 / 82D33178 (host 0x143767960..): `lis r11` -> [rcx+58h],
// `mflr r12` -> [rcx+60h] <- [rcx+100h] (LR), `lis r5` -> [rdi+28h], `lis r4` -> [rdi+20h], r1 read from [rdi+10h], r3 at +0.
// (A runtime probe that called `mr r3,r4` with every slot filled, r1 and LR included, crashed the game: never do that.)
constexpr std::size_t g_r4_offset = 0x20;
PPCFunc g_pad_original = nullptr;
std::mutex g_floats_mutex;
float g_pad_floats[24]{};
std::atomic<std::uint64_t> g_pad_polls{0};
void copy_pad_floats(std::uint32_t device, std::uint32_t out) {
    if (!guest_ok(device + 8) || be32(device + 8) != 0 || !guest_ok(out, 96)) return;
    std::lock_guard lock(g_floats_mutex);
    for (int i = 0; i < 24; ++i) g_pad_floats[i] = bef(out + 4u * static_cast<std::uint32_t>(i));
    ++g_pad_polls;
}
void pad_thunk(void* ctx, std::uint8_t* base) {
    auto* c = static_cast<std::uint8_t*>(ctx);
    const auto device = static_cast<std::uint32_t>(*reinterpret_cast<std::uint64_t*>(c));
    const auto out = static_cast<std::uint32_t>(*reinterpret_cast<std::uint64_t*>(c + g_r4_offset));
    g_pad_original(ctx, base);
    if (g_tick_faults.load() >= 3) return;
    __try {
        copy_pad_floats(device, out);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        note_tick_fault();
    }
}
std::string pad_floats_column() {
    std::lock_guard lock(g_floats_mutex);
    std::string s = std::to_string(g_pad_polls.load()) + '\t';
    char b[24];
    for (int i = 0; i < 24; ++i) { std::snprintf(b, sizeof b, i ? ",%.4g" : "%.4g", g_pad_floats[i]); s += b; }
    return s;
}
template <int... I>
constexpr std::array<PPCFunc, sizeof...(I)> make_thunks(std::integer_sequence<int, I...>) { return {&tick_thunk<I>...}; }
constexpr auto kThunks = make_thunks(std::make_integer_sequence<int, kMaxHooks>{});

bool self_test() {
    // The table entry of a known `li r3,202; blr` must be a host function inside skate3.exe that writes 202 to PPCContext+0.
    PPCFunc f = *table_slot(kGetIdGrindTrick);
    HMODULE exe = GetModuleHandleW(nullptr);
    const auto lo = reinterpret_cast<std::uintptr_t>(exe);
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(reinterpret_cast<const std::uint8_t*>(exe) + reinterpret_cast<const IMAGE_DOS_HEADER*>(exe)->e_lfanew);
    const auto hi = lo + nt->OptionalHeader.SizeOfImage;
    const auto fa = reinterpret_cast<std::uintptr_t>(f);
    if (!f || fa < lo || fa >= hi) { log("self test: table entry for 82D33160 not in skate3.exe"); return false; }
    alignas(16) static std::uint8_t ctx[0x1000];
    std::memset(ctx, 0, sizeof ctx);
    f(ctx, g_base);
    const auto r3 = *reinterpret_cast<std::uint64_t*>(ctx);
    if (r3 != 202) { log("self test: GetId wrote " + std::to_string(r3) + " to PPCContext+0, expected 202"); return false; }
    log("self test passed (function table + PPCContext.r3)");
    return true;
}

// Startup diagnostics: where the table points for the hook targets and the input path, and the guest code there.
void log_function(std::uint32_t guest, const char* what) {
    const PPCFunc f = *table_slot(guest);
    std::string s = std::string(what) + " " + hex32(guest) + ": guest " + (guest_ok(guest) ? hex32(be32(guest)) : std::string("?")) + ", host ";
    char b[32];
    std::snprintf(b, sizeof b, "%p", reinterpret_cast<void*>(f));
    s += b;
    if (f) {
        HMODULE m = nullptr;
        wchar_t name[MAX_PATH] = L"?";
        if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCWSTR>(f), &m))
            GetModuleFileNameW(m, name, MAX_PATH);
        s += " (" + std::filesystem::path(name).filename().string() + "+" + hex32(static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(f) - reinterpret_cast<std::uintptr_t>(m))) + ") bytes";
        const auto* p = reinterpret_cast<const std::uint8_t*>(f);
        for (int i = 0; i < 48; ++i) { std::snprintf(b, sizeof b, " %02X", p[i]); s += b; }
    }
    log(s);
}

PPCFunc g_context_original = nullptr;
void context_thunk(void* ctx, std::uint8_t* base) {
    g_gm.store(static_cast<std::uint32_t>(*static_cast<std::uint64_t*>(ctx)), std::memory_order_relaxed); // PPCContext.r3
    g_context_original(ctx, base);
}
bool install_context_hook() {
    if (!g_cfg.context_hook) return false;
    PPCFunc* slot = table_slot(g_cfg.context_hook);
    if (!*slot) { log("context hook " + hex32(g_cfg.context_hook) + ": no function"); return false; }
    g_context_original = *slot;
    *slot = &context_thunk;
    log("context hook " + hex32(g_cfg.context_hook) + " installed (chain start \"gm\")");
    return true;
}

bool install_pad_hook() {
    if (!g_cfg.pad_hook) return false;
    PPCFunc* slot = table_slot(g_cfg.pad_hook);
    if (!*slot) { log("pad hook " + hex32(g_cfg.pad_hook) + ": no function"); return false; }
    g_pad_original = *slot;
    *slot = &pad_thunk;
    log("pad hook " + hex32(g_cfg.pad_hook) + " installed");
    return true;
}

bool install_tick_hooks() {
    int n = 0;
    for (const auto guest : g_cfg.tick_hooks) {
        if (n >= kMaxHooks) break;
        if (guest < kCodeBase || guest >= kCodeBase + kCodeSize || (guest & 3)) { log("tick hook out of range: " + hex32(guest)); continue; }
        PPCFunc* slot = table_slot(guest);
        if (!*slot) { log("tick hook " + hex32(guest) + ": no function at this address"); continue; }
        g_original[n] = *slot;
        *slot = kThunks[static_cast<std::size_t>(n)];
        log("tick hook " + hex32(guest) + " installed (slot " + std::to_string(n) + ")");
        ++n;
    }
    return n > 0;
}

bool focused() {
    DWORD pid = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &pid);
    return pid == GetCurrentProcessId();
}

DWORD WINAPI worker(void*) {
    // Wait for the runtime and the populated function table.
    HMODULE rex = nullptr;
    for (int i = 0; i < 6000 && !(rex = GetModuleHandleW(L"rexruntime.dll")); ++i) Sleep(10);
    if (!rex) { log("rexruntime.dll not loaded"); return 0; }
    using InstanceFn = void* (*)();
    using MembaseFn = std::uint8_t* (*)(const void*);
    auto instance = reinterpret_cast<InstanceFn>(GetProcAddress(rex, "?instance@Runtime@rex@@SAPEAV12@XZ"));
    auto membase = reinterpret_cast<MembaseFn>(GetProcAddress(rex, "?virtual_membase@Runtime@rex@@QEBAPEAEXZ"));
    if (!instance || !membase) { log("rexruntime exports not found"); return 0; }
    for (int i = 0; i < 60000; ++i) {
        if (void* rt = instance()) {
            if (std::uint8_t* b = membase(rt)) {
                g_base = b;
                if (guest_committed(kImageEnd + (kGetIdGrindTrick - kCodeBase) * 2u, 8) && *table_slot(kGetIdGrindTrick)) break;
            }
        }
        Sleep(10);
    }
    if (!guest_committed(kImageEnd + (kGetIdGrindTrick - kCodeBase) * 2u, 8) || !*table_slot(kGetIdGrindTrick)) {
        log("guest memory / function table not ready");
        return 0;
    }
    forget_unreadable_granules(); // nothing cached before the runtime finished mapping counts
    char b[64];
    std::snprintf(b, sizeof b, "membase %p", static_cast<void*>(g_base));
    log(b);
    if (!self_test()) return 0;
    log_function(0x82DB6CB0u, "Player slot 16 Post 5-Jobs");
    log_function(0x8296D3D0u, "cXenonPadDevice::SampleButtons");
    log_function(0x82EE22C0u, "XInputGetState wrapper");
    log_function(0x82F9CB14u, "XamInputGetState import thunk");
    install_xinput_hook();
    install_pad_hook();
    install_context_hook();
    if (!install_tick_hooks()) log("no tick hook installed: nothing will be recorded");
    bool f6 = false, f7 = false, f8 = false;
    std::uint64_t last_report = GetTickCount64();
    for (;;) {
        Sleep(5);
        const bool k6 = (GetAsyncKeyState(VK_F6) & 0x8000) != 0, k7 = (GetAsyncKeyState(VK_F7) & 0x8000) != 0, k8 = (GetAsyncKeyState(VK_F8) & 0x8000) != 0;
        if (focused()) {
            if (k6 && !f6) { g_new_pair = true; log("F6: new recording pair"); }
            if (k7 && !f7) { g_marker = 1; log("F7: marker"); }
            if (k8 && !f8 && !g_cfg.replay_script.empty() && load_replay(g_cfg.replay_script)) { g_replay_armed = true; log("F8: replay armed"); }
        }
        f6 = k6; f7 = k7; f8 = k8;
        if (GetTickCount64() - last_report > 10000) {
            last_report = GetTickCount64();
            forget_unreadable_granules();
            std::string s = "hook calls:";
            for (int i = 0; i < kMaxHooks; ++i) if (g_original[i]) s += ' ' + std::to_string(g_hook_calls[i].load());
            s += " | xinput reads " + std::to_string(g_pad_reads) + " | sampler polls (user 0) " + std::to_string(g_pad_polls.load());
            s += " | rows " + std::to_string(g_rec.count) + ", filtered out " + std::to_string(g_filtered_out);
            {
                LARGE_INTEGER f;
                QueryPerformanceFrequency(&f);
                const auto calls = g_cost_calls.exchange(0), total = g_cost_total.exchange(0), max = g_cost_max.exchange(0);
                char cost[96];
                std::snprintf(cost, sizeof cost, " | mod cost per hook call: avg %.1f us, max %.1f us (%llu calls)", calls ? 1e6 * total / calls / f.QuadPart : 0.0,
                              1e6 * max / f.QuadPart, static_cast<unsigned long long>(calls));
                s += cost;
            }
            s += " | players:";
            {
                std::lock_guard lock(g_seen_mutex);
                for (const auto& [obj, fv] : g_seen) s += ' ' + hex32(obj) + "=" + std::to_string(static_cast<std::int32_t>(fv));
            }
            log(s);
        }
    }
}

} // namespace

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(module);
        wchar_t path[MAX_PATH];
        GetModuleFileNameW(module, path, MAX_PATH);
        g_dir = std::filesystem::path(path).parent_path();
        g_log.open(g_dir / "tu3_trace.log", std::ios::app);
        log("========== tu3_trace loaded");
        load_config();
        if (HANDLE h = CreateThread(nullptr, 0, &worker, nullptr, 0, nullptr)) CloseHandle(h);
    } else if (reason == DLL_PROCESS_DETACH) {
        std::lock_guard lock(g_rec_mutex);
        if (g_rec.script.is_open()) g_rec.script << g_rec.count << " end\n";
    }
    return TRUE;
}
