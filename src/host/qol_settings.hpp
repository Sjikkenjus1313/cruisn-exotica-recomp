// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
// Cruis'n Exotica Recomp — QoL Settings, Exotica 3D Metallic 4K Menu, Live N_Audio Jukebox & Encyclopedia
#include <SDL.h>
#include <algorithm>
#include <atomic>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <functional>
#include <string>

namespace qol {

struct Color4 {
    uint8_t r, g, b, a;
};

struct UiPainter {
    std::function<void(float x, float y, float w, float h, Color4 tl, Color4 tr, Color4 br, Color4 bl)> grad_rect;
    std::function<void(float x, float y, float w, float h, Color4 c)> fill_rect;
    std::function<void(int img_id, float x, float y, float w, float h, uint8_t alpha)> image;
    std::function<void(float x, float y, float px_size, const char* text, Color4 c, bool shadow)> text;
    std::function<float(float px_size, const char* text)> measure_text;
    bool has_live_race = false;
};

enum AspectMode : int {
    ASPECT_16_9 = 0,
    ASPECT_4_3 = 1,
};

enum FpsMode : int {
    FPS_SMOOTH_60 = 0,    // 60 FPS GPU-interpolated motion, authentic N64 gameplay speed & audio
    FPS_ORIGINAL_30 = 1,  // Rock-solid steady original N64 30 FPS
};

enum TexFilterMode : int {
    FILTER_BILINEAR = 0,
    FILTER_NEAREST = 1,
};

enum TexDetailMode : int {
    DETAIL_ARCADE_HD = 0,  // True 4x directional super-resolution + 5-bit de-banding + photo clarity
    DETAIL_CRISP = 1,      // Clean 2x crisp upscaling
    DETAIL_ORIGINAL = 2,   // Authentic 1x N64 texels
};

enum ColorMode : int {
    COLOR_ARCADE_VIVID = 0,
    COLOR_BALANCED = 1,
    COLOR_ORIGINAL_N64 = 2,
};

enum FogMode : int {
    FOG_ARCADE_LIGHT = 0,
    FOG_ORIGINAL_N64 = 1,
    FOG_OFF = 2,
};

struct Settings {
    bool fullscreen = true;  // Start in Fullscreen mode by default
    int aspect_mode = ASPECT_16_9;
    // 1=240p, 2=480p, 3=720p, 4=1080p, 5=Native (Auto up to 4K), 6=1440p (2K), 7=2160p (4K UHD)
    int res_scale = 5;
    bool msaa_4x = true;
    int fps_mode = FPS_SMOOTH_60;
    int tex_filter = FILTER_BILINEAR;
    int tex_detail = DETAIL_ARCADE_HD;
    int color_mode = COLOR_ARCADE_VIVID;
    int fog_mode = FOG_ARCADE_LIGHT;
    bool linear_present = true;
    bool show_fps = false;
    bool dump_textures = false;
    bool hd_textures = true;
    bool unlock_tracks = false;       // Native RAM flag 0x8004F0F1: All 12 Exotic Worlds (36 Track Segments)
    bool unlock_secret_cars = false;  // Native RAM flag 0x8004F0F0: All 28 Vehicles (12 Starter + 16 Secret)
    int  exotic_mode = 0;             // 0=Game Default, 1=Wacky, 2=Insane (0x8004F0F8)

    void apply_arcade_preset() {
        aspect_mode = ASPECT_16_9;
        res_scale = 5;
        msaa_4x = true;
        fps_mode = FPS_SMOOTH_60;
        tex_filter = FILTER_BILINEAR;
        tex_detail = DETAIL_ARCADE_HD;
        color_mode = COLOR_ARCADE_VIVID;
        fog_mode = FOG_ARCADE_LIGHT;
        linear_present = true;
        hd_textures = true;
    }

    void apply_classic_preset() {
        aspect_mode = ASPECT_4_3;
        res_scale = 1;
        msaa_4x = false;
        fps_mode = FPS_ORIGINAL_30;
        tex_filter = FILTER_NEAREST;
        tex_detail = DETAIL_ORIGINAL;
        color_mode = COLOR_ORIGINAL_N64;
        fog_mode = FOG_ORIGINAL_N64;
        linear_present = false;
        hd_textures = false;
    }

    void resolve_render_size(int win_w, int win_h, int& out_w, int& out_h) const {
        const bool wide = (aspect_mode == ASPECT_16_9);
        if (res_scale == 5) {
            int rw = std::max(320, win_w);
            int rh = std::max(240, win_h);
            float target = target_aspect();
            float cur = static_cast<float>(rw) / static_cast<float>(rh);
            if (cur > target) rw = std::max(320, static_cast<int>(rh * target + 0.5f));
            else rh = std::max(240, static_cast<int>(rw / target + 0.5f));
            out_w = std::clamp(rw, 320, 3840);
            out_h = std::clamp(rh, 240, 2160);
            return;
        }
        switch (res_scale) {
            case 1: out_h = 240;  out_w = wide ? 426  : 320;  return;
            case 2: out_h = 480;  out_w = wide ? 854  : 640;  return;
            case 3: out_h = 720;  out_w = wide ? 1280 : 960;  return;
            case 4: out_h = 1080; out_w = wide ? 1920 : 1440; return;
            case 6: out_h = 1440; out_w = wide ? 2560 : 1920; return;
            case 7: out_h = 2160; out_w = wide ? 3840 : 2880; return;
            default: out_h = 720; out_w = wide ? 1280 : 960;  return;
        }
    }

    float target_aspect() const {
        return (aspect_mode == ASPECT_16_9) ? (16.0f / 9.0f) : (4.0f / 3.0f);
    }
};

// ============================================================================
// Authentic N64 N_Audio Soundtrack Table (10 Tracks verified at ROM 0x8004DEA0)
// ============================================================================
struct JukeboxTrack {
    int id;          // 0..9 -> native song_id = id + 1 (1..10)
    const char* title;
    const char* rom_id;
    const char* stages;
    const char* style;
    int duration_sec;
};

static constexpr int kJukeboxTrackCount = 10;
inline constexpr JukeboxTrack kJukeboxTracks[kJukeboxTrackCount] = {
    {0, "Main Theme",       "SONG #01", "Title & Main Menu",       "High-Octane Exotic Arcade Synth", 105},
    {1, "Exotic Setup",     "SONG #02", "Car & Track Select",      "Driving Electronic Garage Groove", 85},
    {2, "Victory Podium",   "SONG #03", "Post-Race & Results",     "Upbeat Championship Celebration",  75},
    {3, "Trophy & Records", "SONG #04", "High Scores / Credits",   "Hall of Fame Synth Fanfare",       80},
    {4, "Exotica",          "SONG #05", "In-Race Radio #1",        "Signature Exotic Tour Anthem",    135},
    {5, "Speed Loop",       "SONG #06", "In-Race Radio #2",        "Turbo High-Tempo Euro Techno",    130},
    {6, "Funky Sea",        "SONG #07", "In-Race Radio #3",        "Atlantis & Coastal Bass Funk",    130},
    {7, "Booty Shaker",     "SONG #08", "In-Race Radio #4",        "90s Club Breakbeat & Synth",      125},
    {8, "Fierce Rave",      "SONG #09", "In-Race Radio #5",        "Adrenaline Acid-Rave Racer",      135},
    {9, "Caribbean",        "SONG #10", "In-Race Radio #6",        "Tropical Steel-Drum Island Jam",  130},
};

struct JukeboxState {
    std::atomic<bool> active{false};
    std::atomic<bool> playing{false};
    std::atomic<bool> album_mode{true};         // true = Playable Album (auto-next), false = Repeat Track
    std::atomic<int> playing_idx{-1};
    std::atomic<int> pending_cmd{0};            // 0=none, 1=play track, 2=stop
    std::atomic<int> pending_track{0};
    std::atomic<uint32_t> elapsed_ms{0};
    std::atomic<uint32_t> duration_ms{135000};
    std::atomic<int> auto_sync_idx{-1};

    static uint32_t effective_track_duration_ms(int idx) {
        if (const char* env = std::getenv("CW_JUKEBOX_TEST_SEC")) {
            int sec = std::atoi(env);
            if (sec >= 1 && sec <= 300) return static_cast<uint32_t>(sec) * 1000u;
        }
        int clamped = std::clamp(idx, 0, kJukeboxTrackCount - 1);
        return static_cast<uint32_t>(kJukeboxTracks[clamped].duration_sec) * 1000u;
    }

    void request_play(int idx) {
        int clamped = std::clamp(idx, 0, kJukeboxTrackCount - 1);
        pending_track.store(clamped, std::memory_order_relaxed);
        pending_cmd.store(1, std::memory_order_release);
    }

    void request_play_album(int start_idx = 0) {
        album_mode.store(true, std::memory_order_relaxed);
        request_play(start_idx);
    }

    void toggle_album_mode() {
        bool cur = album_mode.load(std::memory_order_relaxed);
        album_mode.store(!cur, std::memory_order_relaxed);
    }

