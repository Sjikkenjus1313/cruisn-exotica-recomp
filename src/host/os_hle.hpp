// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <atomic>
#include <cstdint>
#include <string>
#include <vector>

namespace ce_hle {

struct InputState {
    std::atomic<uint16_t> buttons{0};
    std::atomic<int8_t>   stick_x{0};
    std::atomic<int8_t>   stick_y{0};
};

extern std::vector<uint8_t> g_rom_be;
extern InputState g_input;
extern std::atomic<bool> g_running;
extern std::atomic<uint64_t> g_gfx_frames;
extern std::atomic<uint64_t> g_aud_tasks;
extern std::atomic<bool> g_vi_black;
extern std::atomic<bool> g_autotest_fast;

// Set path for persistent 4Kbit EEPROM save file (cruisn_exotica.eep)
void set_eeprom_path(const std::string& path);

// Initialize RDRAM with ROM boot segment & overlay
void init_rdram_from_rom(uint8_t* rdram);

// Signal shutdown to unblock all waiting OS threads
void notify_shutdown();

}  // namespace ce_hle
