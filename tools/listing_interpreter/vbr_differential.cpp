// TU3 VBR decode differential: runs the original TU3 FetchSys/VBR routines
// (82D20298 setup, 82E88FA8 InitPerAnim, 82E89A60 frame output and callees)
// in the guest-memory interpreter on the stock bank bytes, and compares every
// decoded SQT word against the unchanged Rust decoder's export (S3VBRREF01).
// Host stubs: the engine allocator (vtable call) and memset 82EE5E80 only.
// Usage: skate3_vbr_differential TU3_DIR CLOSURE.asm BANK.abin RUST_REF.txt
#include "interpreter.hpp"
#include "skate3/rotation_probe.hpp"
#include <bit>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <sstream>

using namespace skate3::research;
using namespace skate3::research::interp;
namespace {
std::vector<std::uint8_t> file(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) throw std::runtime_error("cannot open " + path);
    return {std::istreambuf_iterator<char>(in), {}};
}
constexpr std::uint32_t image_base = 0x82000000, heap_base = 0x40000000, stack_base = 0x70000000, bank_base = 0x60000000;
constexpr std::uint32_t allocator_stub = 0x50000000;
std::uint32_t heap_top = heap_base;
std::uint32_t allocate(Interpreter& it, std::uint32_t size) {
    heap_top = (heap_top + 127u) & ~127u;
    const auto at = heap_top; heap_top += size;
    for (std::uint32_t k = 0; k < size; ++k) it.mem.put8(at + k, 0);
    return at;
}
std::uint32_t reference_dot4(const listing::V& a, const listing::V& b) { return reference_rotation_candidate().dot4(a, b); }
std::uint32_t rust_dot4(const listing::V& a, const listing::V& b) { // Rust host Dot4 (left to right)
    const auto f = [](std::uint32_t w) { return std::bit_cast<float>(w); };
    float sum = f(a[0]) * f(b[0]); for (unsigned i = 1; i < 4; ++i) sum = sum + f(a[i]) * f(b[i]);
    return std::bit_cast<std::uint32_t>(sum);
}
}
int main(int argc, char** argv) {
    try {
        // Optional "--rust-policy": DIAGNOSTIC host arithmetic of the Rust reference.
        const bool rust_policy = argc == 6 && std::string(argv[5]) == "--rust-policy";
        if (argc != 5 && !rust_policy) { std::cerr << "Usage: skate3_vbr_differential TU3_DIR CLOSURE.asm BANK.abin RUST_REF.txt [--rust-policy]\n"; return 2; }
        Interpreter it(rust_policy ? rust_policy_joint_build_candidate() : reference_joint_build_candidate(), rust_policy ? rust_dot4 : reference_dot4);
        it.load_listing(argv[2]);
        it.mem.map(image_base, file(std::string(argv[1]) + "/tu3-mapped.bin"));
        it.mem.map(heap_base, std::vector<std::uint8_t>(64u << 20));
        it.mem.map(stack_base, std::vector<std::uint8_t>(1u << 20));
        const auto bank = file(argv[3]);
        it.mem.map(bank_base, bank);
        // Engine allocator: [830CFEEC]->+4 -> [+0xC1B4] -> object(+idx*108)+12 -> vtable +8.
        it.stub(allocator_stub, [](Interpreter& x) { x.r[3] = allocate(x, static_cast<std::uint32_t>(x.r[4])); });
        it.stub(0x82EE5E80, [](Interpreter& x) { // memset(dst, value, size)
            const auto dst = static_cast<std::uint32_t>(x.r[3]);
            for (std::uint32_t k = 0; k < static_cast<std::uint32_t>(x.r[5]); ++k) x.mem.put8(dst + k, static_cast<std::uint8_t>(x.r[4]));
        });
        const auto a = allocate(it, 16), b = allocate(it, 0xC1B8), object = allocate(it, 128), vtable = allocate(it, 16);
        it.mem.put32(0x830CFEEC, a); it.mem.put32(a + 4, b); it.mem.put32(b + 0xC1B4, object);
        it.mem.put32(0x83036208, 0); it.mem.put32(object + 12, vtable); it.mem.put32(vtable + 8, allocator_stub);
        const auto reset_stack = [&] { it.r[1] = stack_base + (1u << 20) - 4096; };
        for (std::uint32_t init : {0x82F96D58u, 0x82F96D70u, 0x82F96D90u, 0x82F96DB0u, 0x82F96DC8u, 0x82F96DE0u, 0x82F96DF8u}) { reset_stack(); it.call(init); }
        // FetchSys setup 82D20298: r5 -> u16 max channels; stack arg (caller r1+84) = 1 selects VBR.
        const auto fetch = allocate(it, 64), max_channels = allocate(it, 4);
        it.mem.put16(max_channels, 256);
        reset_stack();
        it.mem.put32(static_cast<std::uint32_t>(it.r[1]) + 84, 1);
        it.r[3] = fetch; it.r[4] = 0; it.r[5] = max_channels; it.r[6] = 0; it.r[7] = 1; it.r[8] = 1; it.r[10] = 0; it.f[1] = 0;
        it.call(0x82D20298);
        const auto decoder = it.mem.u32(fetch + 36);
        std::cout << "TU3 decoder object " << std::hex << decoder << std::dec << " after " << it.executed << " guest instructions\n";
        // Parts and frames from the Rust export.
        std::ifstream ref(argv[4]); std::string line;
        if (!std::getline(ref, line) || line != "S3VBRREF01") throw std::runtime_error("bad Rust reference");
        std::uint64_t words = 0, exact = 0, frames = 0; std::uint32_t part = 0, header_rel = 0, data_rel = 0, channels = 0, frame_count = 0, r22 = 0;
        std::string part_name; double worst = 0;
        std::size_t mismatches_printed = 0;
        while (std::getline(ref, line)) {
            std::istringstream s(line); std::string tag; s >> tag;
            if (tag == "PART") {
                unsigned index{}; s >> part_name >> index >> part >> header_rel >> data_rel >> channels >> frame_count;
                part_name += "#" + std::to_string(index);
                reset_stack();
                it.r[3] = decoder; it.r[4] = bank_base + part + data_rel; it.r[5] = bank_base + part + header_rel; it.r[6] = 0;
                it.call(0x82E88FA8); // InitPerAnim
                r22 = static_cast<std::uint32_t>(it.r[3]);
                continue;
            }
            if (tag != "F") throw std::runtime_error("bad reference line");
            unsigned frame{}; s >> frame;
            // 82D1E0E4..E13C: compressed block start for the frame's 8-frame block.
            const auto context = it.mem.u32(decoder + 9264);
            const auto sizes = it.mem.u32(context + 12);
            std::uint32_t sum = 0;
            for (unsigned k = 0; k < frame / 8; ++k) sum = (sum + it.mem.u16(sizes + 2 * k)) & 0xFFFF;
            const auto block = bank_base + part + data_rel + r22 + sum;
            const auto out = allocate(it, channels * 48 + 64);
            reset_stack();
            it.r[3] = decoder; it.r[4] = block; it.r[5] = frame; it.r[6] = out; it.r[7] = 0;
            it.call(0x82E89A60);
            ++frames;
            for (unsigned c = 0; c < channels; ++c) {
                for (unsigned k = 0; k < 10; ++k) {
                    std::string hex; s >> hex; const auto expected = static_cast<std::uint32_t>(std::stoul(hex, nullptr, 16));
                    const unsigned offset = k < 3 ? k : k < 7 ? 4 + (k - 3) : 8 + (k - 7); // words: S +0, Q +16, T +32 bytes
                    const auto got = it.mem.u32(out + 48 * c + 4 * offset);
                    ++words; exact += got == expected;
                    if (got != expected) {
                        const double e = std::abs(double(std::bit_cast<float>(got)) - double(std::bit_cast<float>(expected)));
                        worst = std::max(worst, e);
                        if (mismatches_printed++ < 12)
                            std::printf("MISMATCH %s frame %u channel %u word %u tu3 %08x rust %08x (%g vs %g)\n", part_name.c_str(), frame, c, k, got,
                                        expected, std::bit_cast<float>(got), std::bit_cast<float>(expected));
                    }
                }
            }
        }
        std::printf("VBR_DIFFERENTIAL frames=%llu words=%llu exact=%llu mismatched=%llu worst_abs=%g guest_instructions=%llu\n",
                    static_cast<unsigned long long>(frames), static_cast<unsigned long long>(words), static_cast<unsigned long long>(exact),
                    static_cast<unsigned long long>(words - exact), worst, static_cast<unsigned long long>(it.executed));
        return words == exact ? 0 : 3;
    } catch (const std::exception& e) { std::cerr << "ERROR " << e.what() << '\n'; return 1; }
}