    void request_stop() {
        pending_cmd.store(2, std::memory_order_release);
    }
};

inline Settings g_settings{};
inline JukeboxState g_jukebox{};
inline std::atomic<uint32_t> g_settings_gen{1};
inline std::atomic<bool> g_menu_open{false};
inline std::atomic<bool> g_quit_requested{false};

inline const char* kConfigFile = "cruisn_exotica_settings.ini";

inline void save_settings(const Settings& s) {
    std::ofstream f(kConfigFile, std::ios::trunc);
    if (!f) return;
    f << "# Cruis'n Exotica Recomp Settings\n";
    f << "fullscreen=" << (s.fullscreen ? 1 : 0) << "\n";
    f << "aspect_mode=" << s.aspect_mode << "\n";
    f << "res_scale=" << s.res_scale << "\n";
    f << "msaa_4x=" << (s.msaa_4x ? 1 : 0) << "\n";
    f << "fps_mode=" << s.fps_mode << "\n";
    f << "tex_filter=" << s.tex_filter << "\n";
    f << "tex_detail=" << s.tex_detail << "\n";
    f << "color_mode=" << s.color_mode << "\n";
    f << "fog_mode=" << s.fog_mode << "\n";
    f << "linear_present=" << (s.linear_present ? 1 : 0) << "\n";
    f << "show_fps=" << (s.show_fps ? 1 : 0) << "\n";
    f << "dump_textures=" << (s.dump_textures ? 1 : 0) << "\n";
    f << "hd_textures=" << (s.hd_textures ? 1 : 0) << "\n";
    f << "unlock_tracks=" << (s.unlock_tracks ? 1 : 0) << "\n";
    f << "unlock_secret_cars=" << (s.unlock_secret_cars ? 1 : 0) << "\n";
    f << "exotic_mode=" << s.exotic_mode << "\n";
}

inline void load_settings(Settings& s) {
    std::ifstream f(kConfigFile);
    if (!f) return;
    std::string line;
    while (std::getline(f, line)) {
        if (line.empty() || line[0] == '#') continue;
        auto eq = line.find('=');
        if (eq == std::string::npos) continue;
        std::string k = line.substr(0, eq);
        int v = std::atoi(line.substr(eq + 1).c_str());
        if (k == "fullscreen") s.fullscreen = (v != 0);
        else if (k == "aspect_mode") s.aspect_mode = std::clamp(v, 0, 1);
        else if (k == "res_scale") s.res_scale = std::clamp(v, 1, 7);
        else if (k == "msaa_4x") s.msaa_4x = (v != 0);
        else if (k == "fps_mode") s.fps_mode = std::clamp(v, 0, 1);
        else if (k == "tex_filter") s.tex_filter = std::clamp(v, 0, 1);
        else if (k == "tex_detail") s.tex_detail = std::clamp(v, 0, 2);
        else if (k == "color_mode") s.color_mode = std::clamp(v, 0, 2);
        else if (k == "fog_mode") s.fog_mode = std::clamp(v, 0, 2);
        else if (k == "linear_present") s.linear_present = (v != 0);
        else if (k == "show_fps") s.show_fps = (v != 0);
        else if (k == "dump_textures") s.dump_textures = (v != 0);
        else if (k == "hd_textures") s.hd_textures = (v != 0);
        else if (k == "unlock_tracks") s.unlock_tracks = (v != 0);
        else if (k == "unlock_secret_cars") s.unlock_secret_cars = (v != 0);
        else if (k == "exotic_mode") s.exotic_mode = std::clamp(v, 0, 2);
    }
}

inline SDL_Rect compute_present_rect(int win_w, int win_h, const Settings& s) {
    if (win_w <= 0 || win_h <= 0) return SDL_Rect{0, 0, 640, 480};
    const float target = s.target_aspect();
    const float win_aspect = static_cast<float>(win_w) / static_cast<float>(win_h);
    int dst_w = win_w;
    int dst_h = win_h;
    if (win_aspect > target) {
        dst_h = win_h;
        dst_w = static_cast<int>(win_h * target + 0.5f);
    } else {
        dst_w = win_w;
        dst_h = static_cast<int>(win_w / target + 0.5f);
    }
    dst_w = std::clamp(dst_w, 1, win_w);
    dst_h = std::clamp(dst_h, 1, win_h);
    return SDL_Rect{(win_w - dst_w) / 2, (win_h - dst_h) / 2, dst_w, dst_h};
}

// ============================================================================
// Cruis'n Exotica 3D Metallic 4K Menu (Emerald-Teal / Molten-Gold / Sunset)
// ============================================================================
struct MenuState {
    static constexpr int kPageSettings = 0;
    static constexpr int kPageUnlockables = 1;
    static constexpr int kPageJukebox = 2;
    static constexpr int kPageAbout = 3;

    static constexpr int kItemCount = 17;
    static constexpr int kUnlockItemCount = 4;
    static constexpr int kAboutTabCount = 4;

    int page = kPageSettings;
    int selected = 0;
    int unlock_selected = 0;
    mutable int jukebox_selected = 0;  // Start album at Track #01 ("Main Theme")
    int about_tab = 0;
    bool prev_toggle_btn = false;
    uint32_t last_pad_nav_ms = 0;

    static const char* res_scale_label(int r) {
        switch (r) {
            case 1: return "240p (1x N64)";
            case 2: return "480p (2x)";
            case 3: return "720p HD";
            case 4: return "1080p Full HD";
            case 5: return "Native (Auto 4K)";
            case 6: return "1440p (2K QHD)";
            case 7: return "2160p (4K UHD)";
            default: return "720p HD";
        }
    }

    static int cycle_res(int cur, int dir) {
        static constexpr int kOrder[7] = {1, 2, 3, 4, 6, 7, 5};
        int idx = 6;
        for (int i = 0; i < 7; ++i) {
            if (kOrder[i] == cur) { idx = i; break; }
        }
        return kOrder[(idx + dir + 7) % 7];
    }

    void set_page(int new_page) {
        page = std::clamp(new_page, 0, 3);
        g_jukebox.active.store(page == kPageJukebox, std::memory_order_release);
    }

    void close_menu() {
        g_jukebox.active.store(false, std::memory_order_release);
        g_menu_open.store(false, std::memory_order_release);
    }

    void adjust(int dir, Settings& s, SDL_Window* win) {
        if (page == kPageUnlockables) {
            if (unlock_selected == 0) {
                s.unlock_tracks = !s.unlock_tracks;
            } else if (unlock_selected == 1) {
                s.unlock_secret_cars = !s.unlock_secret_cars;
            } else if (unlock_selected == 2) {
                s.exotic_mode = (s.exotic_mode + (dir < 0 ? 2 : 1)) % 3;
            } else if (unlock_selected == 3) {
                set_page(kPageSettings);
                return;
            }
            save_settings(s);
            return;
        }
        if (page == kPageJukebox) {
            jukebox_selected = (jukebox_selected + (dir < 0 ? (kJukeboxTrackCount - 1) : 1)) % kJukeboxTrackCount;
            g_jukebox.request_play(jukebox_selected);
            return;
        }
        if (page == kPageAbout) {
            about_tab = (about_tab + (dir < 0 ? (kAboutTabCount - 1) : 1)) % kAboutTabCount;
            return;
        }

        // Main Settings page
        bool changed = true;
        switch (selected) {
            case 0:
                s.fullscreen = !s.fullscreen;
                if (win) SDL_SetWindowFullscreen(win, s.fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);
                break;
            case 1: s.aspect_mode = (s.aspect_mode + (dir < 0 ? 1 : 1)) % 2; break;
            case 2: s.res_scale = cycle_res(s.res_scale, dir < 0 ? -1 : 1); break;
            case 3: s.msaa_4x = !s.msaa_4x; break;
            case 4: s.fps_mode = (s.fps_mode + 1) % 2; break;
            case 5: s.tex_filter = (s.tex_filter + 1) % 2; break;
            case 6: s.tex_detail = (s.tex_detail + (dir < 0 ? 2 : 1)) % 3; break;
            case 7: s.color_mode = (s.color_mode + (dir < 0 ? 2 : 1)) % 3; break;
            case 8: s.fog_mode = (s.fog_mode + (dir < 0 ? 2 : 1)) % 3; break;
            case 9: s.hd_textures = !s.hd_textures; break;
            case 10: s.dump_textures = !s.dump_textures; break;
            case 11: s.show_fps = !s.show_fps; break;
            case 12: set_page(kPageUnlockables); return;
            case 13: set_page(kPageJukebox); return;
            case 14: set_page(kPageAbout); return;
            case 15:
                if (dir < 0) s.apply_classic_preset();
                else s.apply_arcade_preset();
                break;
            case 16:
                close_menu();
                return;
            default: changed = false; break;
        }
        if (changed) {
            g_settings_gen.fetch_add(1, std::memory_order_relaxed);
            save_settings(s);
        }
    }

    bool handle_key(SDL_Keycode key, SDL_Keymod mod, Settings& s, SDL_Window* win) {
        if (key == SDLK_F11 || (key == SDLK_RETURN && (mod & KMOD_ALT))) {
            s.fullscreen = !s.fullscreen;
            if (win) SDL_SetWindowFullscreen(win, s.fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);
            save_settings(s);
            return true;
        }
        if (key == SDLK_F1 || key == SDLK_ESCAPE) {
            bool open = g_menu_open.load(std::memory_order_acquire);
            if (!open) {
                set_page(kPageSettings);
                g_menu_open.store(true, std::memory_order_release);
            } else if (key == SDLK_ESCAPE && page != kPageSettings) {
                set_page(kPageSettings);
            } else {
                close_menu();
            }
            return true;
        }
        if (!g_menu_open.load(std::memory_order_acquire)) {
            return false;
        }

        if (key == SDLK_TAB) {
            int dir = (mod & KMOD_SHIFT) ? 3 : 1;
            set_page((page + dir) % 4);
            return true;
        }
        if (key == SDLK_PAGEDOWN) { set_page((page + 1) % 4); return true; }
        if (key == SDLK_PAGEUP)   { set_page((page + 3) % 4); return true; }

        if (page == kPageAbout) {
            if (key == SDLK_LEFT || key == SDLK_a) {
                about_tab = (about_tab + kAboutTabCount - 1) % kAboutTabCount;
                return true;
            }
            if (key == SDLK_RIGHT || key == SDLK_d || key == SDLK_SPACE || key == SDLK_RETURN) {
                about_tab = (about_tab + 1) % kAboutTabCount;
                return true;
            }
            if (key == SDLK_1) { about_tab = 0; return true; }
            if (key == SDLK_2) { about_tab = 1; return true; }
            if (key == SDLK_3) { about_tab = 2; return true; }
            if (key == SDLK_4) { about_tab = 3; return true; }
            if (key == SDLK_BACKSPACE) { set_page(kPageSettings); return true; }
            if (key == SDLK_q) { g_quit_requested.store(true, std::memory_order_release); return true; }
            return true;
        }

        if (page == kPageJukebox) {
            if (key == SDLK_UP || key == SDLK_w) {
                jukebox_selected = (jukebox_selected + kJukeboxTrackCount - 1) % kJukeboxTrackCount;
                return true;
            }
            if (key == SDLK_DOWN) {
                jukebox_selected = (jukebox_selected + 1) % kJukeboxTrackCount;
                return true;
            }
            if (key == SDLK_LEFT || key == SDLK_a) { adjust(-1, s, win); return true; }
            if (key == SDLK_RIGHT || key == SDLK_d) { adjust(+1, s, win); return true; }
            if (key == SDLK_RETURN || key == SDLK_SPACE) {
                g_jukebox.request_play(jukebox_selected);
                return true;
            }
            if (key == SDLK_p) {
                jukebox_selected = 0;
                g_jukebox.request_play_album(0);
                return true;
            }
            if (key == SDLK_m || key == SDLK_r) {
                g_jukebox.toggle_album_mode();
                return true;
            }
            if (key == SDLK_s || key == SDLK_x) { g_jukebox.request_stop(); return true; }
            if (key == SDLK_BACKSPACE) { set_page(kPageSettings); return true; }
            if (key == SDLK_q) { g_quit_requested.store(true, std::memory_order_release); return true; }
            return true;
        }

        const int count = (page == kPageUnlockables) ? kUnlockItemCount : kItemCount;
        int& cur = (page == kPageUnlockables) ? unlock_selected : selected;
        if (key == SDLK_UP || key == SDLK_w) { cur = (cur + count - 1) % count; return true; }
        if (key == SDLK_DOWN || key == SDLK_s) { cur = (cur + 1) % count; return true; }
        if (key == SDLK_LEFT || key == SDLK_a) { adjust(-1, s, win); return true; }
        if (key == SDLK_RIGHT || key == SDLK_d) { adjust(+1, s, win); return true; }
        if (key == SDLK_BACKSPACE && page != kPageSettings) { set_page(kPageSettings); return true; }
        if (key == SDLK_RETURN || key == SDLK_SPACE) {
            if (page == kPageUnlockables) {
                if (unlock_selected == 3) set_page(kPageSettings);
                else adjust(+1, s, win);
            } else if (selected == 16) {
                close_menu();
            } else if (selected == 12 || selected == 13 || selected == 14) {
                adjust(0, s, win);
            } else {
                adjust(+1, s, win);
            }
            return true;
        }
        if (key == SDLK_q) { g_quit_requested.store(true, std::memory_order_release); return true; }
        return true;
    }

