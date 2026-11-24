// SPDX-License-Identifier: GPL-3.0-only
// HOST mod (Graphics Overhaul's custom skies): decodes an .hdr / .exr sky with the game's own reader (assets::load_hdr_image) and
// writes it averaged down to a small grid, for checking the reader against another program's decode of the same file
// (research/modding/SKY_FILES.md). Usage: skate3_sky_dump <sky file> <out.f32> [grid width, default 256]
// The output: "S3SKY", u32 image width, height, grid width, height, then grid width x height x 3 float32 (row 0 = the file's top row).
#include "skate3/assets/host_graphics.hpp"
#include "skate3/io/long_path.hpp"
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

int main(int argc, char** argv) {
    if (argc < 3) {
        std::cerr << "usage: skate3_sky_dump <sky file> <out.f32> [grid width]\n";
        return 2;
    }
    try {
        const auto began = std::chrono::steady_clock::now();
        const skate3::assets::HdrImage image = skate3::assets::load_hdr_image(std::filesystem::path(argv[1]));
        const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - began).count();
        const std::uint32_t wanted = argc > 3 ? static_cast<std::uint32_t>(std::max(1, std::atoi(argv[3]))) : 256u;
        const std::uint32_t block = std::max(1u, image.width / wanted);
        const std::uint32_t gw = image.width / block, gh = image.height / block;
        std::vector<float> grid(std::size_t{gw} * gh * 3, 0.f);
        std::vector<double> sum(std::size_t{gw} * 3);
        double mean = 0.0, peak = 0.0;
        for (std::uint32_t gy = 0; gy < gh; ++gy) {
            std::fill(sum.begin(), sum.end(), 0.0);
            for (std::uint32_t y = gy * block; y < (gy + 1) * block; ++y)
                for (std::uint32_t x = 0; x < gw * block; ++x)
                    for (std::size_t c = 0; c < 3; ++c) {
                        const float v = image.rgb[(std::size_t{y} * image.width + x) * 3 + c];
                        sum[std::size_t{x / block} * 3 + c] += v;
                        if (v > peak) peak = v;
                    }
            const double texels = static_cast<double>(block) * static_cast<double>(block);
            for (std::size_t i = 0; i < sum.size(); ++i) {
                grid[std::size_t{gy} * gw * 3 + i] = static_cast<float>(sum[i] / texels);
                mean += sum[i] / texels;
            }
        }
        mean /= static_cast<double>(grid.size());
        skate3::io::ofstream out(std::filesystem::path(argv[2]), std::ios::binary);
        const std::uint32_t head[4] = {image.width, image.height, gw, gh};
        out.write("S3SKY", 5);
        out.write(reinterpret_cast<const char*>(head), sizeof head);
        out.write(reinterpret_cast<const char*>(grid.data()), static_cast<std::streamsize>(grid.size() * sizeof(float)));
        if (!out) throw std::runtime_error(std::string("cannot write ") + argv[2]);
        std::cout << "SKY_DUMP " << image.width << " x " << image.height << " decoded in " << seconds << " s, grid " << gw << " x " << gh
                  << " (blocks of " << block << "), mean " << mean << ", peak " << peak << '\n';
    } catch (const std::exception& e) {
        std::cerr << "SKY_DUMP failed: " << e.what() << '\n';
        return 1;
    }
    return 0;
}
