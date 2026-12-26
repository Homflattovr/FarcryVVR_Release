#include "FarCry5VodkaStyle.h"
// Grappling hook: the rope's pad (grapplepad) and fireready's cone (firereadycone). See FarCry5Grapple.h (author 6 Dec 2026).
#include "FarCry5Grapple.h"
#include "FarCry5Lua.h"

#include <imgui.h>
#include <spdlog/spdlog.h>

#include <glm/geometric.hpp>
#include <glm/trigonometric.hpp>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <istream>
#include <mutex>
#include <string>

namespace fc5::grapple
{
    namespace
    {
        using clock = std::chrono::steady_clock;

        constexpr int   kStanceRope = 3;       // GetPawnStance while hanging on the grapple's rope (09:54:19-29 log; never seen otherwise)
        constexpr float kStickDead  = 0.30f;   // the right stick's Y past this climbs
        constexpr int   kLearnMs    = 600;     // a trigger sent alone this long ...
        constexpr float kLearnM     = 0.40f;   // ... that moved the camera this far up or down: one reading
        constexpr int   kLearnAgree = 2;       // readings in a row that agree before the climb direction changes

        std::atomic<bool>  g_on{ true };
        std::atomic<bool>  g_up_rt{ false };   // grappleup: true when RT climbs up (default LT up, RT down)
        std::atomic<bool>  g_log{ true };
        std::atomic<float> g_cone{ 40.0f };    // firereadycone (deg, 0 = off)
        std::atomic<bool>  g_rope{ false };
        std::atomic<float> g_cam_z{ 0.0f };
        std::atomic<int64_t> g_cam_t{ 0 };     // ms of the last height

        std::mutex        g_mtx;   // the state below (both pad pollers come here)
        bool              g_was{ false };
        clock::time_point g_t0{}, g_last_poll{};
        int               g_said{ 0 };
        int               g_climb_ms[2]{};   // ms sent up / down this hang
        int               g_lets{ 0 };
        bool              g_b_was{ false };
        int               g_trig_was{ 0 };   // 0 none, 1 RT alone, 2 LT alone
        clock::time_point g_trig_t{};
        float             g_trig_z{ 0.0f };
        int               g_agree{ 0 };
        bool              g_agree_rt{ false };
        float             g_z_start{ 0.0f };

        // fireready's cone (render thread only).
        bool g_cone_in{ true };
        int  g_cone_said{ 0 };

        int64_t ms_now() { return std::chrono::duration_cast<std::chrono::milliseconds>(clock::now().time_since_epoch()).count(); }
        bool    say() { return g_log.load() && g_said < 80 && ++g_said; }
    }

    bool on() { return g_on.load(); }
    bool on_rope() { return g_rope.load(); }

    void note_cam_z(float z)
    {
        g_cam_z = z;
        g_cam_t = ms_now();
    }