    void poll_gamepad(SDL_GameController* ctrl, Settings& s, SDL_Window* win) {
        if (!ctrl || !SDL_GameControllerGetAttached(ctrl)) return;
        const bool back = SDL_GameControllerGetButton(ctrl, SDL_CONTROLLER_BUTTON_BACK) != 0;
        const bool start = SDL_GameControllerGetButton(ctrl, SDL_CONTROLLER_BUTTON_START) != 0;
        const bool toggle = back && start;
        if (toggle && !prev_toggle_btn) {
            bool now_open = !g_menu_open.load(std::memory_order_acquire);
            if (now_open) {
                set_page(kPageSettings);
                g_menu_open.store(true, std::memory_order_release);
            } else {
                close_menu();
            }
        }
        prev_toggle_btn = toggle;
        if (!g_menu_open.load(std::memory_order_acquire)) return;

        uint32_t now = SDL_GetTicks();
        if (now - last_pad_nav_ms < 160u) return;

        int ly = SDL_GameControllerGetAxis(ctrl, SDL_CONTROLLER_AXIS_LEFTY);
        int lx = SDL_GameControllerGetAxis(ctrl, SDL_CONTROLLER_AXIS_LEFTX);
        bool up = SDL_GameControllerGetButton(ctrl, SDL_CONTROLLER_BUTTON_DPAD_UP) || ly < -16000;
        bool dn = SDL_GameControllerGetButton(ctrl, SDL_CONTROLLER_BUTTON_DPAD_DOWN) || ly > 16000;
        bool lf = SDL_GameControllerGetButton(ctrl, SDL_CONTROLLER_BUTTON_DPAD_LEFT) || lx < -16000;
        bool rt = SDL_GameControllerGetButton(ctrl, SDL_CONTROLLER_BUTTON_DPAD_RIGHT) || lx > 16000;
        bool lb = SDL_GameControllerGetButton(ctrl, SDL_CONTROLLER_BUTTON_LEFTSHOULDER) != 0;
        bool rb = SDL_GameControllerGetButton(ctrl, SDL_CONTROLLER_BUTTON_RIGHTSHOULDER) != 0;
        bool btn_a = SDL_GameControllerGetButton(ctrl, SDL_CONTROLLER_BUTTON_A) != 0;
        bool btn_b = SDL_GameControllerGetButton(ctrl, SDL_CONTROLLER_BUTTON_B) != 0;
        bool btn_x = SDL_GameControllerGetButton(ctrl, SDL_CONTROLLER_BUTTON_X) != 0;
        bool btn_y = SDL_GameControllerGetButton(ctrl, SDL_CONTROLLER_BUTTON_Y) != 0;

        if (lb) { set_page((page + 3) % 4); last_pad_nav_ms = now; return; }
        if (rb) { set_page((page + 1) % 4); last_pad_nav_ms = now; return; }

        if (page == kPageAbout) {
            if (lf) { about_tab = (about_tab + kAboutTabCount - 1) % kAboutTabCount; last_pad_nav_ms = now; }
            else if (rt || btn_a) { about_tab = (about_tab + 1) % kAboutTabCount; last_pad_nav_ms = now; }
            else if (btn_b) { set_page(kPageSettings); last_pad_nav_ms = now; }
            return;
        }
        if (page == kPageJukebox) {
            if (up) { jukebox_selected = (jukebox_selected + kJukeboxTrackCount - 1) % kJukeboxTrackCount; last_pad_nav_ms = now; }
            else if (dn) { jukebox_selected = (jukebox_selected + 1) % kJukeboxTrackCount; last_pad_nav_ms = now; }
            else if (lf) { adjust(-1, s, win); last_pad_nav_ms = now; }
            else if (rt) { adjust(+1, s, win); last_pad_nav_ms = now; }
            else if (btn_a) { g_jukebox.request_play(jukebox_selected); last_pad_nav_ms = now; }
            else if (btn_y) { g_jukebox.toggle_album_mode(); last_pad_nav_ms = now; }
            else if (btn_x) { g_jukebox.request_stop(); last_pad_nav_ms = now; }
            else if (btn_b) { set_page(kPageSettings); last_pad_nav_ms = now; }
            return;
        }

        const int count = (page == kPageUnlockables) ? kUnlockItemCount : kItemCount;
        int& cur = (page == kPageUnlockables) ? unlock_selected : selected;
        if (up) { cur = (cur + count - 1) % count; last_pad_nav_ms = now; }
        else if (dn) { cur = (cur + 1) % count; last_pad_nav_ms = now; }
        else if (lf) { adjust(-1, s, win); last_pad_nav_ms = now; }
        else if (rt) { adjust(+1, s, win); last_pad_nav_ms = now; }
        else if (btn_a) {
            if (page == kPageUnlockables) adjust(unlock_selected == 3 ? 0 : +1, s, win);
            else adjust((selected == 12 || selected == 13 || selected == 14 || selected == 16) ? 0 : +1, s, win);
            last_pad_nav_ms = now;
        } else if (btn_b) {
            if (page != kPageSettings) set_page(kPageSettings);
            else close_menu();
            last_pad_nav_ms = now;
        }
    }

    // ------------------------------------------------------------------------
    // Exotica 3D Metallic Gold-Bronze & Emerald-Obsidian UI Primitives
    // ------------------------------------------------------------------------
    static void draw_bevel_box(const UiPainter& p, float x, float y, float w, float h, float b,
                               Color4 top_c, Color4 bot_c,
                               Color4 hi_c, Color4 lo_c) {
        p.grad_rect(x, y, w, h, top_c, top_c, bot_c, bot_c);
        p.fill_rect(x, y, w, b, hi_c);
        p.fill_rect(x, y, b, h, hi_c);
        p.fill_rect(x, y + h - b, w, b, lo_c);
        p.fill_rect(x + w - b, y, b, h, lo_c);
    }

    static void draw_chrome_card(const UiPainter& p, float x, float y, float w, float h, float s,
                                 Color4 top_bg = {10, 42, 46, 234}, Color4 bot_bg = {4, 20, 25, 242}) {
        float b = std::max(1.0f, 1.5f * s);
        p.fill_rect(x + 3.0f * s, y + 4.0f * s, w, h, {0, 0, 0, 100});
        draw_bevel_box(p, x, y, w, h, b,
                       top_bg, bot_bg,
                       {134, 224, 206, 175}, {10, 34, 38, 235});
        // Subtle tropical emerald-glass top sheen
        p.grad_rect(x + b, y + b, w - 2.0f * b, h * 0.28f,
                    {175, 248, 235, 24}, {255, 224, 150, 14},
                    {160, 235, 220, 0}, {160, 235, 220, 0});
    }

    static void draw_framed_image(const UiPainter& p, int img_id, float x, float y, float w, float h,
                                  float s, const char* caption) {
        float b = std::max(1.5f, 2.2f * s);
        p.fill_rect(x + 4.0f * s, y + 5.0f * s, w, h, {0, 0, 0, 135});
        // 3D brushed champagne-gold & bronze photo frame
        p.grad_rect(x, y, w, h,
                    {246, 226, 168, 255}, {202, 164, 92, 255},
                    {84, 62, 30, 255}, {148, 118, 62, 255});
        p.fill_rect(x + b, y + b, w - 2.0f * b, h - 2.0f * b, {5, 16, 20, 255});
        p.image(img_id, x + b + s, y + b + s, w - 2.0f * (b + s), h - 2.0f * (b + s), 255);
        p.grad_rect(x + b + s, y + b + s, w - 2.0f * (b + s), (h - 2.0f * b) * 0.22f,
                    {255, 255, 255, 32}, {255, 255, 255, 32},
                    {255, 255, 255, 0}, {255, 255, 255, 0});
        if (caption && *caption) {
            float ch = 20.0f * s;
            p.grad_rect(x + b + s, y + h - b - s - ch, w - 2.0f * (b + s), ch,
                        {4, 18, 22, 192}, {4, 18, 22, 192},
                        {2, 10, 14, 236}, {2, 10, 14, 236});
            p.text(x + b + 7.0f * s, y + h - b - s - ch + 3.0f * s, 12.0f * s, caption,
                   {210, 250, 238, 255}, true);
        }
    }

    static void draw_selection_pill(const UiPainter& p, float x, float y, float w, float h, float s) {
        float b = std::max(1.0f, 1.5f * s);
        // Molten Gold-Amber 3D Metallic Pill with Exotic Turquoise racing tick
        p.fill_rect(x + 2.0f * s, y + 3.0f * s, w, h, {0, 0, 0, 115});
        p.grad_rect(x, y, w, h,
                    {255, 228, 106, 252}, {255, 192, 48, 252},
                    {208, 116, 16, 252}, {236, 152, 24, 252});
        p.grad_rect(x + b, y + b, w - 2.0f * b, h * 0.45f,
                    {255, 252, 228, 112}, {255, 250, 220, 96},
                    {255, 228, 142, 12}, {255, 228, 142, 12});
        p.fill_rect(x, y, w, b, {255, 248, 212, 245});
        p.fill_rect(x, y + h - b, w, b, {132, 68, 8, 245});
        p.fill_rect(x, y, 4.0f * s, h, {34, 248, 216, 255});
    }

