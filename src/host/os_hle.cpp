// SPDX-License-Identifier: GPL-2.0-or-later
// Cruis'n Exotica (USA) HLE OS Layer — Multi-threaded libultra VI/PI/SI/SP/DP/AI/Mesg/Thread/EEPROM/Timer
#include "os_hle.hpp"
#include "audio_out.hpp"
#include "f3dex2.hpp"
#include "gl_renderer.hpp"
#include "recomp.h"
#include "funcs.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <fstream>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

extern "C" recomp_func_t* lookup_recomp_func(uint32_t vram);
extern "C" int ce_rsp_audio_process(uint8_t* rdram, uint32_t dl_phys, uint32_t dl_size);

extern "C" int32_t* section_addresses;
int32_t* section_addresses = nullptr;

extern "C" recomp_func_t* get_function(int32_t vram) {
    return lookup_recomp_func(static_cast<uint32_t>(vram));
}

extern "C" void pause_self(uint8_t* rdram) {
    (void)rdram;
    // Boot thread parks here after launching main game thread (0x80015C50)
    while (ce_hle::g_running.load(std::memory_order_acquire)) {
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
}

extern "C" void seg_overlay_start(uint8_t* rdram, recomp_context* ctx) {
    func_8032C000(rdram, ctx);
}

namespace ce_hle {

std::vector<uint8_t> g_rom_be;
InputState g_input{};
std::atomic<bool> g_running{true};
std::atomic<uint64_t> g_gfx_frames{0};
std::atomic<uint64_t> g_aud_tasks{0};
std::atomic<bool> g_vi_black{false};
std::atomic<bool> g_autotest_fast{false};

static constexpr uint32_t kRdramSize = 0x00800000u;  // 8 MiB
static constexpr uint32_t kCartHandleVram = 0x807F8000u;

static inline uint32_t phys_addr(uint32_t v) { return v & 0x007FFFFFu; }

static inline uint32_t r_u32(const uint8_t* rdram, uint32_t vram) {
    uint32_t p = phys_addr(vram) & ~3u;
    if (p + 4 > kRdramSize) return 0;
    return *reinterpret_cast<const uint32_t*>(rdram + p);
}
static inline void w_u32(uint8_t* rdram, uint32_t vram, uint32_t val) {
    uint32_t p = phys_addr(vram) & ~3u;
    if (p + 4 <= kRdramSize) *reinterpret_cast<uint32_t*>(rdram + p) = val;
}
static inline uint16_t r_u16(const uint8_t* rdram, uint32_t vram) {
    uint32_t p = (phys_addr(vram) ^ 2u) & ~1u;
    if (p + 2 > kRdramSize) return 0;
    return *reinterpret_cast<const uint16_t*>(rdram + p);
}
static inline void w_u16(uint8_t* rdram, uint32_t vram, uint16_t val) {
    uint32_t p = (phys_addr(vram) ^ 2u) & ~1u;
    if (p + 2 <= kRdramSize) *reinterpret_cast<uint16_t*>(rdram + p) = val;
}
static inline uint8_t r_u8(const uint8_t* rdram, uint32_t vram) {
    uint32_t p = phys_addr(vram) ^ 3u;
    if (p >= kRdramSize) return 0;
    return rdram[p];
}
static inline void w_u8(uint8_t* rdram, uint32_t vram, uint8_t val) {
    uint32_t p = phys_addr(vram) ^ 3u;
    if (p < kRdramSize) rdram[p] = val;
}

static void copy_rom_to_rdram(uint8_t* rdram, uint32_t rom_off, uint32_t dst_vram, uint32_t size) {
    uint32_t dst = phys_addr(dst_vram);
    rom_off &= 0x0FFFFFFFu;
    if (rom_off >= g_rom_be.size() || dst >= kRdramSize) return;
    uint32_t n = std::min(size, std::min(static_cast<uint32_t>(g_rom_be.size()) - rom_off, kRdramSize - dst));
    const uint8_t* src = g_rom_be.data() + rom_off;
    for (uint32_t i = 0; i < n; ++i) {
        rdram[(dst + i) ^ 3u] = src[i];
    }
}

// ============================================================================
// Thread-safe libultra OSMesgQueue implementation
// ============================================================================
struct HostQueue {
    std::mutex mtx;
    std::condition_variable cv_not_empty;
    std::condition_variable cv_not_full;
    std::deque<uint32_t> msgs;
    uint32_t capacity = 8;
};

static std::mutex g_qmap_mtx;
static std::unordered_map<uint32_t, std::shared_ptr<HostQueue>> g_queues;

static std::shared_ptr<HostQueue> get_or_create_queue(uint32_t mq_vram, uint32_t cap = 0) {
    std::lock_guard<std::mutex> lk(g_qmap_mtx);
    auto it = g_queues.find(mq_vram);
    if (it != g_queues.end()) {
        if (cap > 0) {
            std::lock_guard<std::mutex> qlk(it->second->mtx);
            it->second->capacity = cap;
        }
        return it->second;
    }
    auto q = std::make_shared<HostQueue>();
    q->capacity = (cap > 0) ? cap : 16;
    g_queues[mq_vram] = q;
    return q;
}

static int mq_send(uint32_t mq_vram, uint32_t msg, bool block, bool force = false) {
    if (mq_vram == 0) return -1;
    auto q = get_or_create_queue(mq_vram);
    std::unique_lock<std::mutex> lk(q->mtx);
    if (!force) {
        if (!block && q->msgs.size() >= q->capacity) {
            return -1;
        }
        while (q->msgs.size() >= q->capacity && g_running.load(std::memory_order_acquire)) {
            q->cv_not_full.wait_for(lk, std::chrono::milliseconds(5));
        }
        if (!g_running.load(std::memory_order_acquire)) return -1;
    }
    q->msgs.push_back(msg);
    q->cv_not_empty.notify_one();
    return 0;
}

static bool mq_has_msg(uint32_t mq_vram, uint32_t msg) {
    if (mq_vram == 0) return false;
    auto q = get_or_create_queue(mq_vram);
    std::lock_guard<std::mutex> lk(q->mtx);
    for (uint32_t m : q->msgs) {
        if (m == msg) return true;
    }
    return false;
}

static int mq_recv(uint32_t mq_vram, uint32_t* out_msg, bool block) {
    if (mq_vram == 0) return -1;
    auto q = get_or_create_queue(mq_vram);
    std::unique_lock<std::mutex> lk(q->mtx);
    if (!block && q->msgs.empty()) {
        return -1;
    }
    while (q->msgs.empty() && g_running.load(std::memory_order_acquire)) {
        q->cv_not_empty.wait_for(lk, std::chrono::milliseconds(5));
    }
    if (q->msgs.empty()) return -1;
    uint32_t m = q->msgs.front();
    q->msgs.pop_front();
    q->cv_not_full.notify_one();
    if (out_msg) *out_msg = m;
    return 0;
}

// ============================================================================
// OS Events (OS_EVENT_SP=4, OS_EVENT_SI=5, OS_EVENT_AI=6, OS_EVENT_VI=7, OS_EVENT_PI=8, OS_EVENT_DP=9)
// ============================================================================
struct EventBinding {
    uint32_t mq = 0;
    uint32_t msg = 0;
};
static std::mutex g_event_mtx;
static EventBinding g_events[32];

static void trigger_event(uint32_t ev) {
    if (ev >= 32) return;
    EventBinding eb;
    {
        std::lock_guard<std::mutex> lk(g_event_mtx);
        eb = g_events[ev];
    }
    if (eb.mq != 0) {
        mq_send(eb.mq, eb.msg, false, true);  // Never drop SP/DP/SI/PI hardware events!
    }
}

// ============================================================================
// VI Retrace 60 Hz Broadcaster
// ============================================================================
static std::mutex g_vi_mtx;
static uint32_t g_vi_mq = 0;
static uint32_t g_vi_msg = 0;
static uint32_t g_vi_retrace_count = 1;
static std::atomic<uint32_t> g_vi_cur_fb{0x80300000u};
static std::atomic<uint32_t> g_vi_next_fb{0x80300000u};
static std::atomic<bool> g_vi_thread_started{false};

static void start_vi_thread() {
    bool expected = false;
    if (!g_vi_thread_started.compare_exchange_strong(expected, true)) return;
    std::thread([]() {
        using namespace std::chrono;
        auto next_tp = steady_clock::now();
        uint64_t ticks = 0;
        while (g_running.load(std::memory_order_acquire)) {
            if (!g_autotest_fast.load(std::memory_order_relaxed)) {
                next_tp += microseconds(16667);  // 60.0 Hz NTSC VI retrace
                auto now = steady_clock::now();
                if (next_tp > now) {
                    std::this_thread::sleep_until(next_tp);
                } else if (duration_cast<milliseconds>(now - next_tp).count() > 100) {
                    next_tp = now;
                }
            } else {
                std::this_thread::sleep_for(std::chrono::microseconds(1200));
            }
            ++ticks;
            g_vi_cur_fb.store(g_vi_next_fb.load(std::memory_order_relaxed), std::memory_order_relaxed);
            uint32_t mq = 0, msg = 0, rc = 1;
            {
                std::lock_guard<std::mutex> lk(g_vi_mtx);
                mq = g_vi_mq;
                msg = g_vi_msg;
                rc = std::max(1u, g_vi_retrace_count);
            }
            if (mq != 0 && (ticks % rc) == 0 && !mq_has_msg(mq, msg)) {
                mq_send(mq, msg, false);
            }
        }
    }).detach();
}

// ============================================================================
// Persistent 4Kbit EEPROM (512 bytes)
// ============================================================================
static std::mutex g_eep_mtx;
static uint8_t g_eeprom[512];
static bool g_eeprom_loaded = false;
static std::string g_eeprom_path = "cruisn_exotica.eep";

void set_eeprom_path(const std::string& path) {
    std::lock_guard<std::mutex> lk(g_eep_mtx);
    g_eeprom_path = path;
}

static void eeprom_ensure_loaded() {
    if (g_eeprom_loaded) return;
    g_eeprom_loaded = true;
    std::memset(g_eeprom, 0xFF, sizeof(g_eeprom));
    std::ifstream f(g_eeprom_path, std::ios::binary);
    if (f) {
        f.read(reinterpret_cast<char*>(g_eeprom), sizeof(g_eeprom));
    }
}

static void eeprom_flush() {
    std::ofstream f(g_eeprom_path, std::ios::binary | std::ios::trunc);
    if (f) {
        f.write(reinterpret_cast<const char*>(g_eeprom), sizeof(g_eeprom));
    }
}

// ============================================================================
// Threads Registry
// ============================================================================
struct HostThreadDesc {
    uint32_t id = 0;
    uint32_t entry = 0;
    uint32_t arg = 0;
    uint32_t sp = 0;
    int32_t  pri = 10;
    bool     started = false;
};
static std::mutex g_thr_mtx;
static std::unordered_map<uint32_t, HostThreadDesc> g_threads;

// ============================================================================
// Timers
// ============================================================================
static const auto g_boot_tp = std::chrono::steady_clock::now();

static uint64_t get_os_time_ticks() {
    auto us = std::chrono::duration_cast<std::chrono::microseconds>(
        std::chrono::steady_clock::now() - g_boot_tp).count();
    // N64 osGetTime runs at 46.875 MHz (46.875 ticks per microsecond)
    return static_cast<uint64_t>(us) * 46875ull / 1000ull;
}

// ============================================================================
// Save-Safe Unlockables & Live N_Audio Playable Album Jukebox Bridge
// ============================================================================
static std::atomic<bool> g_ai_paused{false};
void set_ai_paused(bool paused);
static int g_prev_exotic_override = 0;

static void sync_exotica_unlockables(uint8_t* rdram) {
    // Save-Safe Unlockables (native RAM cheat flags — NEVER modifies EEPROM 0x800BE7E0!)
    w_u8(rdram, 0x8004F0F0u, qol::g_settings.unlock_secret_cars ? 1u : 0u);  // All 28 Vehicles (12 + 16 Secret)
    w_u8(rdram, 0x8004F0F1u, qol::g_settings.unlock_tracks ? 1u : 0u);       // All 12 Exotic Worlds (36 Segments)
    int ex_ov = qol::g_settings.exotic_mode;
    if (ex_ov > 0) {
        w_u8(rdram, 0x8004F0F8u, static_cast<uint8_t>(ex_ov));
    } else if (g_prev_exotic_override > 0) {
        w_u8(rdram, 0x8004F0F8u, 0u);
    }
    g_prev_exotic_override = ex_ov;
}

// Pause gameplay cleanly on the Main Game Thread while ESC menu is open,
// while keeping the N_Audio thread + func_80004540 live for Playable Album Jukebox!
static thread_local uint32_t t_os_thread_entry = 0;
static thread_local bool t_in_pause_menu = false;

static void pause_menu_with_jukebox(uint8_t* rdram, uint32_t caller_sp) {
    struct ReentryGuard {
        ReentryGuard() { t_in_pause_menu = true; }
        ~ReentryGuard() { t_in_pause_menu = false; }
    } guard;
    set_ai_paused(true);
    cw_audio::output().set_paused(true);

    bool jukebox_took_over = false;
    bool audio_unpaused = false;
    uint32_t saved_song = 1u;
    uint32_t saved_stop = 0u;
    uint32_t saved_mute_bgm = 0u;
    uint32_t saved_mute_sfx = 0u;
    uint32_t saved_target_vol = 0x7FFFu;
    int cur_track_idx = -1;
    uint32_t cur_dur_ms = 120000u;
    auto track_start_tp = std::chrono::steady_clock::now();
    auto next_tick = std::chrono::steady_clock::now();

    const uint32_t safe_sp = (caller_sp >= 0x80010000u && caller_sp < 0x807FFF00u)
                             ? ((caller_sp - 0x80u) & ~7u)
                             : 0x80067A00u;

    auto tick_music_mgr = [&]() {
        if (g_aud_tasks.load(std::memory_order_relaxed) == 0) return;
        recomp_context mctx{};
        mctx.r29 = S32(safe_sp);
        func_80004540(rdram, &mctx);
    };

    auto start_track = [&](int idx, bool is_auto_advance) {
        if (g_aud_tasks.load(std::memory_order_relaxed) == 0) return;
        idx = std::clamp(idx, 0, qol::kJukeboxTrackCount - 1);
        uint32_t song_id = static_cast<uint32_t>(idx + 1);
        if (!jukebox_took_over) {
            uint32_t cur = r_u32(rdram, 0x8004DE88u);
            saved_song = (cur >= 1 && cur <= 10) ? cur : 1u;
            saved_stop = r_u32(rdram, 0x8004DE9Cu);
            saved_mute_bgm = r_u32(rdram, 0x80067BA4u);
            saved_mute_sfx = r_u32(rdram, 0x800BE940u);
            saved_target_vol = r_u32(rdram, 0x8004DE8Cu);
            jukebox_took_over = true;
        }
        w_u8(rdram,  0x8007F850u, 0u);          // Ensure audio subsystem active
        w_u32(rdram, 0x800BE940u, 1u);          // Mute SFX while listening to Jukebox
        w_u32(rdram, 0x8004DE9Cu, 0u);          // Clear stop_music flag so func_80004540 loads song
        w_u32(rdram, 0x80067BA4u, 0u);          // Unmute BGM
        if (r_u32(rdram, 0x8004DE8Cu) < 0x4000u) {
            w_u32(rdram, 0x8004DE8Cu, 0x7FFFu); // Ensure full audible music volume
        }
        w_u32(rdram, 0x8004DE90u, 0u);          // Instant cut of old track so new song loads right away
        w_u32(rdram, 0x8004DE88u, 0u);          // Force reload even if re-selecting same track
        w_u32(rdram, 0x8004DE84u, song_id);     // Queue song for func_80004540
        tick_music_mgr();

        cur_track_idx = idx;
        cur_dur_ms = qol::JukeboxState::effective_track_duration_ms(idx);
        track_start_tp = std::chrono::steady_clock::now();
        qol::g_jukebox.playing_idx.store(idx, std::memory_order_relaxed);
        qol::g_jukebox.duration_ms.store(cur_dur_ms, std::memory_order_relaxed);
        qol::g_jukebox.elapsed_ms.store(0u, std::memory_order_relaxed);
        qol::g_jukebox.playing.store(true, std::memory_order_relaxed);
        if (is_auto_advance) {
            qol::g_jukebox.auto_sync_idx.store(idx, std::memory_order_release);
        }
        if (!audio_unpaused) {
            set_ai_paused(false);
            cw_audio::output().set_paused(false);
            audio_unpaused = true;
            next_tick = std::chrono::steady_clock::now();
        }
        std::printf("[Jukebox] %s #%02d: %s (song_id=%u, dur=%us, mode=%s)\n",
                    is_auto_advance ? "Auto-Next" : "Playing",
                    idx + 1, qol::kJukeboxTracks[idx].title, song_id,
                    cur_dur_ms / 1000u,
                    qol::g_jukebox.album_mode.load(std::memory_order_relaxed) ? "ALBUM" : "REPEAT");
        std::fflush(stdout);
    };

    auto stop_track = [&]() {
        if (jukebox_took_over) {
            w_u32(rdram, 0x80067BA4u, 1u);
            w_u32(rdram, 0x8004DE90u, 0u);
            tick_music_mgr();
        }
        qol::g_jukebox.playing.store(false, std::memory_order_relaxed);
        qol::g_jukebox.playing_idx.store(-1, std::memory_order_relaxed);
        qol::g_jukebox.elapsed_ms.store(0u, std::memory_order_relaxed);
        cur_track_idx = -1;
        if (audio_unpaused) {
            set_ai_paused(true);
            cw_audio::output().set_paused(true);
            audio_unpaused = false;
        }
    };

    while (qol::g_menu_open.load(std::memory_order_acquire) && g_running.load(std::memory_order_acquire)) {
        sync_exotica_unlockables(rdram);
        const bool jb_open = qol::g_jukebox.active.load(std::memory_order_acquire);
        if (!jb_open) {
            if (audio_unpaused || qol::g_jukebox.playing.load(std::memory_order_relaxed)) {
                stop_track();
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(8));
            continue;
        }

        int cmd = qol::g_jukebox.pending_cmd.exchange(0, std::memory_order_acq_rel);
        if (cmd == 1) {
            start_track(qol::g_jukebox.pending_track.load(std::memory_order_relaxed), false);
        } else if (cmd == 2) {
            stop_track();
            std::printf("[Jukebox] Stopped.\n");
            std::fflush(stdout);
        }

        if (audio_unpaused && cur_track_idx >= 0) {
            auto now = std::chrono::steady_clock::now();
            uint32_t el_ms = static_cast<uint32_t>(
                std::chrono::duration_cast<std::chrono::milliseconds>(now - track_start_tp).count());
            qol::g_jukebox.elapsed_ms.store(el_ms, std::memory_order_relaxed);

            bool song_ended_early = (el_ms >= 5000u &&
                                     r_u32(rdram, 0x80069CE8u) == 0u &&
                                     r_u32(rdram, 0x8004DE84u) == 0u);
            if (el_ms >= cur_dur_ms || song_ended_early) {
                if (qol::g_jukebox.album_mode.load(std::memory_order_relaxed)) {
                    int next_idx = (cur_track_idx + 1) % qol::kJukeboxTrackCount;
                    start_track(next_idx, true);
                } else if (song_ended_early) {
                    start_track(cur_track_idx, false);
                } else {
                    track_start_tp = now;
                    qol::g_jukebox.elapsed_ms.store(0u, std::memory_order_relaxed);
                }
            }

            if (now >= next_tick) {
                tick_music_mgr();
                next_tick += std::chrono::microseconds(16667);
                if (now - next_tick > std::chrono::milliseconds(60)) {
                    next_tick = now + std::chrono::microseconds(16667);
                }
            } else {
                std::this_thread::sleep_for(std::chrono::milliseconds(2));
            }
        } else {
            std::this_thread::sleep_for(std::chrono::milliseconds(8));
        }
    }

    if (jukebox_took_over && g_running.load(std::memory_order_acquire)) {
        w_u32(rdram, 0x800BE940u, saved_mute_sfx);
        w_u32(rdram, 0x80067BA4u, saved_mute_bgm);
        w_u32(rdram, 0x8004DE9Cu, saved_stop);
        w_u32(rdram, 0x8004DE8Cu, saved_target_vol);
        w_u32(rdram, 0x8004DE90u, 0u);
        w_u32(rdram, 0x8004DE88u, 0u);
        w_u32(rdram, 0x8004DE84u, saved_song);
        qol::g_jukebox.playing.store(false, std::memory_order_relaxed);
        qol::g_jukebox.playing_idx.store(-1, std::memory_order_relaxed);
        qol::g_jukebox.elapsed_ms.store(0u, std::memory_order_relaxed);
    }

    set_ai_paused(false);
    cw_audio::output().set_paused(false);
}

// ============================================================================
// RSP Task Execution (F3DEX2 Graphics + N_Audio)
// ============================================================================
static std::mutex g_sp_mtx;
static std::mutex g_aud_mtx;
static uint32_t g_loaded_task_vram = 0;

static void execute_sp_task(uint8_t* rdram, uint32_t task_vram, uint32_t caller_sp) {
    if (task_vram == 0) return;
    uint32_t type      = r_u32(rdram, task_vram + 0x00u);
    uint32_t data_ptr  = r_u32(rdram, task_vram + 0x30u);
    uint32_t data_size = r_u32(rdram, task_vram + 0x34u);

    if (type == 1u) {  // M_GFXTASK (F3DEX2)
        sync_exotica_unlockables(rdram);
        if ((data_ptr & 0xFF000000u) == 0x80000000u) {
            std::lock_guard<std::mutex> lk(g_sp_mtx);
            // Determine racing state dynamically after DL execution: start with seg=3 (menu) and upgrade if heavy 3D scene
            f3dex2::g_state.execute_dl(rdram, data_ptr, 3u, 0);
            if (glr::g_bridge.frame_has_3d_persp && f3dex2::g_state.tri_count >= 180) {
                glr::g_bridge.working->overlay_seg = 2u;
                glr::g_bridge.working->is_racing = true;
            }
            glr::g_bridge.commit_scene();
            uint64_t fnum = g_gfx_frames.fetch_add(1, std::memory_order_relaxed) + 1;
            if (fnum <= 10 || (fnum % 120) == 0) {
                std::printf("[GFX #%llu] dl=0x%08X sz=%u tris=%u rects=%u racing=%d\n",
                            (unsigned long long)fnum, data_ptr, data_size,
                            f3dex2::g_state.tri_count, f3dex2::g_state.rect_count,
                            glr::g_bridge.working->is_racing ? 1 : 0);
                std::fflush(stdout);
            }
        }
        trigger_event(4u);  // OS_EVENT_SP
        trigger_event(9u);  // OS_EVENT_DP
    } else if (type == 2u) {  // M_AUDTASK (N_Audio)
        uint32_t dl_phys = phys_addr(data_ptr);
        {
            std::lock_guard<std::mutex> lk(g_aud_mtx);
            int rc = ce_rsp_audio_process(rdram, dl_phys, data_size);
            uint64_t anum = g_aud_tasks.fetch_add(1, std::memory_order_relaxed) + 1;
            if (anum <= 5 || (anum % 300) == 0) {
                std::printf("[AUD #%llu] dl=0x%08X sz=%u rc=%d\n",
                            (unsigned long long)anum, data_ptr, data_size, rc);
                std::fflush(stdout);
            }
        }
        trigger_event(4u);  // OS_EVENT_SP
    } else {
        trigger_event(4u);
    }
}

void init_rdram_from_rom(uint8_t* rdram) {
    // Load boot code + data segment: ROM 0x001000..0x05C4F0 -> VRAM 0x80000400..0x8005B8F0
    copy_rom_to_rdram(rdram, 0x001000u, 0x80000400u, 0x05B4F0u);
    // Standard N64 OS boot globals in low RDRAM
    w_u32(rdram, 0x80000300u, 1u);          // osTvType = OS_TV_NTSC
    w_u32(rdram, 0x80000304u, 0u);          // osRomType = cartridge
    w_u32(rdram, 0x80000308u, 0xB0000000u); // osRomBase
    w_u32(rdram, 0x8000030Cu, 0u);          // osResetType = cold
    w_u32(rdram, 0x80000310u, 0x0000003Fu); // osCicId = 6102
    w_u32(rdram, 0x80000314u, 0u);          // osVersion
    w_u32(rdram, 0x80000318u, 0x00800000u); // osMemSize = 8 MiB (Expansion Pak)
    w_u32(rdram, 0x8000031Cu, 0u);          // osAppNMIBuffer
}

void notify_shutdown() {
    g_running.store(false, std::memory_order_release);
    std::lock_guard<std::mutex> lk(g_qmap_mtx);
    for (auto& kv : g_queues) {
        kv.second->cv_not_empty.notify_all();
        kv.second->cv_not_full.notify_all();
    }
}

}  // namespace ce_hle

using namespace ce_hle;

// ============================================================================
// libultra OS HLE Function Implementations (matching exact ROM VRAM addresses)
// ============================================================================
#define HLE_NOOP(addr) \
    extern "C" void func_##addr(uint8_t* rdram, recomp_context* ctx) { (void)rdram; (void)ctx; }
#define HLE_RET0(addr) \
    extern "C" void func_##addr(uint8_t* rdram, recomp_context* ctx) { (void)rdram; ctx->r2 = 0; }

// --- Boot / Init ---
HLE_NOOP(80045918)  // osInitialize
HLE_NOOP(80045BF0)  // __osInitialize_autodetect

// --- Threads ---
extern "C" void func_80043380(uint8_t* rdram, recomp_context* ctx) {
    // osCreateThread(OSThread* t, OSId id, void (*entry)(void*), void* arg, void* sp, OSPri pri)
    uint32_t t_vram = static_cast<uint32_t>(ctx->r4);
    uint32_t id     = static_cast<uint32_t>(ctx->r5);
    uint32_t entry  = static_cast<uint32_t>(ctx->r6);
    uint32_t arg    = static_cast<uint32_t>(ctx->r7);
    uint32_t sp     = r_u32(rdram, static_cast<uint32_t>(ctx->r29) + 0x10u);
    int32_t  pri    = static_cast<int32_t>(r_u32(rdram, static_cast<uint32_t>(ctx->r29) + 0x14u));
    std::printf("[HLE] osCreateThread(t=0x%08X id=%u entry=0x%08X arg=0x%08X sp=0x%08X pri=%d)\n",
                t_vram, id, entry, arg, sp, pri);
    std::fflush(stdout);
    std::lock_guard<std::mutex> lk(g_thr_mtx);
    HostThreadDesc d;
    d.id = id; d.entry = entry; d.arg = arg; d.sp = sp; d.pri = pri; d.started = false;
    g_threads[t_vram] = d;
}

extern "C" void func_80043450(uint8_t* rdram, recomp_context* ctx) {
    // osGetThreadPri
    (void)rdram;
    uint32_t t_vram = static_cast<uint32_t>(ctx->r4);
    std::lock_guard<std::mutex> lk(g_thr_mtx);
    auto it = g_threads.find(t_vram);
    ctx->r2 = (it != g_threads.end()) ? S32(it->second.pri) : 10;
}

extern "C" void func_80043470(uint8_t* rdram, recomp_context* ctx) {
    // osSetThreadPri
    (void)rdram;
    uint32_t t_vram = static_cast<uint32_t>(ctx->r4);
    int32_t  pri    = static_cast<int32_t>(ctx->r5);
    std::lock_guard<std::mutex> lk(g_thr_mtx);
    auto it = g_threads.find(t_vram);
    if (it != g_threads.end()) it->second.pri = pri;
}

extern "C" void func_80043540(uint8_t* rdram, recomp_context* ctx) {
    // osStartThread(OSThread* t)
    uint32_t t_vram = static_cast<uint32_t>(ctx->r4);
    HostThreadDesc d;
    {
        std::lock_guard<std::mutex> lk(g_thr_mtx);
        auto it = g_threads.find(t_vram);
        if (it == g_threads.end() || it->second.started) return;
        it->second.started = true;
        d = it->second;
    }
    recomp_func_t* fn = lookup_recomp_func(d.entry);
    if (!fn) {
        std::fprintf(stderr, "[HLE] osStartThread: unknown entry 0x%08X!\n", d.entry);
        std::fflush(stderr);
        return;
    }
    std::printf("[HLE] osStartThread launching id=%u entry=0x%08X arg=0x%08X sp=0x%08X\n",
                d.id, d.entry, d.arg, d.sp);
    std::fflush(stdout);
    std::thread([rdram, fn, d]() {
        t_os_thread_entry = d.entry;
        recomp_context tctx{};
        tctx.r4  = S32(d.arg);
        tctx.r29 = S32(d.sp);
        fn(rdram, &tctx);
        std::printf("[HLE] Thread id=%u (0x%08X) exited.\n", d.id, d.entry);
        std::fflush(stdout);
    }).detach();
}

extern "C" void func_800436A0(uint8_t* rdram, recomp_context* ctx) {
    (void)rdram; (void)ctx;
    std::this_thread::yield();
}

// --- Time / Timers / VirtualToPhysical / Interrupts ---
extern "C" void func_800436F0(uint8_t* rdram, recomp_context* ctx) {
    // OSTime osGetTime(void) -> ($v0=hi, $v1=lo)
    (void)rdram;
    uint64_t t = get_os_time_ticks();
    ctx->r2 = S32(static_cast<uint32_t>(t >> 32));
    ctx->r3 = S32(static_cast<uint32_t>(t & 0xFFFFFFFFu));
}

extern "C" void func_800479B0(uint8_t* rdram, recomp_context* ctx) {
    // u32 osGetCount(void)
    (void)rdram;
    ctx->r2 = S32(static_cast<uint32_t>(get_os_time_ticks() & 0xFFFFFFFFu));
}

static std::mutex g_timer_mtx;
static std::unordered_map<uint32_t, std::shared_ptr<std::atomic<bool>>> g_timers;

extern "C" void func_80043780(uint8_t* rdram, recomp_context* ctx) {
    // osSetTimer(OSTimer* t, OSTime countdown, OSTime interval, OSMesgQueue* mq, OSMesg msg)
    uint32_t t_vram = static_cast<uint32_t>(ctx->r4);
    uint64_t countdown = (static_cast<uint64_t>(static_cast<uint32_t>(ctx->r6)) << 32) |
                         static_cast<uint32_t>(ctx->r7);
    uint32_t sp = static_cast<uint32_t>(ctx->r29);
    uint64_t interval = (static_cast<uint64_t>(r_u32(rdram, sp + 0x10u)) << 32) |
                        r_u32(rdram, sp + 0x14u);
    uint32_t mq  = r_u32(rdram, sp + 0x18u);
    uint32_t msg = r_u32(rdram, sp + 0x1Cu);

    auto cancel = std::make_shared<std::atomic<bool>>(false);
    {
        std::lock_guard<std::mutex> lk(g_timer_mtx);
        auto it = g_timers.find(t_vram);
        if (it != g_timers.end()) it->second->store(true, std::memory_order_release);
        g_timers[t_vram] = cancel;
    }
    if (mq != 0 && (countdown > 0 || interval > 0)) {
        std::thread([countdown, interval, mq, msg, cancel]() {
            auto sleep_ticks = [&](uint64_t ticks) {
                uint64_t us = std::max<uint64_t>(100, (ticks * 1000ull) / 46875ull);
                auto end_tp = std::chrono::steady_clock::now() + std::chrono::microseconds(us);
                while (g_running.load(std::memory_order_acquire) &&
                       !cancel->load(std::memory_order_acquire)) {
                    auto now = std::chrono::steady_clock::now();
                    if (now >= end_tp) break;
                    auto rem = std::chrono::duration_cast<std::chrono::milliseconds>(end_tp - now);
                    std::this_thread::sleep_for(std::min(rem, std::chrono::milliseconds(5)));
                }
            };
            if (countdown > 0) {
                sleep_ticks(countdown);
                if (g_running.load(std::memory_order_acquire) && !cancel->load(std::memory_order_acquire)) {
                    mq_send(mq, msg, false);
                }
            }
            while (interval > 0 && g_running.load(std::memory_order_acquire) &&
                   !cancel->load(std::memory_order_acquire)) {
                sleep_ticks(interval);
                if (g_running.load(std::memory_order_acquire) && !cancel->load(std::memory_order_acquire)) {
                    mq_send(mq, msg, false);
                }
            }
        }).detach();
    }
    ctx->r2 = 0;
}

extern "C" void func_80043AC0(uint8_t* rdram, recomp_context* ctx) {
    // osStopTimer(OSTimer* t)
    (void)rdram;
    uint32_t t_vram = static_cast<uint32_t>(ctx->r4);
    std::lock_guard<std::mutex> lk(g_timer_mtx);
    auto it = g_timers.find(t_vram);
    if (it != g_timers.end()) {
        it->second->store(true, std::memory_order_release);
        g_timers.erase(it);
    }
    ctx->r2 = 0;
}

extern "C" void func_80043BD0(uint8_t* rdram, recomp_context* ctx) {
    // osVirtualToPhysical
    (void)rdram;
    uint32_t v = static_cast<uint32_t>(ctx->r4);
    ctx->r2 = S32(v & 0x1FFFFFFFu);
}

HLE_RET0(8003B3F0)  // osSetIntMask
HLE_RET0(80046570)  // __osDisableInt
HLE_NOOP(800465E0)  // __osRestoreInt

// --- Message Queues & Events ---
extern "C" void func_80042000(uint8_t* rdram, recomp_context* ctx) {
    // osCreateMesgQueue(OSMesgQueue* mq, OSMesg* msg, s32 count)
    uint32_t mq  = static_cast<uint32_t>(ctx->r4);
    uint32_t buf = static_cast<uint32_t>(ctx->r5);
    uint32_t cnt = static_cast<uint32_t>(ctx->r6);
    if (mq != 0) {
        w_u32(rdram, mq + 0x08u, 0u);
        w_u32(rdram, mq + 0x0Cu, 0u);
        w_u32(rdram, mq + 0x10u, cnt);
        w_u32(rdram, mq + 0x14u, buf);
        get_or_create_queue(mq, cnt > 0 ? cnt : 16);
    }
}

extern "C" void func_80042170(uint8_t* rdram, recomp_context* ctx) {
    // osRecvMesg(OSMesgQueue* mq, OSMesg* msg, s32 flag)
    uint32_t mq      = static_cast<uint32_t>(ctx->r4);
    uint32_t msg_ptr = static_cast<uint32_t>(ctx->r5);
    int32_t  flag    = static_cast<int32_t>(ctx->r6);
    // Pause ONLY the Main Game Thread (0x80015C6C) while ESC menu is open,
    // leaving Scheduler (0x8002FD50) and N_Audio (0x80037908) 100% free to play Jukebox!
    if (!t_in_pause_menu && flag != 0 && t_os_thread_entry == 0x80015C6Cu &&
        g_gfx_frames.load(std::memory_order_relaxed) >= 10 &&
        qol::g_menu_open.load(std::memory_order_acquire) &&
        g_running.load(std::memory_order_acquire)) {
        pause_menu_with_jukebox(rdram, static_cast<uint32_t>(ctx->r29));
    }
    uint32_t m = 0;
    int rc = mq_recv(mq, &m, flag != 0);
    if (rc == 0 && msg_ptr != 0) {
        w_u32(rdram, msg_ptr, m);
    }
    ctx->r2 = S32(rc);
}

extern "C" void func_800422A0(uint8_t* rdram, recomp_context* ctx) {
    // osSendMesg(OSMesgQueue* mq, OSMesg msg, s32 flag)
    (void)rdram;
    uint32_t mq   = static_cast<uint32_t>(ctx->r4);
    uint32_t msg  = static_cast<uint32_t>(ctx->r5);
    int32_t  flag = static_cast<int32_t>(ctx->r6);
    int rc = mq_send(mq, msg, flag != 0);
    ctx->r2 = S32(rc);
}

extern "C" void func_800423D0(uint8_t* rdram, recomp_context* ctx) {
    // osSetEventMesg(OSEvent e, OSMesgQueue* mq, OSMesg m)
    (void)rdram;
    uint32_t ev  = static_cast<uint32_t>(ctx->r4);
    uint32_t mq  = static_cast<uint32_t>(ctx->r5);
    uint32_t msg = static_cast<uint32_t>(ctx->r6);
    if (ev < 32) {
        std::lock_guard<std::mutex> lk(g_event_mtx);
        g_events[ev] = {mq, msg};
    }
}

// --- PI / ROM DMA ---
HLE_NOOP(8003B490)  // osCreatePiManager

extern "C" void func_8003B8B0(uint8_t* rdram, recomp_context* ctx) {
    // OSPiHandle* osCartRomInit(void)
    w_u32(rdram, kCartHandleVram + 0x04u, 0u);  // type = DEVICE_TYPE_CART
    w_u32(rdram, kCartHandleVram + 0x08u, 0xB0000000u);
    ctx->r2 = S32(kCartHandleVram);
}

extern "C" void func_8003B810(uint8_t* rdram, recomp_context* ctx) {
    // s32 osEPiStartDma(OSPiHandle* pihandle, OSIoMesg* mb, s32 direction)
    uint32_t mb_vram = static_cast<uint32_t>(ctx->r5);
    int32_t  dir     = static_cast<int32_t>(ctx->r6);
    uint32_t ret_mq  = r_u32(rdram, mb_vram + 0x04u);
    uint32_t dram    = r_u32(rdram, mb_vram + 0x08u);
    uint32_t dev     = r_u32(rdram, mb_vram + 0x0Cu);
    uint32_t size    = r_u32(rdram, mb_vram + 0x10u);
    if (dir == 0 && size > 0) {
        copy_rom_to_rdram(rdram, dev, dram, size);
    }
    if (ret_mq != 0) mq_send(ret_mq, mb_vram, false);
    ctx->r2 = 0;
}

extern "C" void func_8003BEE0(uint8_t* rdram, recomp_context* ctx) {
    // s32 osPiStartDma(OSIoMesg* mb, s32 pri, s32 dir, u32 devAddr, void* vAddr, u32 nbytes, OSMesgQueue* mq)
    uint32_t mb_vram = static_cast<uint32_t>(ctx->r4);
    int32_t  dir     = static_cast<int32_t>(ctx->r6);
    uint32_t dev     = static_cast<uint32_t>(ctx->r7);
    uint32_t sp      = static_cast<uint32_t>(ctx->r29);
    uint32_t vaddr   = r_u32(rdram, sp + 0x10u);
    uint32_t nbytes  = r_u32(rdram, sp + 0x14u);
    uint32_t mq      = r_u32(rdram, sp + 0x18u);
    if (dir == 0 && nbytes > 0) {
        copy_rom_to_rdram(rdram, dev, vaddr, nbytes);
    }
    if (mq != 0) mq_send(mq, mb_vram, false);
    ctx->r2 = 0;
}

// --- AI (Audio Interface) ---
// Hardware-accurate N64 2-slot AI DMA FIFO pacing:
// Cruis'n Exotica's N_Audio thread (func_80037908 / func_80037C74) queries osAiGetLength()
// every 60 Hz VI retrace and chooses 184 / 368 / 552 stereo samples depending on remaining
// DMA bytes. If osAiGetLength() always returned 0, the game panicked and generated 552
// samples/tick (33,120 Hz into a 22,050 Hz device = 1.50x too fast!).
static std::atomic<uint32_t> g_ai_freq{22050};
static std::mutex g_ai_mtx;
static double g_ai_cur_rem_bytes = 0.0;
static double g_ai_next_rem_bytes = 0.0;
static std::chrono::steady_clock::time_point g_ai_last_tp = std::chrono::steady_clock::now();
static bool g_ai_tp_init = false;

void ce_hle::set_ai_paused(bool paused) {
    std::lock_guard<std::mutex> lk(g_ai_mtx);
    g_ai_paused.store(paused, std::memory_order_release);
    g_ai_last_tp = std::chrono::steady_clock::now();
    g_ai_tp_init = true;
}

static void ai_drain_locked() {
    const auto now = std::chrono::steady_clock::now();
    if (!g_ai_tp_init) {
        g_ai_last_tp = now;
        g_ai_tp_init = true;
        return;
    }
    const double dt = std::chrono::duration<double>(now - g_ai_last_tp).count();
    g_ai_last_tp = now;
    if (dt <= 0.0) return;
    if (g_ai_paused.load(std::memory_order_relaxed)) return;

    const double byte_rate = static_cast<double>(g_ai_freq.load(std::memory_order_relaxed)) * 4.0;
    double drain = dt * byte_rate;
    if (g_ai_cur_rem_bytes > 0.0) {
        if (drain < g_ai_cur_rem_bytes) {
            g_ai_cur_rem_bytes -= drain;
            drain = 0.0;
        } else {
            drain -= g_ai_cur_rem_bytes;
            g_ai_cur_rem_bytes = g_ai_next_rem_bytes;
            g_ai_next_rem_bytes = 0.0;
            if (g_ai_cur_rem_bytes > 0.0) {
                g_ai_cur_rem_bytes = std::max(0.0, g_ai_cur_rem_bytes - drain);
            }
        }
    }
}

extern "C" void func_8003BF90(uint8_t* rdram, recomp_context* ctx) {
    // u32 osAiGetLength(void) — remaining bytes in active AI DMA buffer (8-byte aligned)
    (void)rdram;
    std::lock_guard<std::mutex> lk(g_ai_mtx);
    ai_drain_locked();
    uint32_t rem = static_cast<uint32_t>(std::max(0.0, g_ai_cur_rem_bytes)) & ~7u;
    ctx->r2 = S32(rem);
}

extern "C" void func_8003BFA0(uint8_t* rdram, recomp_context* ctx) {
    // u32 osAiGetStatus(void) — bit 31 = AI_STATUS_FIFO_FULL, bit 30 = AI_STATUS_DMA_BUSY
    (void)rdram;
    std::lock_guard<std::mutex> lk(g_ai_mtx);
    ai_drain_locked();
    uint32_t st = 0;
    if (g_ai_cur_rem_bytes > 0.0) st |= 0x40000000u;
    if (g_ai_cur_rem_bytes > 0.0 && g_ai_next_rem_bytes > 0.0) st |= 0x80000000u;
    ctx->r2 = S32(st);
}

extern "C" void func_80046A60(uint8_t* rdram, recomp_context* ctx) {
    // s32 __osAiDeviceBusy(void)
    (void)rdram;
    std::lock_guard<std::mutex> lk(g_ai_mtx);
    ai_drain_locked();
    ctx->r2 = (g_ai_cur_rem_bytes > 0.0 && g_ai_next_rem_bytes > 0.0) ? 1 : 0;
}

extern "C" void func_8003BFB0(uint8_t* rdram, recomp_context* ctx) {
    // u32 osAiSetFrequency(u32 frequency)
    (void)rdram;
    uint32_t req = static_cast<uint32_t>(ctx->r4);
    if (req < 8000 || req > 48000) req = 22050;
    g_ai_freq.store(req, std::memory_order_relaxed);
    {
        std::lock_guard<std::mutex> lk(g_ai_mtx);
        g_ai_cur_rem_bytes = 0.0;
        g_ai_next_rem_bytes = 0.0;
        g_ai_last_tp = std::chrono::steady_clock::now();
        g_ai_tp_init = true;
    }
    cw_audio::output().open(req);
    std::printf("[HLE] osAiSetFrequency(%u Hz)\n", req);
    std::fflush(stdout);
    ctx->r2 = S32(req);
}

extern "C" void func_8003C0D0(uint8_t* rdram, recomp_context* ctx) {
    // s32 osAiSetNextBuffer(void* bufPtr, u32 size)
    uint32_t buf  = static_cast<uint32_t>(ctx->r4);
    uint32_t size = static_cast<uint32_t>(ctx->r5);
    if (buf != 0 && size >= 4 && size <= 0x20000u) {
        {
            std::lock_guard<std::mutex> lk(g_ai_mtx);
            ai_drain_locked();
            if (g_ai_cur_rem_bytes > 0.0 && g_ai_next_rem_bytes > 0.0) {
                ctx->r2 = S32(-1);
                return;
            }
            if (g_ai_cur_rem_bytes <= 0.0) {
                g_ai_cur_rem_bytes = static_cast<double>(size);
            } else {
                g_ai_next_rem_bytes = static_cast<double>(size);
            }
        }
        cw_audio::output().push_n64_rdram_pcm(rdram, phys_addr(buf), size);
    }
    ctx->r2 = 0;
}

// --- Cache ---
HLE_NOOP(8003FB90)  // osInvalDCache
HLE_NOOP(8003FC40)  // osWritebackDCacheAll
HLE_NOOP(80046A80)  // osInvalICache
HLE_NOOP(80046B00)  // osWritebackDCache

// --- VI (Video Interface) ---
extern "C" void func_80043C90(uint8_t* rdram, recomp_context* ctx) {
    (void)rdram;
    ctx->r2 = S32(g_vi_cur_fb.load(std::memory_order_relaxed));
}
extern "C" void func_80043CD0(uint8_t* rdram, recomp_context* ctx) {
    (void)rdram;
    ctx->r2 = S32(g_vi_next_fb.load(std::memory_order_relaxed));
}
extern "C" void func_80043D10(uint8_t* rdram, recomp_context* ctx) {
    // osCreateViManager
    (void)rdram; (void)ctx;
    start_vi_thread();
}
extern "C" void func_80044050(uint8_t* rdram, recomp_context* ctx) {
    // osViSetEvent(OSMesgQueue* mq, OSMesg msg, u32 retraceCount)
    (void)rdram;
    uint32_t mq  = static_cast<uint32_t>(ctx->r4);
    uint32_t msg = static_cast<uint32_t>(ctx->r5);
    uint32_t rc  = static_cast<uint32_t>(ctx->r6);
    std::printf("[HLE] osViSetEvent(mq=0x%08X msg=0x%08X rc=%u)\n", mq, msg, rc);
    std::fflush(stdout);
    {
        std::lock_guard<std::mutex> lk(g_vi_mtx);
        g_vi_mq = mq;
        g_vi_msg = msg;
        g_vi_retrace_count = std::max(1u, rc);
    }
    start_vi_thread();
}
HLE_NOOP(800440B0)  // osViSetMode
HLE_NOOP(80044100)  // osViSetSpecialFeatures
HLE_NOOP(80044270)  // osViSetYScale
extern "C" void func_800442C0(uint8_t* rdram, recomp_context* ctx) {
    // osViSwapBuffer(void* vaddr)
    (void)rdram;
    g_vi_next_fb.store(static_cast<uint32_t>(ctx->r4), std::memory_order_relaxed);
}
extern "C" void func_80044620(uint8_t* rdram, recomp_context* ctx) {
    // osViBlack(u8 active)
    (void)rdram;
    g_vi_black.store(ctx->r4 != 0, std::memory_order_relaxed);
}
HLE_NOOP(80044680)  // osViSetXScale

// --- SP / DP ---
extern "C" void func_80042480(uint8_t* rdram, recomp_context* ctx) {
    // osDpSetNextBuffer
    (void)rdram;
    trigger_event(9u);  // OS_EVENT_DP
    ctx->r2 = 0;
}
extern "C" void func_80042520(uint8_t* rdram, recomp_context* ctx) {
    // osSpTaskLoad(OSTask* tp)
    (void)rdram;
    g_loaded_task_vram = static_cast<uint32_t>(ctx->r4);
}
extern "C" void func_8004272C(uint8_t* rdram, recomp_context* ctx) {
    // osSpTaskStartGo(OSTask* tp)
    uint32_t tp = static_cast<uint32_t>(ctx->r4);
    if (tp == 0) tp = g_loaded_task_vram;
    execute_sp_task(rdram, tp, static_cast<uint32_t>(ctx->r29));
}
HLE_NOOP(80042760)  // osSpTaskYield
HLE_RET0(80042780)  // osSpTaskYielded (0 = finished, not yielded)
HLE_NOOP(80045840)  // osSpSetStatus / osDpSetStatus

// --- EEPROM (4Kbit = 512 bytes, 64 blocks of 8 bytes) ---
extern "C" void func_8003B210(uint8_t* rdram, recomp_context* ctx) {
    // osEepromProbe(OSMesgQueue* mq) -> 1 (EEPROM_TYPE_4K)
    (void)rdram;
    std::lock_guard<std::mutex> lk(g_eep_mtx);
    eeprom_ensure_loaded();
    ctx->r2 = 1;
}

extern "C" void func_8003AC40(uint8_t* rdram, recomp_context* ctx) {
    // osEepromRead(OSMesgQueue* mq, u8 address, u8* buffer)
    uint32_t addr = static_cast<uint32_t>(ctx->r5) & 0x3Fu;
    uint32_t buf  = static_cast<uint32_t>(ctx->r6);
    std::lock_guard<std::mutex> lk(g_eep_mtx);
    eeprom_ensure_loaded();
    for (uint32_t i = 0; i < 8; ++i) {
        w_u8(rdram, buf + i, g_eeprom[addr * 8u + i]);
    }
    ctx->r2 = 0;
}

extern "C" void func_8003AE60(uint8_t* rdram, recomp_context* ctx) {
    // osEepromWrite(OSMesgQueue* mq, u8 address, u8* buffer)
    uint32_t addr = static_cast<uint32_t>(ctx->r5) & 0x3Fu;
    uint32_t buf  = static_cast<uint32_t>(ctx->r6);
    std::lock_guard<std::mutex> lk(g_eep_mtx);
    eeprom_ensure_loaded();
    for (uint32_t i = 0; i < 8; ++i) {
        g_eeprom[addr * 8u + i] = r_u8(rdram, buf + i);
    }
    eeprom_flush();
    ctx->r2 = 0;
}

extern "C" void func_8003B380(uint8_t* rdram, recomp_context* ctx) {
    // osEepromLongRead(OSMesgQueue* mq, u8 address, u8* buffer, int nbytes)
    uint32_t off  = (static_cast<uint32_t>(ctx->r5) & 0x3Fu) * 8u;
    uint32_t buf  = static_cast<uint32_t>(ctx->r6);
    uint32_t len  = static_cast<uint32_t>(ctx->r7);
    std::lock_guard<std::mutex> lk(g_eep_mtx);
    eeprom_ensure_loaded();
    for (uint32_t i = 0; i < len && (off + i) < sizeof(g_eeprom); ++i) {
        w_u8(rdram, buf + i, g_eeprom[off + i]);
    }
    ctx->r2 = 0;
}

extern "C" void func_8003B290(uint8_t* rdram, recomp_context* ctx) {
    // osEepromLongWrite(OSMesgQueue* mq, u8 address, u8* buffer, int nbytes)
    uint32_t off  = (static_cast<uint32_t>(ctx->r5) & 0x3Fu) * 8u;
    uint32_t buf  = static_cast<uint32_t>(ctx->r6);
    uint32_t len  = static_cast<uint32_t>(ctx->r7);
    std::lock_guard<std::mutex> lk(g_eep_mtx);
    eeprom_ensure_loaded();
    for (uint32_t i = 0; i < len && (off + i) < sizeof(g_eeprom); ++i) {
        g_eeprom[off + i] = r_u8(rdram, buf + i);
    }
    eeprom_flush();
    ctx->r2 = 0;
}

// --- Controllers / SI / Rumble / Controller Pak ---
extern "C" void func_8003FE50(uint8_t* rdram, recomp_context* ctx) {
    // osContInit(OSMesgQueue* mq, u8* bitpattern, OSContStatus* data)
    uint32_t bp_vram   = static_cast<uint32_t>(ctx->r5);
    uint32_t stat_vram = static_cast<uint32_t>(ctx->r6);
    if (bp_vram != 0) w_u8(rdram, bp_vram, 0x01u);  // Controller 1 plugged in
    if (stat_vram != 0) {
        for (uint32_t i = 0; i < 4; ++i) {
            uint32_t base = stat_vram + i * 4u;
            if (i == 0) {
                w_u16(rdram, base + 0u, 0x0005u);  // CONT_ABSOLUTE | CONT_JOYPORT
                w_u8(rdram,  base + 2u, 0x00u);    // status: no pak
                w_u8(rdram,  base + 3u, 0x00u);    // errno = 0
            } else {
                w_u16(rdram, base + 0u, 0x0000u);
                w_u8(rdram,  base + 2u, 0x00u);
                w_u8(rdram,  base + 3u, 0x80u);    // CONT_NO_RESPONSE_ERROR
            }
        }
    }
    ctx->r2 = 0;
}

extern "C" void func_8003FC70(uint8_t* rdram, recomp_context* ctx) {
    // osContStartReadData(OSMesgQueue* mq)
    (void)rdram;
    uint32_t mq = static_cast<uint32_t>(ctx->r4);
    if (mq != 0) mq_send(mq, 0u, false);
    ctx->r2 = 0;
}

extern "C" void func_8003FCF8(uint8_t* rdram, recomp_context* ctx) {
    // osContGetReadData(OSContPad* pad)
    uint32_t pad_vram = static_cast<uint32_t>(ctx->r4);
    if (pad_vram == 0) return;
    uint16_t btns = g_input.buttons.load(std::memory_order_relaxed);
    int8_t   sx   = g_input.stick_x.load(std::memory_order_relaxed);
    int8_t   sy   = g_input.stick_y.load(std::memory_order_relaxed);
    for (uint32_t i = 0; i < 4; ++i) {
        uint32_t base = pad_vram + i * 6u;
        if (i == 0) {
            w_u16(rdram, base + 0u, btns);
            w_u8(rdram,  base + 2u, static_cast<uint8_t>(sx));
            w_u8(rdram,  base + 3u, static_cast<uint8_t>(sy));
            w_u8(rdram,  base + 4u, 0u);  // errno = 0
            w_u8(rdram,  base + 5u, 0u);
        } else {
            w_u16(rdram, base + 0u, 0u);
            w_u8(rdram,  base + 2u, 0u);
            w_u8(rdram,  base + 3u, 0u);
            w_u8(rdram,  base + 4u, 0x80u);
            w_u8(rdram,  base + 5u, 0u);
        }
    }
}

extern "C" void func_8003FFEC(uint8_t* rdram, recomp_context* ctx) {
    // osContGetQuery
    uint32_t stat_vram = static_cast<uint32_t>(ctx->r4);
    if (stat_vram != 0) {
        w_u16(rdram, stat_vram + 0u, 0x0005u);
        w_u8(rdram,  stat_vram + 2u, 0x00u);
        w_u8(rdram,  stat_vram + 3u, 0x00u);
        for (uint32_t i = 1; i < 4; ++i) {
            w_u16(rdram, stat_vram + i * 4u + 0u, 0u);
            w_u8(rdram,  stat_vram + i * 4u + 2u, 0u);
            w_u8(rdram,  stat_vram + i * 4u + 3u, 0x80u);
        }
    }
}

extern "C" void func_80048040(uint8_t* rdram, recomp_context* ctx) {
    // osPfsIsPlug(OSMesgQueue* mq, u8* pattern)
    uint32_t pat = static_cast<uint32_t>(ctx->r5);
    if (pat != 0) w_u8(rdram, pat, 0u);
    ctx->r2 = 0;
}

extern "C" void func_80045124(uint8_t* rdram, recomp_context* ctx) {
    // osMotorInit -> 1 (PFS_ERR_NOPACK)
    (void)rdram;
    ctx->r2 = 1;
}
extern "C" void func_80044FE0(uint8_t* rdram, recomp_context* ctx) { (void)rdram; ctx->r2 = 1; }
extern "C" void func_800453E0(uint8_t* rdram, recomp_context* ctx) { (void)rdram; ctx->r2 = 1; }
extern "C" void func_800455D0(uint8_t* rdram, recomp_context* ctx) { (void)rdram; ctx->r2 = 1; }
extern "C" void func_80048320(uint8_t* rdram, recomp_context* ctx) { (void)rdram; ctx->r2 = 1; }

HLE_RET0(800400A0)
HLE_RET0(800431E0)
HLE_NOOP(800432E4)
HLE_NOOP(80043350)

// --- Low-level COP0 / MMIO / Exception / Auto-Stubs ---
HLE_RET0(80045C10)
HLE_NOOP(8004618C)
HLE_NOOP(8004627C)
HLE_NOOP(800463E4)
HLE_RET0(80047980)
HLE_NOOP(800479A0)
HLE_NOOP(800479C0)
HLE_NOOP(800479D0)
HLE_RET0(800479E0)
HLE_NOOP(800479F0)
HLE_NOOP(80047A00)
HLE_NOOP(80047A10)
HLE_RET0(80047A30)
HLE_RET0(80047A40)
HLE_NOOP(80047A50)
HLE_NOOP(80047A80)
HLE_NOOP(80047B10)
HLE_NOOP(80047B60)
HLE_NOOP(80047D80)
HLE_NOOP(80047DE0)
HLE_NOOP(80047E30)
HLE_NOOP(80049DB0)
HLE_RET0(8004B610)
HLE_NOOP(803441A0)