    Out poll(const In& in)
    {
        Out out{};
        std::lock_guard _{ g_mtx };
        const auto now     = clock::now();
        const int  stance  = in.allowed ? fc5::lua::pawn_stance() : -1;
        const bool rope    = g_on.load() && in.allowed && stance == kStanceRope;
        const bool cam_ok  = ms_now() - g_cam_t.load() < 250;
        const float cam_z  = g_cam_z.load();
        g_rope             = rope;
        if (rope != g_was) {
            g_was = rope;
            if (rope) {
                g_t0 = now;
                g_climb_ms[0] = g_climb_ms[1] = 0;
                g_lets       = 0;
                g_trig_was   = 0;
                g_agree      = 0;
                g_z_start    = cam_z;
                if (say())
                    spdlog::info("[Grapple] on the rope (the game's stance 3): triggers = the game's RT / LT ({} climbs up), right stick up / down climbs, "
                                 "left stick swings, left X lets go (B); the game's aim follows the head",
                                 g_up_rt.load() ? "RT" : "LT");
            } else if (say()) {
                spdlog::info("[Grapple] off the rope after {:.1f} s (stance now {}): climbed up {:.1f} s, down {:.1f} s, left X let go {} times; the camera {:+.2f} m "
                             "from where it caught",
                             std::chrono::duration<float>(now - g_t0).count(), stance, g_climb_ms[0] / 1000.0f, g_climb_ms[1] / 1000.0f, g_lets,
                             cam_ok ? cam_z - g_z_start : 0.0f);
            }
        }
        const int dt_ms = (int)std::clamp<int64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(now - g_last_poll).count(), 0, 100);
        g_last_poll     = now;
        if (!rope) {
            g_b_was = false;
            return out;
        }
        out.active = true;
        // The stick: up climbs up, down climbs down, the further the faster (past the dead zone).
        const bool  up_rt = g_up_rt.load();
        const float sy    = in.rsy;
        const float push  = std::abs(sy) > kStickDead ? std::min(1.0f, (std::abs(sy) - kStickDead) / (1.0f - kStickDead)) : 0.0f;
        const uint8_t sv  = (uint8_t)std::lround(push * 255.0f);
        uint8_t rt = in.rtrig ? 255 : 0, lt = in.ltrig ? 255 : 0;
        if (sv > 0) {
            const bool want_rt = (sy > 0.0f) == up_rt;
            if (want_rt) rt = std::max(rt, sv);
            else lt = std::max(lt, sv);
        }
        // Both held: nothing (the game would take RT less LT anyway).
        out.rt = rt;
        out.lt = lt;
        const bool rt_on = rt > 128, lt_on = lt > 128;
        if (rt_on != lt_on) g_climb_ms[(rt_on == up_rt) ? 0 : 1] += dt_ms;
        // Learning which trigger climbs up: one sent alone for kLearnMs, the camera's height before and after.
        const int which = rt_on && !lt_on ? 1 : lt_on && !rt_on ? 2 : 0;
        if (which != g_trig_was || !cam_ok) {
            g_trig_was = cam_ok ? which : 0;
            g_trig_t   = now;
            g_trig_z   = cam_z;
        } else if (which != 0 && now - g_trig_t >= std::chrono::milliseconds(kLearnMs)) {
            const float dz = cam_z - g_trig_z;
            if (std::abs(dz) >= kLearnM) {
                const bool rt_up = (which == 1) == (dz > 0.0f);
                g_agree          = (g_agree > 0 && g_agree_rt == rt_up) ? g_agree + 1 : 1;
                g_agree_rt       = rt_up;
                if (g_agree >= kLearnAgree && rt_up != g_up_rt.load()) {
                    g_up_rt = rt_up;
                    if (g_log.load())
                        spdlog::info("[Grapple] learnt: {} climbs up ({} sent {:.1f} s moved the camera {:+.2f} m, {} readings agree): the right stick follows "
                                     "(grappleup {} for this session)",
                                     rt_up ? "RT" : "LT", which == 1 ? "RT" : "LT", kLearnMs / 1000.0f, dz, g_agree, rt_up ? "rt" : "lt");
                }
            }
            g_trig_t = now;
            g_trig_z = cam_z;
        }
        // Left X: let go (pad B), held while pressed.
        out.b = in.left_x;
        if (in.left_x && !g_b_was) {
            ++g_lets;
            if (say()) spdlog::info("[Grapple] left X: let go of the rope (pad B)");
        }
        g_b_was = in.left_x;
        return out;
    }

    bool ready_cone_ok(const glm::vec3& aim, const glm::vec3& head)
    {
        const float cone = g_cone.load();
        if (cone <= 0.0f) {
            g_cone_in = true;
            return true;
        }
        const float la = glm::length(aim), lh = glm::length(head);
        if (la < 1e-4f || lh < 1e-4f) return g_cone_in;
        const float deg = glm::degrees(std::acos(std::clamp(glm::dot(aim / la, head / lh), -1.0f, 1.0f)));
        const bool  in  = g_cone_in ? deg <= cone + 10.0f : deg <= cone;
        if (in != g_cone_in) {
            g_cone_in = in;
            if (g_cone_said < 60) {
                ++g_cone_said;
                spdlog::info("[Grapple] firereadycone: the barrel {:.0f} deg from where the head looks: the game's aim {}", deg,
                             in ? "back on the barrel (weapon raised)" : "follows the head (weapon lowered; the trigger still turns it onto the barrel)");
            }
        }
        return g_cone_in;
    }

    bool command(const std::string& cmd, const std::string& arg, float fv, std::istream&, bool& persist)
    {
        const bool flag = arg.empty() || arg == "on" || arg == "1" || arg == "true";
        if (cmd == "grapplepad") {
            g_on    = flag;
            persist = true;
            spdlog::info("[Grapple] grapplepad {}", flag ? "on: on the rope the triggers climb, the right stick climbs, left X lets go"
                                                          : "off: the rope gets the on-foot buttons, as before");
            return true;
        }
        if (cmd == "grappleup") {
            g_up_rt = arg == "rt";
            persist = true;
            spdlog::info("[Grapple] grappleup {}: {} climbs up the rope (the right stick up sends it)", g_up_rt.load() ? "rt" : "lt", g_up_rt.load() ? "RT" : "LT");
            return true;
        }
        if (cmd == "grapplelog") {
            g_log   = flag;
            persist = false;
            return true;
        }
        if (cmd == "firereadycone") {
            g_cone  = std::clamp(fv, 0.0f, 180.0f);
            persist = true;
            spdlog::info("[Grapple] firereadycone {:.0f}{}", g_cone.load(), g_cone.load() <= 0.0f ? " (off: fireready keeps the aim on the barrel wherever it points)" : " deg");
            return true;
        }
        return false;
    }

    void draw_menu(std::string& cmds, const std::function<void(const char*)>& hint)
    {
        bool gp = g_on.load();
        if (fc5::vodka::toggle("Grappling hook: triggers and right stick climb the rope, left X lets go##grapplepad", &gp)) cmds += gp ? "grapplepad on\n" : "grapplepad off\n";
        hint("Hanging on the grapple's rope: the triggers and the right stick (up / down) climb, the left stick swings, left X lets go. The right stick no "
             "longer jumps or crouches there (crouch let go of the rope). Off: the on-foot buttons, as before.");
        if (gp) {
            bool up_rt = g_up_rt.load();
            ImGui::Indent();
            if (fc5::vodka::toggle("Right trigger climbs up (off: the left trigger climbs up)##grappleup", &up_rt)) cmds += up_rt ? "grappleup rt\n" : "grappleup lt\n";
            hint("Which trigger the right stick's up sends. The mod also learns it on the rope from which way the view moves.");
            ImGui::Unindent();
        }
        float cone = g_cone.load();
        if (fc5::vodka::slider("Weapon raised within (deg): the game aims with the gun, else with the eyes##firereadycone", &cone, 0.0f, 90.0f, "%.0f")) {
            cmds += "firereadycone " + std::to_string((int)std::lround(cone)) + "\n";
        }
        hint("With a weapon in hand the game aims where the gun points, so it is ready to fire. Held lower or further to the side than this from where you "
             "look, the game aims with your eyes instead, so prompts you look at (the grappling hook's anchor, loot, doors) show. The trigger still fires "
             "where the gun points. 0: always the gun (as before).");
    }
}