    // ------------------------------------------------------------------------
    // Main 4K-Scalable 3D Metallic Exotica Menu Render Entrypoint
    // ------------------------------------------------------------------------
    void render(const UiPainter& p, int win_w, int win_h, const Settings& cfg, uint32_t ticks_ms) const {
        if (!g_menu_open.load(std::memory_order_acquire)) return;

        // Smooth tropical obsidian twilight backdrop vignette over paused live game
        p.grad_rect(0.0f, 0.0f, static_cast<float>(win_w), static_cast<float>(win_h),
                    {2, 12, 16, 182}, {4, 16, 20, 182},
                    {10, 8, 22, 214}, {2, 10, 16, 214});

        const float s = std::clamp(std::min(win_w / 1280.0f, win_h / 720.0f), 0.55f, 4.0f);
        const float pw = 1080.0f * s;
        const float ph = 656.0f * s;
        const float px = (static_cast<float>(win_w) - pw) * 0.5f;
        const float py = (static_cast<float>(win_h) - ph) * 0.5f;
        const float bezel = std::max(2.0f, 3.5f * s);

        p.fill_rect(px + 10.0f * s, py + 12.0f * s, pw, ph, {0, 0, 0, 165});

        // 3D Brushed Champagne-Gold & Bronze Metallic Outer Chassis
        p.grad_rect(px, py, pw, ph,
                    {246, 228, 174, 255}, {190, 158, 98, 255},
                    {68, 54, 32, 255}, {136, 112, 68, 255});
        p.fill_rect(px + bezel, py + bezel, pw - 2.0f * bezel, ph - 2.0f * bezel, {4, 16, 20, 255});
        const float ix = px + bezel + 1.5f * s;
        const float iy = py + bezel + 1.5f * s;
        const float iw = pw - 2.0f * (bezel + 1.5f * s);
        const float ih = ph - 2.0f * (bezel + 1.5f * s);
        // Deep Tropical Emerald-Obsidian Body
        p.grad_rect(ix, iy, iw, ih,
                    {8, 38, 44, 246}, {6, 28, 36, 246},
                    {6, 12, 24, 252}, {4, 20, 26, 250});

        // Subtle turquoise-to-magenta exotic ambient sheen across top third
        p.grad_rect(ix, iy, iw, ih * 0.35f,
                    {48, 225, 205, 18}, {225, 78, 158, 14},
                    {20, 90, 96, 0}, {30, 120, 116, 0});

        // ---------------- HEADER BAR ----------------
        const float hdr_h = 74.0f * s;
        p.grad_rect(ix, iy, iw, hdr_h,
                    {10, 74, 78, 255}, {16, 42, 64, 255},
                    {6, 24, 34, 255}, {8, 48, 54, 255});
        p.grad_rect(ix, iy, iw, hdr_h * 0.46f,
                    {176, 252, 240, 40}, {255, 198, 225, 22},
                    {120, 220, 210, 4}, {120, 220, 210, 4});
        // Molten gold + exotic neon coral-magenta to turquoise dual trim lines
        p.grad_rect(ix, iy + hdr_h - 4.0f * s, iw, 2.5f * s,
                    {255, 228, 108, 255}, {255, 178, 42, 255},
                    {225, 138, 18, 255}, {255, 216, 86, 255});
        p.grad_rect(ix, iy + hdr_h - 1.5f * s, iw, 1.5f * s,
                    {255, 72, 144, 255}, {36, 242, 212, 255},
                    {36, 242, 212, 255}, {255, 72, 144, 255});

        // Cruis'n Exotica 3D Emblem Icon in Header
        const float ico_sz = 54.0f * s;
        const float ico_x = ix + 16.0f * s;
        const float ico_y = iy + 9.0f * s;
        p.grad_rect(ico_x - 2.0f * s, ico_y - 2.0f * s, ico_sz + 4.0f * s, ico_sz + 4.0f * s,
                    {255, 234, 136, 255}, {210, 152, 34, 255},
                    {112, 72, 12, 255}, {242, 192, 68, 255});
        p.image(0, ico_x, ico_y, ico_sz, ico_sz, 255);

        p.text(ico_x + ico_sz + 14.0f * s, iy + 11.0f * s, 28.0f * s, "CRUIS'N EXOTICA",
               {255, 228, 106, 255}, true);
        p.text(ico_x + ico_sz + 15.0f * s, iy + 43.0f * s, 13.0f * s,
               "N64 STATIC RECOMPILATION  v1.03   |   PAUSED",
               {92, 248, 222, 255}, true);

        // Top-Right 4 Navigation Tab Pills
        static const char* kNavTabs[4] = {"SETTINGS", "UNLOCKABLES", "MUSIC PLAYER", "ABOUT GAME"};
        const float tab_w = 126.0f * s;
        const float tab_h = 34.0f * s;
        const float tab_gap = 7.0f * s;
        const float tabs_total = 4.0f * tab_w + 3.0f * tab_gap;
        const float tabs_x0 = ix + iw - tabs_total - 16.0f * s;
        const float tabs_y0 = iy + 18.0f * s;
        for (int t = 0; t < 4; ++t) {
            float tx = tabs_x0 + t * (tab_w + tab_gap);
            bool active = (t == page);
            if (active) {
                draw_selection_pill(p, tx, tabs_y0, tab_w, tab_h, s);
            } else {
                draw_bevel_box(p, tx, tabs_y0, tab_w, tab_h, std::max(1.0f, 1.2f * s),
                               {16, 62, 68, 225}, {8, 34, 42, 238},
                               {104, 198, 188, 165}, {4, 18, 24, 235});
            }
            float fsz = 12.0f * s;
            float tw = p.measure_text(fsz, kNavTabs[t]);
            Color4 tc = active ? Color4{12, 20, 24, 255} : Color4{212, 244, 238, 255};
            p.text(tx + (tab_w - tw) * 0.5f, tabs_y0 + (tab_h - fsz) * 0.5f - 1.0f * s,
                   fsz, kNavTabs[t], tc, !active);
        }

        // ---------------- BODY CONTENT AREA ----------------
        const float body_x = ix + 18.0f * s;
        const float body_y = iy + hdr_h + 12.0f * s;
        const float body_w = iw - 36.0f * s;
        const float foot_h = 34.0f * s;
        const float body_h = ih - hdr_h - foot_h - 22.0f * s;

        if (page == kPageSettings) {
            render_settings_page(p, body_x, body_y, body_w, body_h, s, cfg);
        } else if (page == kPageUnlockables) {
            render_unlockables_page(p, body_x, body_y, body_w, body_h, s, cfg);
        } else if (page == kPageJukebox) {
            render_jukebox_page(p, body_x, body_y, body_w, body_h, s, ticks_ms);
        } else {
            render_about_page(p, body_x, body_y, body_w, body_h, s);
        }

        // ---------------- FOOTER BAR ----------------
        const float fy = iy + ih - foot_h;
        p.grad_rect(ix, fy, iw, foot_h,
                    {8, 30, 36, 248}, {6, 24, 30, 248},
                    {4, 14, 18, 255}, {5, 16, 22, 255});
        p.fill_rect(ix, fy, iw, std::max(1.0f, 1.2f * s), {112, 192, 180, 165});

        const char* hint = "Arrows: Navigate/Change   Enter: Select   Tab / LB-RB: Switch Section   F11: Fullscreen   F1/Esc: Resume   Q: Quit";
        if (page == kPageJukebox) {
            hint = "Up/Down: Track   Enter: Play   P: Play Album   M/R: Album/Repeat   Left/Right: Skip   S/X: Stop   Esc: Back";
        } else if (page == kPageAbout) {
            hint = "Left/Right or 1-4: Switch About Tab   Tab / LB-RB: Switch Section   Backspace/Esc: Back to Settings";
        } else if (page == kPageUnlockables) {
            hint = "Up/Down: Select   Left/Right/Enter: Toggle   Tab / LB-RB: Switch Section   Backspace/Esc: Back";
        }
        p.text(ix + 18.0f * s, fy + 9.0f * s, 12.5f * s, hint, {178, 232, 224, 255}, true);
    }

private:
    // ------------------------------------------------------------------------
    // PAGE 0: MAIN SETTINGS
    // ------------------------------------------------------------------------
    void render_settings_page(const UiPainter& p, float bx, float by, float bw, float bh,
                              float s, const Settings& cfg) const {
        const float left_w = bw * 0.635f;
        const float right_x = bx + left_w + 16.0f * s;
        const float right_w = bw - left_w - 16.0f * s;

        draw_chrome_card(p, bx, by, left_w, bh, s);

        static const char* kAspects[2] = {"16:9 Widescreen", "4:3 Original"};
        static const char* kFps[2]     = {"Smooth 60 FPS", "Original N64 (30)"};
        static const char* kFilters[2] = {"Bilinear HD", "Nearest"};
        static const char* kDetails[3] = {"HD Smooth (4x)", "HD Crisp (2x)", "Original (1x)"};
        static const char* kColors[3]  = {"Arcade Vivid", "Balanced", "Original N64"};
        static const char* kFog[3]     = {"Arcade Light", "Original N64", "Off"};

        const int ucnt = (cfg.unlock_tracks ? 1 : 0) + (cfg.unlock_secret_cars ? 1 : 0) + (cfg.exotic_mode > 0 ? 1 : 0);
        const char* unlock_summary = (ucnt == 0) ? "Off  [Open >]"
                                   : (ucnt == 3) ? "All On  [Open >]"
                                                 : "Custom  [Open >]";

        const char* labels[kItemCount] = {
            "Display Mode",
            "Aspect Ratio",
            "Internal Resolution",
            "Anti-Aliasing",
            "Frame Rate",
            "Texture Filtering",
            "Texture Detail",
            "Arcade Color",
            "Distance Fog",
            "HD Texture Packs",
            "Dump Textures",
            "Show FPS Counter",
            "Unlockables",
            "Music Player (Jukebox)",
            "About the Game",
            "Graphics Preset",
            "Resume Game",
        };
        const char* vals[kItemCount] = {
            cfg.fullscreen ? "Fullscreen" : "Windowed",
            kAspects[std::clamp(cfg.aspect_mode, 0, 1)],
            res_scale_label(cfg.res_scale),
            cfg.msaa_4x ? "4x MSAA (Smooth)" : "Off",
            kFps[std::clamp(cfg.fps_mode, 0, 1)],
            kFilters[std::clamp(cfg.tex_filter, 0, 1)],
            kDetails[std::clamp(cfg.tex_detail, 0, 2)],
            kColors[std::clamp(cfg.color_mode, 0, 2)],
            kFog[std::clamp(cfg.fog_mode, 0, 2)],
            cfg.hd_textures ? "On (textures/)" : "Off",
            cfg.dump_textures ? "On (dump/)" : "Off",
            cfg.show_fps ? "On" : "Off",
            unlock_summary,
            "10 N64 Tracks  [Open >]",
            "History, OST & Controls  [Open >]",
            "< Classic  |  Arcade >",
            "Press Enter / Esc",
        };

        const float pad = 10.0f * s;
        const float row_h = (bh - 2.0f * pad) / static_cast<float>(kItemCount);
        const float fsz = 14.5f * s;

        for (int i = 0; i < kItemCount; ++i) {
            float ry = by + pad + i * row_h;
            bool sel = (i == selected);
            bool is_section = (i == 12 || i == 13 || i == 14);
            if (sel) {
                draw_selection_pill(p, bx + 8.0f * s, ry + 1.0f * s, left_w - 16.0f * s, row_h - 2.0f * s, s);
            } else if (i % 2 == 1) {
                p.fill_rect(bx + 10.0f * s, ry + 1.0f * s, left_w - 20.0f * s, row_h - 2.0f * s, {255, 255, 255, 8});
            }
            Color4 lcol = sel ? Color4{10, 18, 22, 255}
                        : is_section ? Color4{92, 250, 224, 255}
                        : Color4{226, 244, 242, 255};
            Color4 vcol = sel ? Color4{10, 18, 22, 255}
                        : (i == 16) ? Color4{116, 252, 186, 255}
                        : is_section ? Color4{255, 224, 108, 255}
                        : Color4{255, 214, 92, 255};
            float ty = ry + (row_h - fsz) * 0.5f - 1.0f * s;
            p.text(bx + 20.0f * s, ty, fsz, labels[i], lcol, !sel);
            float vw = p.measure_text(fsz, vals[i]);
            p.text(bx + left_w - 22.0f * s - vw, ty, fsz, vals[i], vcol, !sel);
        }

        // Right-hand Dashboard Card: Live Preview + Description + Status
        draw_chrome_card(p, right_x, by, right_w, bh, s);
        const float img_w = right_w - 24.0f * s;
        const float img_h = img_w * (9.0f / 16.0f);
        draw_framed_image(p, 4, right_x + 12.0f * s, by + 12.0f * s, img_w, img_h, s,
                          "Live Game View (Paused)");

        static const char* kDescs[kItemCount][2] = {
            {"Switch between borderless Fullscreen", "and resizable Windowed mode (F11)."},
            {"True 16:9 widescreen projection or", "original 4:3 N64 CRT framing."},
            {"Internal GPU rendering resolution up", "to native 4K UHD (3840x2160)."},
            {"Hardware 4x Multisample Anti-Aliasing", "for smooth, jagged-free 3D edges."},
            {"60 FPS smooth GPU motion interpolation", "with authentic N64 physics & audio."},
            {"Bilinear HD filtering or crisp pixel", "nearest-neighbor texture sampling."},
            {"4x directional super-resolution shader", "with 5-bit de-banding & photo clarity."},
            {"Vibrant Midway arcade color grading", "or classic N64 color response."},
            {"Lighter arcade horizon atmosphere or", "original N64 draw-distance fog."},
            {"Auto-load custom PNG HD texture packs", "from the local textures/ folder."},
            {"Export decoded N64 textures to dump/", "for creating custom HD texture packs."},
            {"Display live frame-rate counter badge", "in the top-right corner during play."},
            {"Save-safe toggles for all 12 Exotic", "Worlds (36 tracks) & all 28 vehicles."},
            {"Listen to all 10 authentic N64 music", "tracks live via the N_Audio engine."},
            {"Game history, OST guide, Arcade vs.", "N64 differences & trick controls."},
            {"Instant switch between Classic N64", "and full 4K 60 FPS Arcade HD presets."},
            {"Return immediately to the race right", "where you left off (Esc / F1)."},
        };

        const float dy = by + img_h + 26.0f * s;
        p.text(right_x + 14.0f * s, dy, 13.5f * s, "OPTION DETAILS", {92, 248, 222, 255}, true);
        p.fill_rect(right_x + 14.0f * s, dy + 19.0f * s, right_w - 28.0f * s, std::max(1.0f, s), {92, 185, 174, 135});
        p.text(right_x + 14.0f * s, dy + 26.0f * s, 14.0f * s, labels[selected], {255, 224, 106, 255}, true);
        p.text(right_x + 14.0f * s, dy + 48.0f * s, 13.0f * s, kDescs[selected][0], {220, 242, 238, 255}, true);
        p.text(right_x + 14.0f * s, dy + 67.0f * s, 13.0f * s, kDescs[selected][1], {220, 242, 238, 255}, true);

        const float sy = by + bh - 122.0f * s;
        draw_bevel_box(p, right_x + 12.0f * s, sy, right_w - 24.0f * s, 110.0f * s, std::max(1.0f, s),
                       {6, 28, 34, 232}, {4, 15, 20, 244},
                       {88, 176, 166, 145}, {4, 10, 14, 240});
        p.text(right_x + 22.0f * s, sy + 10.0f * s, 12.5f * s, "SYSTEM STATUS & SHORTCUTS", {92, 248, 222, 255}, true);
        char st1[96];
        std::snprintf(st1, sizeof(st1), "Render: %s  |  %s",
                      res_scale_label(cfg.res_scale), cfg.msaa_4x ? "4x MSAA" : "No AA");
        p.text(right_x + 22.0f * s, sy + 32.0f * s, 12.5f * s, st1, {235, 248, 245, 255}, true);
        p.text(right_x + 22.0f * s, sy + 52.0f * s, 12.5f * s, "Roster: 28 Rides (12 + 16 Secret) | 12 Worlds", {134, 250, 198, 255}, true);
        p.text(right_x + 22.0f * s, sy + 72.0f * s, 12.5f * s, "F11: Fullscreen   |   F12: Screenshot", {205, 234, 230, 255}, true);
        p.text(right_x + 22.0f * s, sy + 90.0f * s, 12.5f * s, "Tab / LB-RB: Jump Between Sections", {255, 214, 96, 255}, true);
    }

