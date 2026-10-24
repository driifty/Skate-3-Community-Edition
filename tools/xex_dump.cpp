// Optional, research-only: use the installed SDK to apply the sidecar XEXP.
// No recompiled game code is linked into skate3_core or skate3_lab.
#if defined(_MSC_VER) && !defined(__clang__)
#include <cmath>
// SDK headers spell the standard NaN predicate as a Clang builtin. This is
// compile compatibility for the image-dump tool, not guest execution math.
#define __builtin_isnan std::isnan
#endif
#include <rex/runtime.h>
#include <rex/system/user_module.h>
#include <rex/system/xex_module.h>
#include <fstream>
#include <iostream>
int main(int argc, char** argv) {
    if (argc != 3) { std::cerr << "Usage: skate3_xex_dump GAME_DIRECTORY OUTPUT.bin\n"; return 2; }
    rex::Runtime runtime(argv[1]);
    rex::RuntimeConfig config; config.tool_mode = true;
    if (runtime.Setup(std::move(config)) != 0 || runtime.LoadXexImage("game:\\default.xex") != 0) return 1;
    auto module = runtime.kernel_state()->GetExecutableModule();
    if (!module || !module->xex_module()) return 1;
    auto* xex = module->xex_module();
    const auto base = xex->base_address(), size = xex->image_size();
    std::ofstream output(argv[2], std::ios::binary);
    output.write(reinterpret_cast<const char*>(runtime.memory()->TranslateVirtual(base)), size);
    std::cout << "IMAGE_DUMP base=" << std::hex << base << " size=" << size << '\n';
    return output ? 0 : 1;
}
