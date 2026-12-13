// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <vector>
#include <cstdint>
#include <fstream>
#include <stdexcept>
#include <string>

// Reset reads RAM_SIZE before it initializes the native stacks.
constexpr uint32_t ram_size_port = 0xf005d000;
constexpr uint32_t native_ram_size = 16u << 20;
using TestRam = std::vector<uint32_t>;

inline TestRam load_native_image(const char *path)
{
    std::ifstream input(path, std::ios::binary);
    char header[8];
    if (!input.read(header, sizeof header) ||
        std::string(header, 8) != std::string("C32N\6\0\0\0", 8)) {
        throw std::runtime_error("expected packed C32N v6 image");
    }
    TestRam ram{};
    unsigned bytes = 0;
    char byte;
    while (input.get(byte)) {
        if (bytes == native_ram_size) {
            throw std::runtime_error("native test image exceeds RAM");
        }
        if (bytes % 4 == 0) ram.push_back(0);
        ram[bytes / 4] |= uint32_t(static_cast<uint8_t>(byte)) << (8 * (bytes % 4));
        ++bytes;
    }
    if (!input.eof() || bytes == 0 || bytes % 2 != 0) {
        throw std::runtime_error("incomplete native test image");
    }
    return ram;
}