    // ------------------------------------------------------------------------
    // PAGE 1: SAVE-SAFE UNLOCKABLES (VERIFIED 28 VEHICLES + 12 WORLDS / 36 TRACKS)
    // ------------------------------------------------------------------------
    void render_unlockables_page(const UiPainter& p, float bx, float by, float bw, float bh,
                                 float s, const Settings& cfg) const {
        const float left_w = bw * 0.58f;
        const float right_x = bx + left_w + 16.0f * s;
        const float right_w = bw - left_w - 16.0f * s;

        draw_chrome_card(p, bx, by, left_w, bh, s);
        p.text(bx + 18.0f * s, by + 14.0f * s, 16.5f * s, "INSTANT SAVE-SAFE UNLOCKABLES",
               {255, 224, 102, 255}, true);
        p.text(bx + 18.0f * s, by + 37.0f * s, 12.5f * s,
               "Uses native RAM unlock flags without ever modifying your career .eep save.",
               {174, 232, 222, 255}, true);

        static const char* kExoticLabels[3] = {"DEFAULT", "WACKY", "INSANE"};
        struct UItem {
            const char* title;
            const char* subtitle;
            const char* state_str;
            bool enabled;
        };
        UItem items[kUnlockItemCount] = {
            {"All 12 Exotic Worlds (36 Segments)",
             "Opens Korea through Mars & Challenge Tracks.",
             cfg.unlock_tracks ? "ENABLED" : "OFF", cfg.unlock_tracks},
            {"All 28 Vehicles (12 + 16 Secret Rides)",
             "Unlocks Forklift, Hearse, Jet Car, F1 & more.",
             cfg.unlock_secret_cars ? "ENABLED" : "OFF", cfg.unlock_secret_cars},
            {"Exotic Mode Modifier",
             "Override Exotic Mode: Default, Wacky or Insane.",
             kExoticLabels[std::clamp(cfg.exotic_mode, 0, 2)], cfg.exotic_mode > 0},
            {"Back to Settings",
             "Return to main graphics & system configuration.",
             "OPEN >", false},
        };

        const float card_y0 = by + 66.0f * s;
        const float card_h = 84.0f * s;
        const float card_gap = 12.0f * s;
        for (int i = 0; i < kUnlockItemCount; ++i) {
            float cy = card_y0 + i * (card_h + card_gap);
            bool sel = (i == unlock_selected);
            if (sel) {
                draw_selection_pill(p, bx + 14.0f * s, cy, left_w - 28.0f * s, card_h, s);
            } else {
                draw_bevel_box(p, bx + 14.0f * s, cy, left_w - 28.0f * s, card_h, std::max(1.0f, 1.3f * s),
                               {12, 52, 58, 234}, {6, 28, 34, 242},
                               {102, 198, 186, 155}, {4, 16, 20, 240});
            }
            Color4 tcol = sel ? Color4{10, 18, 22, 255} : Color4{236, 250, 248, 255};
            Color4 scol = sel ? Color4{24, 38, 42, 255} : Color4{170, 222, 214, 255};
            p.text(bx + 28.0f * s, cy + 16.0f * s, 16.0f * s, items[i].title, tcol, !sel);
            p.text(bx + 28.0f * s, cy + 44.0f * s, 12.5f * s, items[i].subtitle, scol, !sel);

            float pill_w = 104.0f * s;
            float pill_h = 30.0f * s;
            float pill_x = bx + left_w - 28.0f * s - pill_w - 10.0f * s;
            float pill_y = cy + (card_h - pill_h) * 0.5f;
            Color4 p_top = (i == 3) ? Color4{18, 86, 94, 255}
                         : items[i].enabled ? Color4{28, 206, 134, 255} : Color4{48, 72, 78, 255};
            Color4 p_bot = (i == 3) ? Color4{10, 48, 56, 255}
                         : items[i].enabled ? Color4{14, 132, 82, 255} : Color4{26, 42, 48, 255};
            draw_bevel_box(p, pill_x, pill_y, pill_w, pill_h, std::max(1.0f, s),
                           p_top, p_bot, {220, 252, 245, 170}, {6, 18, 20, 220});
            float fsz = 13.0f * s;
            float sw = p.measure_text(fsz, items[i].state_str);
            p.text(pill_x + (pill_w - sw) * 0.5f, pill_y + (pill_h - fsz) * 0.5f - 1.0f * s,
                   fsz, items[i].state_str, {255, 255, 255, 255}, true);
        }

        // Right Pane: Exotica Showcase Banner + Unlock Info + Verified Badge
        draw_chrome_card(p, right_x, by, right_w, bh, s);
        const float img_w = right_w - 24.0f * s;
        const float img_h = img_w * (9.0f / 16.0f);
        draw_framed_image(p, 1, right_x + 12.0f * s, by + 12.0f * s, img_w, img_h, s,
                          "28 Vehicles Across 12 Exotic Worlds");

        float gy = by + img_h + 24.0f * s;
        p.text(right_x + 14.0f * s, gy, 14.0f * s, "EXOTIC GARAGE & WORLDS", {92, 248, 222, 255}, true);
        p.fill_rect(right_x + 14.0f * s, gy + 20.0f * s, right_w - 28.0f * s, std::max(1.0f, s), {92, 185, 174, 135});
        p.text(right_x + 14.0f * s, gy + 28.0f * s, 13.0f * s, "12 Exotic Worlds (3 Segments Each):", {255, 218, 96, 255}, true);
        p.text(right_x + 14.0f * s, gy + 49.0f * s, 12.5f * s, "Korea, Atlantis, Sahara, Hong Kong, Alaska,", {216, 244, 238, 255}, true);
        p.text(right_x + 14.0f * s, gy + 67.0f * s, 12.5f * s, "Vegas, India, Ireland, Holland, Amazon,", {216, 244, 238, 255}, true);
        p.text(right_x + 14.0f * s, gy + 85.0f * s, 12.5f * s, "Tibet & Mars - 36 total track segments!", {216, 244, 238, 255}, true);
        p.text(right_x + 14.0f * s, gy + 111.0f * s, 12.5f * s, "Use Up/Down on Car Select to cycle car sets.", {255, 218, 96, 255}, true);

        float by2 = by + bh - 68.0f * s;
        draw_bevel_box(p, right_x + 12.0f * s, by2, right_w - 24.0f * s, 56.0f * s, std::max(1.0f, s),
                       {14, 78, 56, 232}, {8, 46, 34, 244},
                       {110, 250, 195, 175}, {4, 26, 18, 240});
        p.text(right_x + 22.0f * s, by2 + 9.0f * s, 13.0f * s, "100% SAVE-SAFE & ROM-VERIFIED", {145, 255, 200, 255}, true);
        p.text(right_x + 22.0f * s, by2 + 30.0f * s, 12.0f * s, "Exact ROM roster: 12 Starter + 16 Secret = 28 Rides", {224, 252, 240, 255}, true);
    }

