// Headless asset-loading tests. Each group returns its number of passed checks
// and throws std::runtime_error with a label on the first failure.
#include <cstdio>
#include <exception>

unsigned run_native_unlock_save_tests();
unsigned run_native_profile_data_save_tests();
unsigned run_native_profile_settings_save_tests();
unsigned run_inflate_tests();
unsigned run_skate_map_tests();
unsigned run_big_tests();
unsigned run_vlt_tests();
unsigned run_xenos_shader_tests();
unsigned run_rx2_tests();
unsigned run_crossbar_tests();
unsigned run_world_frame_tests();
unsigned run_skate1_world_tests();

int main() {
    try {
        unsigned checks = run_inflate_tests();
        checks += run_native_unlock_save_tests();
        checks += run_native_profile_data_save_tests();
        checks += run_native_profile_settings_save_tests();
        checks += run_skate_map_tests();
        checks += run_big_tests();
        checks += run_vlt_tests();
        checks += run_xenos_shader_tests();
        checks += run_rx2_tests();
        checks += run_crossbar_tests();
        checks += run_world_frame_tests();
        checks += run_skate1_world_tests();
        std::printf("PASS %u asset loading checks\n", checks);
        return 0;
    } catch (const std::exception& e) {
        std::fprintf(stderr, "FAIL: %s\n", e.what());
        return 1;
    }
}