    // ------------------------------------------------------------------------
    // PAGE 2: AUTHENTIC N64 N_AUDIO MUSIC PLAYER (PLAYABLE ALBUM JUKEBOX)
    // ------------------------------------------------------------------------
    void render_jukebox_page(const UiPainter& p, float bx, float by, float bw, float bh,
                             float s, uint32_t ticks_ms) const {
        int synced = g_jukebox.auto_sync_idx.exchange(-1, std::memory_order_acq_rel);
        if (synced >= 0 && synced < kJukeboxTrackCount) {
            jukebox_selected = synced;
        }

        const float left_w = bw * 0.56f;
        const float right_x = bx + left_w + 16.0f * s;
        const float right_w = bw - left_w - 16.0f * s;

        const bool is_playing = g_jukebox.playing.load(std::memory_order_relaxed);
        const bool is_album   = g_jukebox.album_mode.load(std::memory_order_relaxed);
        const int playing_idx = g_jukebox.playing_idx.load(std::memory_order_relaxed);
        const uint32_t el_ms  = g_jukebox.elapsed_ms.load(std::memory_order_relaxed);
        const uint32_t dur_ms = std::max<uint32_t>(1000u, g_jukebox.duration_ms.load(std::memory_order_relaxed));

        // Left: 10-Track Interactive Album Playlist
        draw_chrome_card(p, bx, by, left_w, bh, s);
        p.text(bx + 16.0f * s, by + 12.0f * s, 15.0f * s, "OFFICIAL N64 SOUNDTRACK ALBUM  (10 TRACKS)",
               {255, 224, 102, 255}, true);
        p.fill_rect(bx + 14.0f * s, by + 35.0f * s, left_w - 28.0f * s, std::max(1.0f, s), {92, 188, 178, 145});

        const float list_y0 = by + 44.0f * s;
        const float row_h = (bh - 56.0f * s) / static_cast<float>(kJukeboxTrackCount);
        const float fsz = 15.0f * s;

        for (int i = 0; i < kJukeboxTrackCount; ++i) {
            float ry = list_y0 + i * row_h;
            bool sel = (i == jukebox_selected);
            bool cur_play = (is_playing && playing_idx == i);
            if (sel) {
                draw_selection_pill(p, bx + 10.0f * s, ry + 2.0f * s, left_w - 20.0f * s, row_h - 4.0f * s, s);
            } else if (cur_play) {
                draw_bevel_box(p, bx + 10.0f * s, ry + 2.0f * s, left_w - 20.0f * s, row_h - 4.0f * s,
                               std::max(1.0f, s), {16, 86, 94, 225}, {8, 50, 58, 236},
                               {72, 248, 224, 195}, {4, 24, 28, 225});
            } else if (i % 2 == 1) {
                p.fill_rect(bx + 12.0f * s, ry + 2.0f * s, left_w - 24.0f * s, row_h - 4.0f * s, {255, 255, 255, 8});
            }

            char num[16];
            std::snprintf(num, sizeof(num), cur_play ? "> %02d" : "  %02d", i + 1);
            Color4 ncol = sel ? Color4{10, 18, 22, 255}
                        : cur_play ? Color4{100, 255, 212, 255} : Color4{118, 214, 204, 255};
            Color4 tcol = sel ? Color4{10, 18, 22, 255}
                        : cur_play ? Color4{255, 255, 255, 255} : Color4{232, 248, 246, 255};
            Color4 scol = sel ? Color4{22, 36, 40, 255}
                        : cur_play ? Color4{165, 250, 238, 255} : Color4{160, 214, 206, 255};
            float ty = ry + (row_h - fsz) * 0.5f - 1.0f * s;
            p.text(bx + 18.0f * s, ty, fsz, num, ncol, !sel);
            p.text(bx + 68.0f * s, ty, fsz, kJukeboxTracks[i].title, tcol, !sel);
            char dur_tag[32];
            std::snprintf(dur_tag, sizeof(dur_tag), "%s  %d:%02d",
                          kJukeboxTracks[i].stages,
                          kJukeboxTracks[i].duration_sec / 60,
                          kJukeboxTracks[i].duration_sec % 60);
            float sw = p.measure_text(12.5f * s, dur_tag);
            p.text(bx + left_w - 20.0f * s - sw, ty + 1.5f * s, 12.5f * s, dur_tag, scol, !sel);
        }

        // Right: 3D Metallic Chrome Stereo Album Deck
        draw_chrome_card(p, right_x, by, right_w, bh, s);
        const float img_w = right_w - 24.0f * s;
        const float img_h = img_w * (9.0f / 16.0f);
        draw_framed_image(p, 2, right_x + 12.0f * s, by + 12.0f * s, img_w, img_h, s,
                          "Live Authentic N64 N_Audio Synthesizer");

        const float lcd_x = right_x + 12.0f * s;
        const float lcd_y = by + img_h + 16.0f * s;
        const float lcd_w = right_w - 24.0f * s;
        const float lcd_h = 142.0f * s;
        draw_bevel_box(p, lcd_x, lcd_y, lcd_w, lcd_h, std::max(1.5f, 1.8f * s),
                       {3, 16, 20, 252}, {5, 26, 30, 252},
                       {20, 62, 68, 255}, {122, 212, 200, 185});

        const int show_idx = (is_playing && playing_idx >= 0 && playing_idx < kJukeboxTrackCount)
                             ? playing_idx : jukebox_selected;
        const auto& tr = kJukeboxTracks[show_idx];

        p.text(lcd_x + 12.0f * s, lcd_y + 9.0f * s, 11.5f * s,
               is_playing ? "NOW PLAYING  [N64 N_AUDIO]"
                          : "READY  [ENTER: PLAY / P: ALBUM]",
               is_playing ? Color4{88, 255, 198, 255} : Color4{255, 212, 92, 255}, true);

        // Mode Badge Pill (ALBUM AUTO-NEXT vs REPEAT TRACK)
        const char* mode_lbl = is_album ? "ALBUM: AUTO-NEXT" : "MODE: REPEAT 1";
        float mw = p.measure_text(10.5f * s, mode_lbl) + 16.0f * s;
        float mh = 18.0f * s;
        float mx = lcd_x + lcd_w - mw - 10.0f * s;
        float my = lcd_y + 7.0f * s;
        draw_bevel_box(p, mx, my, mw, mh, std::max(1.0f, s),
                       is_album ? Color4{18, 124, 108, 245} : Color4{136, 86, 22, 245},
                       is_album ? Color4{10, 74, 68, 250}  : Color4{88, 50, 12, 250},
                       is_album ? Color4{116, 255, 228, 210} : Color4{255, 222, 118, 210},
                       {4, 16, 20, 220});
        p.text(mx + 8.0f * s, my + 3.0f * s, 10.5f * s, mode_lbl, {255, 255, 255, 255}, true);

        char hdr[96];
        std::snprintf(hdr, sizeof(hdr), "%02d. %s", tr.id + 1, tr.title);
        p.text(lcd_x + 12.0f * s, lcd_y + 30.0f * s, 20.0f * s, hdr, {255, 232, 118, 255}, true);

        char meta1[128];
        std::snprintf(meta1, sizeof(meta1), "Context: %s   (%s)", tr.stages, tr.rom_id);
        p.text(lcd_x + 12.0f * s, lcd_y + 58.0f * s, 12.0f * s, meta1, {146, 244, 232, 255}, true);
        char meta2[128];
        std::snprintf(meta2, sizeof(meta2), "Style: %s", tr.style);
        p.text(lcd_x + 12.0f * s, lcd_y + 77.0f * s, 12.0f * s, meta2, {214, 240, 236, 255}, true);

        // Album Track Progress Bar + Time + Up Next
        const float pb_x = lcd_x + 12.0f * s;
        const float pb_y = lcd_y + 100.0f * s;
        const float pb_w = lcd_w - 24.0f * s;
        const float pb_h = 9.0f * s;
        draw_bevel_box(p, pb_x, pb_y, pb_w, pb_h, std::max(1.0f, s),
                       {4, 18, 22, 250}, {8, 28, 34, 250},
                       {26, 72, 78, 220}, {102, 198, 188, 150});
        const uint32_t show_dur_ms = is_playing ? dur_ms : static_cast<uint32_t>(tr.duration_sec) * 1000u;
        const uint32_t show_el_ms  = is_playing ? std::min(el_ms, show_dur_ms) : 0u;
        float frac = (show_dur_ms > 0) ? std::clamp(static_cast<float>(show_el_ms) / static_cast<float>(show_dur_ms), 0.0f, 1.0f) : 0.0f;
        if (frac > 0.002f) {
            float fw = std::max(3.0f * s, (pb_w - 2.0f * s) * frac);
            p.grad_rect(pb_x + 1.0f * s, pb_y + 1.0f * s, fw, pb_h - 2.0f * s,
                        {68, 255, 224, 255}, {255, 218, 86, 255},
                        {20, 178, 148, 255}, {224, 148, 42, 255});
        }

        char tbuf[48];
        uint32_t el_s = show_el_ms / 1000u;
        uint32_t du_s = show_dur_ms / 1000u;
        std::snprintf(tbuf, sizeof(tbuf), "%u:%02u / %u:%02u", el_s / 60u, el_s % 60u, du_s / 60u, du_s % 60u);
        p.text(pb_x, pb_y + 14.0f * s, 11.5f * s, tbuf, {218, 246, 240, 255}, true);

        char nbuf[96];
        if (is_album) {
            int nxt = (show_idx + 1) % kJukeboxTrackCount;
            std::snprintf(nbuf, sizeof(nbuf), "UP NEXT: %02d. %s", nxt + 1, kJukeboxTracks[nxt].title);
        } else {
            std::snprintf(nbuf, sizeof(nbuf), "REPEAT: LOOPING TRACK #%02d", show_idx + 1);
        }
        float nw = p.measure_text(11.5f * s, nbuf);
        p.text(pb_x + pb_w - nw, pb_y + 14.0f * s, 11.5f * s, nbuf,
               is_album ? Color4{126, 250, 224, 255} : Color4{255, 218, 116, 255}, true);

        // Animated 24-Band Metallic LED Spectrum Equalizer (Exotic Magenta / Gold / Turquoise!)
        const float eq_x = lcd_x;
        const float eq_y = lcd_y + lcd_h + 10.0f * s;
        const float eq_w = lcd_w;
        const float eq_h = 56.0f * s;
        draw_bevel_box(p, eq_x, eq_y, eq_w, eq_h, std::max(1.0f, 1.4f * s),
                       {3, 14, 18, 248}, {6, 24, 28, 252},
                       {28, 76, 82, 225}, {110, 204, 194, 165});

        constexpr int kBars = 24;
        const float pad_eq = 10.0f * s;
        const float gap_eq = 3.0f * s;
        const float bar_w = (eq_w - 2.0f * pad_eq - (kBars - 1) * gap_eq) / static_cast<float>(kBars);
        const float max_bh = eq_h - 14.0f * s;
        const float tsec = static_cast<float>(ticks_ms) * 0.001f;
        for (int b = 0; b < kBars; ++b) {
            float bx_bar = eq_x + pad_eq + b * (bar_w + gap_eq);
            float level = 0.08f;
            if (is_playing) {
                float f1 = std::sin(tsec * (4.4f + b * 0.37f) + show_idx * 1.15f);
                float f2 = std::cos(tsec * (7.8f + b * 0.23f) - b * 0.42f);
                float env = 0.86f - 0.34f * std::fabs((b - 11.5f) / 11.5f);
                level = std::clamp((0.48f + 0.31f * f1 + 0.21f * f2) * env, 0.14f, 0.98f);
            }
            float bh_bar = max_bh * level;
            float by_bar = eq_y + eq_h - 7.0f * s - bh_bar;
            Color4 top_c = (level > 0.78f) ? Color4{255, 72, 142, 255}
                         : (level > 0.50f) ? Color4{255, 214, 68, 255}
                         : Color4{42, 246, 214, 255};
            Color4 bot_c = {12, 168, 138, 255};
            p.grad_rect(bx_bar, by_bar, bar_w, bh_bar, top_c, top_c, bot_c, bot_c);
            p.fill_rect(bx_bar, by_bar, bar_w, std::max(1.5f, 2.2f * s), {255, 252, 232, 240});
        }

        const float cy = eq_y + eq_h + 9.0f * s;
        const char* jb_ctrl = "ENTER: Play  |  P: Album  |  M: Mode  |  L/R: Skip  |  S: Stop";
        float jcw = p.measure_text(11.5f * s, jb_ctrl);
        p.text(eq_x + (eq_w - jcw) * 0.5f, cy, 11.5f * s, jb_ctrl,
               {208, 242, 236, 255}, true);
    }

    // ------------------------------------------------------------------------
    // PAGE 3: ABOUT THE GAME (4 ILLUSTRATED TABS)
    // ------------------------------------------------------------------------
    void render_about_page(const UiPainter& p, float bx, float by, float bw, float bh, float s) const {
        static const char* kAboutTabs[kAboutTabCount] = {
            "1. OVERVIEW & EXOTIC TOUR",
            "2. SOUNDTRACK & AUDIO",
            "3. ARCADE vs. N64",
            "4. HOW TO PLAY & CONTROLS",
        };

        const float sub_h = 34.0f * s;
        const float gap = 10.0f * s;
        const float sub_w = (bw - (kAboutTabCount - 1) * gap) / static_cast<float>(kAboutTabCount);
        for (int t = 0; t < kAboutTabCount; ++t) {
            float tx = bx + t * (sub_w + gap);
            bool active = (t == about_tab);
            if (active) {
                draw_selection_pill(p, tx, by, sub_w, sub_h, s);
            } else {
                draw_bevel_box(p, tx, by, sub_w, sub_h, std::max(1.0f, 1.3f * s),
                               {14, 58, 64, 234}, {7, 32, 38, 242},
                               {104, 198, 188, 168}, {4, 18, 22, 235});
            }
            float fsz = 12.5f * s;
            float tw = p.measure_text(fsz, kAboutTabs[t]);
            Color4 tc = active ? Color4{10, 18, 22, 255} : Color4{212, 246, 240, 255};
            p.text(tx + (sub_w - tw) * 0.5f, by + (sub_h - fsz) * 0.5f - 1.0f * s,
                   fsz, kAboutTabs[t], tc, !active);
        }

        const float cy = by + sub_h + 12.0f * s;
        const float ch = bh - sub_h - 12.0f * s;

        if (about_tab == 0) {
            // TAB 0: OVERVIEW & EXOTIC TOUR
            const float left_w = bw * 0.565f;
            const float right_x = bx + left_w + 16.0f * s;
            const float right_w = bw - left_w - 16.0f * s;
            draw_chrome_card(p, bx, cy, left_w, ch, s);

            float ty = cy + 16.0f * s;
            float lx = bx + 18.0f * s;
            p.text(lx, ty, 19.0f * s, "CRUIS'N EXOTICA (1999 ARCADE / 2000 N64)", {255, 224, 102, 255}, true);
            ty += 29.0f * s;
            p.fill_rect(lx, ty, left_w - 36.0f * s, std::max(1.0f, s), {92, 188, 178, 145});
            ty += 12.0f * s;

            static const char* kLines[] = {
                "The third chapter in Midway's legendary arcade trilogy (1999 arcade by",
                "Midway & Eugene Jarvis; expanded for Nintendo 64 in 2000 by Gratuitous",
                "Games Inc.), Cruis'n Exotica pushes arcade racing beyond Earth itself!",
                "",
                "12 EXOTIC WORLDS (36 TRACK SEGMENTS):",
                "Speed across Korea, underwater Atlantis, the Sahara, Hong Kong, icy",
                "Alaska, neon Las Vegas, India, Ireland, Holland, prehistoric Amazon",
                "(with dinosaurs!), Himalayan Tibet, and red-planet Mars!",
                "",
                "28 PLAYABLE VEHICLES & DRIVER PROFILES:",
                "Race 12 starter supercars & muscle machines plus 16 wild unlockable",
                "rides - Forklift, Hearse, Jet Car, Hovercraft, F1, Dragster & Rocket Sled!",
                "Earn mileage & rank upgrades on persistent 4Kbit EEPROM profiles.",
                "",
                "THIS STATIC RECOMPILATION (v1.03):",
                "Native C++ / OpenGL 3.3 Core recompilation with Hi-Res 640x480 support,",
                "4K UHD 16:9 widescreen, 4x MSAA, 60 FPS motion & live N_Audio jukebox!",
            };
            for (const char* line : kLines) {
                if (!line[0]) { ty += 8.0f * s; continue; }
                bool hdr = (std::strncmp(line, "12 EXOTIC", 9) == 0 ||
                            std::strncmp(line, "28 PLAYABLE", 11) == 0 ||
                            std::strncmp(line, "THIS STATIC", 11) == 0);
                p.text(lx, ty, hdr ? 14.0f * s : 13.0f * s, line,
                       hdr ? Color4{92, 248, 222, 255} : Color4{226, 244, 242, 255}, true);
                ty += (hdr ? 21.0f : 19.5f) * s;
            }

            draw_chrome_card(p, right_x, cy, right_w, ch, s);
            const float iw = right_w - 24.0f * s;
            const float ih_img = std::min(iw * (9.0f / 16.0f), (ch - 36.0f * s) * 0.5f);
            const float adj_w = ih_img * (16.0f / 9.0f);
            const float img_x = right_x + (right_w - adj_w) * 0.5f;
            draw_framed_image(p, 1, img_x, cy + 12.0f * s, adj_w, ih_img, s,
                              "Exotic Coastal & Mayan Highway Tribute Art");
            draw_framed_image(p, 3, img_x, cy + ch - 12.0f * s - ih_img, adj_w, ih_img, s,
                              p.has_live_race ? "Live Gameplay Screenshot (Auto-Captured)"
                                              : "Live Game Frame (Play a Race to Capture!)");
        } else if (about_tab == 1) {
            // TAB 1: SOUNDTRACK & AUDIO
            const float left_w = bw * 0.52f;
            const float right_x = bx + left_w + 16.0f * s;
            const float right_w = bw - left_w - 16.0f * s;
            draw_chrome_card(p, bx, cy, left_w, ch, s);

            float ty = cy + 16.0f * s;
            float lx = bx + 18.0f * s;
            p.text(lx, ty, 19.0f * s, "THE CRUIS'N EXOTICA SOUNDTRACK", {255, 224, 102, 255}, true);
            ty += 29.0f * s;
            p.fill_rect(lx, ty, left_w - 36.0f * s, std::max(1.0f, s), {92, 188, 178, 145});
            ty += 12.0f * s;

            static const char* kOstLines[] = {
                "SOUNDTRACK & AUDIO COMPOSERS:",
                "Cruis'n Exotica's high-energy electronic, funk, rave, and",
                "tropical radio soundtrack was produced for the Nintendo 64",
                "edition by Riptide Music (expanding Vince Pontarelli's",
                "arcade audio identity into 6 switchable in-race stations).",
                "",
                "N64 N_AUDIO & LIBMUS ENGINE:",
                "Unlike Cruis'n World's SSEQ driver, Cruis'n Exotica uses",
                "Nintendo's optimized N_Audio RSP microcode (n_aspMain) and",
                "libmus to stream 10 dynamic sample-banked tracks at 22 kHz.",
                "",
                "IN-RACE RADIO & LIVE JUKEBOX:",
                "Press the Music button mid-race to flip radio stations on",
                "the fly - or open the Music Player tab above to audition",
                "all 10 authentic N64 tracks with a 24-band live equalizer!",
            };
            for (const char* line : kOstLines) {
                if (!line[0]) { ty += 9.0f * s; continue; }
                bool hdr = (std::strncmp(line, "SOUNDTRACK", 10) == 0 ||
                            std::strncmp(line, "N64 N_AUDIO", 11) == 0 ||
                            std::strncmp(line, "IN-RACE", 7) == 0);
                p.text(lx, ty, hdr ? 14.0f * s : 13.0f * s, line,
                       hdr ? Color4{92, 248, 222, 255} : Color4{226, 244, 242, 255}, true);
                ty += (hdr ? 21.5f : 19.5f) * s;
            }

            draw_chrome_card(p, right_x, cy, right_w, ch, s);
            const float iw = right_w - 24.0f * s;
            const float ih_img = std::min(iw * (9.0f / 16.0f), 178.0f * s);
            const float adj_w = ih_img * (16.0f / 9.0f);
            draw_framed_image(p, 2, right_x + (right_w - adj_w) * 0.5f, cy + 12.0f * s, adj_w, ih_img, s,
                              "Riptide Music / N64 N_Audio 10-Track OST");

            float ty2 = cy + ih_img + 22.0f * s;
            p.text(right_x + 16.0f * s, ty2, 13.5f * s, "COMPLETE 10-TRACK DIRECTORY", {255, 220, 96, 255}, true);
            ty2 += 24.0f * s;
            const float col2_x = right_x + right_w * 0.51f;
            for (int i = 0; i < 5; ++i) {
                char lbuf[64], rbuf[64];
                std::snprintf(lbuf, sizeof(lbuf), "%02d. %s", i + 1, kJukeboxTracks[i].title);
                std::snprintf(rbuf, sizeof(rbuf), "%02d. %s", i + 6, kJukeboxTracks[i + 5].title);
                p.text(right_x + 16.0f * s, ty2 + i * 26.0f * s, 13.0f * s, lbuf, {222, 246, 242, 255}, true);
                p.text(col2_x,              ty2 + i * 26.0f * s, 13.0f * s, rbuf, {222, 246, 242, 255}, true);
            }
        } else if (about_tab == 2) {
            // TAB 2: ARCADE vs N64 vs RECOMP DIFFERENCES
            draw_chrome_card(p, bx, cy, bw, ch, s);
            p.text(bx + 18.0f * s, cy + 14.0f * s, 18.5f * s, "ARCADE (1999) vs. NINTENDO 64 (2000) vs. RECOMP v1.02",
                   {255, 224, 102, 255}, true);

            const float tx0 = bx + 16.0f * s;
            const float tw = bw - 32.0f * s;
            const float ty0 = cy + 46.0f * s;
            const float row_h = 34.0f * s;
            const float c0 = tx0 + 10.0f * s;
            const float c1 = tx0 + tw * 0.19f;
            const float c2 = tx0 + tw * 0.46f;
            const float c3 = tx0 + tw * 0.74f;

            p.grad_rect(tx0, ty0, tw, row_h,
                        {14, 78, 84, 252}, {10, 56, 66, 252},
                        {6, 36, 44, 252}, {10, 50, 58, 252});
            p.text(c0, ty0 + 9.0f * s, 13.0f * s, "FEATURE", {255, 224, 102, 255}, true);
            p.text(c1, ty0 + 9.0f * s, 13.0f * s, "1999 ARCADE (MIDWAY)", {150, 238, 228, 255}, true);
            p.text(c2, ty0 + 9.0f * s, 13.0f * s, "2000 N64 (GRATUITOUS)", {150, 238, 228, 255}, true);
            p.text(c3, ty0 + 9.0f * s, 13.0f * s, "RECOMP v1.02 (PC)", {116, 255, 198, 255}, true);

            struct DiffRow { const char* f; const char* arc; const char* n64; const char* rec; };
            static constexpr DiffRow kRows[7] = {
                {"Courses",      "12 Exotic Worlds",           "12 Worlds / 36 Segments!",    "All 36 in 16:9 Widescreen"},
                {"Vehicles",     "12 Playable Rides",          "28 Rides (12 + 16 Secret)",   "All 28 + Instant Unlock"},
                {"Game Modes",   "Arcade Single / Link Race",  "+ Freestyle, Circuit, Exotic","Full EEPROM Profiles + Modes"},
                {"Driver Ranks", "PIN-Code Arcade Tracking",   "8 Save Slots + Miles & Rank", "Persistent cruisn_exotica.eep"},
                {"Resolution",   "512x384 Voodoo2 Arcade",     "320x240 / 640x480 Exp. Pak",  "Up to 4K UHD + 4x MSAA"},
                {"Frame Rate",   "57 Hz 3dfx Arcade Hardware", "~20-30 FPS (Slow in Hi-Res)", "Silky 60 FPS Smooth GPU"},
                {"Soundtrack",   "Midway DCS Streamed Audio",  "10-Track N_Audio / Riptide",  "Live N_Audio + 10-Track Deck"},
            };

            for (int i = 0; i < 7; ++i) {
                float ry = ty0 + (i + 1) * row_h;
                p.fill_rect(tx0, ry, tw, row_h, (i % 2 == 0) ? Color4{8, 32, 38, 220} : Color4{12, 44, 50, 220});
                p.fill_rect(tx0, ry + row_h - 1.0f, tw, 1.0f, {70, 152, 144, 95});
                p.text(c0, ry + 9.0f * s, 13.0f * s, kRows[i].f,   {255, 220, 102, 255}, true);
                p.text(c1, ry + 9.0f * s, 12.5f * s, kRows[i].arc, {212, 238, 234, 255}, true);
                p.text(c2, ry + 9.0f * s, 12.5f * s, kRows[i].n64, {220, 246, 242, 255}, true);
                p.text(c3, ry + 9.0f * s, 12.5f * s, kRows[i].rec, {136, 252, 200, 255}, true);
            }

            const float bot_y = ty0 + 8 * row_h + 12.0f * s;
            const float bot_h = cy + ch - bot_y - 12.0f * s;
            const float thumb_w = bot_h * (16.0f / 9.0f);
            draw_framed_image(p, 1, tx0, bot_y, thumb_w, bot_h, s, nullptr);
            draw_framed_image(p, 2, tx0 + tw - thumb_w, bot_y, thumb_w, bot_h, s, nullptr);
            const float mid_x = tx0 + thumb_w + 20.0f * s;
            p.text(mid_x, bot_y + 6.0f * s, 14.5f * s, "EXPANSION PAK HI-RES UNLEASHED", {92, 248, 222, 255}, true);
            p.text(mid_x, bot_y + 29.0f * s, 12.5f * s,
                   "The N64 version packed 28 vehicles, 36 segments, Freestyle",
                   {226, 246, 242, 255}, true);
            p.text(mid_x, bot_y + 49.0f * s, 12.5f * s,
                   "Tricks & 640x480 Expansion Pak visuals - now running at",
                   {226, 246, 242, 255}, true);
            p.text(mid_x, bot_y + 69.0f * s, 12.5f * s,
                   "locked 60 FPS, 16:9 widescreen, 4x MSAA & crisp 4K UHD!",
                   {136, 252, 200, 255}, true);
        } else {
            // TAB 3: HOW TO PLAY, TRICKS & CONTROLS
            const float left_w = bw * 0.49f;
            const float right_x = bx + left_w + 16.0f * s;
            const float right_w = bw - left_w - 16.0f * s;

            draw_chrome_card(p, bx, cy, left_w, ch, s);
            float lx = bx + 18.0f * s;
            float ty = cy + 15.0f * s;
            p.text(lx, ty, 17.5f * s, "DRIVING, NITROS & STUNT TIPS", {255, 224, 102, 255}, true);
            ty += 27.0f * s;
            p.fill_rect(lx, ty, left_w - 36.0f * s, std::max(1.0f, s), {92, 188, 178, 145});
            ty += 10.0f * s;

            static const char* kTips[] = {
                "WHEELIE BOOST & NITRO (N2O):",
                "Double-tap Gas (Up / Space / A / RT) for a wheelie surge!",
                "Tap L / Q (or LB) to ignite earned Nitro boosts on straightaways.",
                "",
                "AERIAL STUNTS (+1s / +2s TIME BONUS):",
                "Double-tap Gas over hills & ramps for Super Flips (+1s),",
                "Mondo Rolls (+2s), and Giant Helis (+2s) to crush the clock!",
                "",
                "FREESTYLE TRICKS & EXOTIC MODE:",
                "Pull off hydraulic car tricks to earn extra Nitros, and try",
                "Wacky or Insane Exotic Mode for outrageous arcade chaos!",
                "",
                "UNLOCK ALL 12 WORLDS & 28 VEHICLES:",
                "Rack up career mileage and beat Challenge Tracks to unlock",
                "every world and secret vehicle - or toggle them instantly",
                "and safely anytime in the save-safe Unlockables tab!",
            };
            for (const char* line : kTips) {
                if (!line[0]) { ty += 7.0f * s; continue; }
                bool hdr = (line[std::strlen(line) - 1] == ':');
                p.text(lx, ty, hdr ? 13.5f * s : 12.5f * s, line,
                       hdr ? Color4{92, 248, 222, 255} : Color4{226, 244, 242, 255}, true);
                ty += (hdr ? 20.5f : 18.5f) * s;
            }

            draw_chrome_card(p, right_x, cy, right_w, ch, s);
            float rx = right_x + 16.0f * s;
            float rty = cy + 15.0f * s;
            p.text(rx, rty, 17.5f * s, "KEYBOARD & GAMEPAD CONTROLS", {255, 224, 102, 255}, true);
            rty += 30.0f * s;

            struct CtrlRow { const char* act; const char* kb; const char* pad; };
            static constexpr CtrlRow kCtrls[9] = {
                {"Steer",              "Arrows / WASD",   "Left Stick / D-Pad"},
                {"Gas / Wheelie (2x)", "Up / Space / Z",  "A / RT"},
                {"Brake / Reverse",    "Down / X",        "B / X / LT"},
                {"Nitro Boost / Horn", "Q / E",           "LB / RB"},
                {"Change Camera",      "Shift",           "Y"},
                {"In-Race Radio",      "C / V",           "C-Up / C-Down"},
                {"Start / Pause",      "Enter",           "Start"},
                {"Recomp Menu",        "F1 / Esc",        "Back + Start"},
                {"Fullscreen / Shot",  "F11 / F12",       "Alt+Enter"},
            };

            const float cw = right_w - 32.0f * s;
            const float rh = 25.0f * s;
            p.grad_rect(rx, rty, cw, rh, {14, 78, 84, 248}, {10, 54, 62, 248}, {6, 34, 40, 248}, {10, 48, 56, 248});
            p.text(rx + 8.0f * s,      rty + 5.0f * s, 12.0f * s, "ACTION",   {255, 224, 102, 255}, true);
            p.text(rx + cw * 0.42f,    rty + 5.0f * s, 12.0f * s, "KEYBOARD", {148, 242, 230, 255}, true);
            p.text(rx + cw * 0.72f,    rty + 5.0f * s, 12.0f * s, "GAMEPAD",  {148, 242, 230, 255}, true);

            for (int i = 0; i < 9; ++i) {
                float y = rty + (i + 1) * rh;
                p.fill_rect(rx, y, cw, rh, (i % 2 == 0) ? Color4{7, 30, 36, 220} : Color4{11, 42, 48, 220});
                p.text(rx + 8.0f * s,   y + 5.0f * s, 12.0f * s, kCtrls[i].act, {236, 250, 248, 255}, true);
                p.text(rx + cw * 0.42f, y + 5.0f * s, 12.0f * s, kCtrls[i].kb,  {255, 218, 104, 255}, true);
                p.text(rx + cw * 0.72f, y + 5.0f * s, 12.0f * s, kCtrls[i].pad, {136, 252, 200, 255}, true);
            }

            const float f_y = rty + 10.0f * rh + 10.0f * s;
            const float f_h = cy + ch - f_y - 12.0f * s;
            const float f_w = std::min(cw, f_h * (16.0f / 9.0f));
            draw_framed_image(p, 3, rx + (cw - f_w) * 0.5f, f_y, f_w, f_h, s,
                              p.has_live_race ? "Live Race Preview" : "Exotic Racing Preview");
        }
    }
};

inline MenuState g_menu{};

}  // namespace qol
