#include "FarCry5VodkaStyle.h"
// fishing (see FarCry5Fishing.h; author 27 Nov 2026): the game's fishing rod with motion controls. The reel (pad LT) from the left trigger or a
// cranking hand, the cast (pad RT) from a flick of the rod, and the aim loop's fight state (FarCry5Stereo::motion_post_present).
#include "FarCry5Fishing.h"
#include "FarCry5GameWeapon.h"
#include "FarCry5Gesture.h"

#include <glm/gtc/constants.hpp>
#include <imgui.h>
#include <spdlog/spdlog.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <istream>
#include <mutex>
#include <string>
#include <type_traits>
#include <vector>

namespace fc5::fishing
{
namespace
{
    using clock = std::chrono::steady_clock;

    constexpr int   kRod   = gesture::kWeaponHand;   // the hand on the rod
    constexpr int   kCrank = gesture::kOtherHand;    // the hand on the reel's crank
    constexpr int   kRodClass = 18;                  // selWeaponClass of Weapons/FishingRods/* (FarCry5WeaponTable.h)
    constexpr float kSampleS  = 0.008f;              // the kinematics move on at most every 8 ms (two pollers come here)
    constexpr float kGapS     = 0.25f;               // no poll this long: the kinematics start over
    constexpr float kRateTau  = 0.03f;               // the rod's pitch rate smoothing (s)
    constexpr float kVelTau   = 0.03f;               // the cranking hand's velocity smoothing (s)
    constexpr float kCrankTau = 0.25f;               // its turn rate smoothing (s)
    constexpr float kCrankMinSpeed = 0.10f;          // m/s: slower than this the hand's direction says nothing
    constexpr float kStillDegS = 60.0f;              // deg/s: the rod held still (a strike's end)
    constexpr int   kMinRtMs   = 120;                // a flick's RT is held at least this long, so the game's poll sees it
    constexpr int   kCooldownMs = 300;               // after a flick's RT is let go, no new one this long
    constexpr int   kCrankOffMs = 150;               // under the stop rate this long: the crank stops reeling

    std::atomic<bool>  g_on{ true };
    std::atomic<bool>  g_reel_trig{ true };
    std::atomic<bool>  g_crank{ true };
    std::atomic<float> g_crank_rev{ 0.6f };
    std::atomic<float> g_reel_zone{ 0.60f };   // 0.45 until 28 Nov: the author's crank stopped at 0.46-0.47 m
    std::atomic<bool>  g_cast{ true };
    std::atomic<float> g_flick_up{ 250.0f };
    std::atomic<float> g_flick_down{ 300.0f };
    std::atomic<int>   g_cast_ms{ 0 };
    std::atomic<int>   g_strike_ms{ 350 };
    std::atomic<int>   g_cast_max{ 2500 };
    std::atomic<bool>  g_fight{ true };
    std::atomic<int>   g_fight_sends{ 12 };
    std::atomic<float> g_stick_deg{ 25.0f };
    std::atomic<float> g_stick_dead{ 3.0f };
    std::atomic<bool>  g_log{ true };
    // fishaimcalm, fishlinealign (author 28 Nov; see FarCry5Fishing.h)
    std::atomic<bool>  g_aim_calm{ true };
    std::atomic<int>   g_aim_smooth_ms{ 150 };
    std::atomic<float> g_aim_hold{ 1.5f };
    std::atomic<float> g_aim_max{ 2.0f };
    std::atomic<int>   g_line_ms{ 500 };
    // fishrodhold, fishrodpitch, fishlinefix, fishlinecounts (round 4; see FarCry5Fishing.h)
    std::atomic<bool>  g_rod_hold{ true };
    std::atomic<float> g_rod_pitch{ 15.0f };
    std::atomic<bool>  g_line_fix{ true };
    std::mutex            g_line_mtx;
    std::vector<uint32_t> g_line_counts{ 3465u };
    // fishcastaim, fishlineanchor (round 5; see FarCry5Fishing.h)
    std::atomic<bool>  g_cast_aim{ true };
    std::atomic<bool>  g_move_glyph{ true };   // fishmoveglyph (see FarCry5Fishing.h)
    std::atomic<bool>  g_line_find{ true };    // fishlinefind (see FarCry5Fishing.h)
    std::atomic<bool>  g_line_anchor{ true };
    std::atomic<int64_t> g_busy_until{ 0 };   // casting(): steady_clock ms until which a cast or strike is under way

    std::atomic<bool>  g_in_hand{ false };
    std::atomic<bool>  g_in_fight{ false };
    std::atomic<bool>  g_fight_buzz{ false };

    enum class Cast : int { Idle = 0, Back, Release, Cooldown };
    const char* cast_name(Cast c)
    {
        switch (c) {
        case Cast::Idle: return "idle";
        case Cast::Back: return "flicked back (RT held)";
        case Cast::Release: return "letting RT go (a forward flick: the cast; or a strike)";
        default: return "cooldown";
        }
    }

    std::mutex        g_mtx;   // everything below (both pad pollers come here)
    bool              g_was_active{ false };
    clock::time_point g_last_t{};
    bool              g_have{ false };
    glm::mat3         g_prev_rot{ 1.0f };
    float             g_pitch_rate{ 0.0f };   // deg/s about the rod controller's x: + tip going up / back, - down / forward
    glm::vec3         g_prev_other{ 0.0f };
    bool              g_other_have{ false };
    glm::vec3         g_vel{ 0.0f }, g_prev_vel{ 0.0f };
    bool              g_prev_vel_ok{ false };
    glm::vec3         g_axis{ 0.0f };         // the crank's turning axis (cross products averaged)
    float             g_crank_rate{ 0.0f };   // rad/s about it, smoothed
    float             g_crank_turned{ 0.0f }; // rad since the last tick buzz
    bool              g_cranking{ false };
    clock::time_point g_crank_low_since{};
    bool              g_crank_low{ false };
    Cast              g_cast_st{ Cast::Idle };
    clock::time_point g_cast_t{}, g_motion_t{}, g_release_at{}, g_cool_until{};
    bool              g_out_rt{ false };
    bool              g_lt_was{ false };
    // the 5 s summary
    clock::time_point g_sum_t{};
    int               g_sum_polls{ 0 }, g_sum_lt{ 0 }, g_sum_crank{ 0 }, g_sum_rt{ 0 }, g_casts{ 0 }, g_strikes{ 0 };
    float             g_sum_rate_max{ 0.0f }, g_sum_crank_max{ 0.0f };
    int               g_said{ 0 };

    bool say() { return g_log.load() && g_said < 400 && ++g_said; }

    float ema(float dt, float tau) { return 1.0f - std::exp(-dt / tau); }

    void buzz(Out& out, int hand, float amp, float s)
    {
        if (amp > out.buzz[hand]) {
            out.buzz[hand]   = amp;
            out.buzz_s[hand] = s;
        }
    }

    void reset_kinematics()
    {
        g_have = g_other_have = g_prev_vel_ok = false;
        g_pitch_rate = g_crank_rate = g_crank_turned = 0.0f;
        g_vel = g_prev_vel = g_axis = glm::vec3{ 0.0f };
        g_cranking = g_crank_low = false;
    }

    // The rod's pitch rate (deg/s) about its controller's own x axis from two poses: + when the tip (-z) turns towards +y. About the
    // controller's axis rather than from the tip's height, so a back cast past straight up still counts as going back.
    float pitch_rate(const glm::mat3& prev, const glm::mat3& now, float dt)
    {
        const glm::mat3 r  = glm::transpose(prev) * now;   // now in the previous axes
        const float     wx = 0.5f * (r[1][2] - r[2][1]);    // sin(angle) * axis.x (glm: m[col][row])
        return glm::degrees(std::asin(std::clamp(wx, -1.0f, 1.0f))) / dt;
    }
}

bool on() { return g_on.load(); }
bool reel_trigger() { return g_reel_trig.load(); }
bool rod_in_hand() { return g_in_hand.load(); }
bool fight_on() { return g_fight.load(); }
int  fight_sends() { return std::clamp(g_fight_sends.load(), 4, 120); }
float stick_deg() { return std::clamp(g_stick_deg.load(), 3.0f, 90.0f); }
float stick_dead() { return std::clamp(g_stick_dead.load(), 0.0f, 20.0f); }
bool in_fight() { return g_in_fight.load(); }
bool  aim_calm() { return g_aim_calm.load(); }
int   aim_smooth_ms() { return std::clamp(g_aim_smooth_ms.load(), 0, 1000); }
float aim_hold_deg() { return std::clamp(g_aim_hold.load(), 0.0f, 10.0f); }
float aim_max_deg() { return std::clamp(g_aim_max.load(), 0.2f, 30.0f); }
bool  line_align() { return false; }   // fishlinealign: retired (round 4)
bool  rod_hold() { return g_rod_hold.load(); }
float rod_pitch_deg() { return std::clamp(g_rod_pitch.load(), -45.0f, 80.0f); }
bool  line_fix() { return g_line_fix.load(); }
bool  line_count(uint32_t count)
{
    std::lock_guard _{ g_line_mtx };
    return std::find(g_line_counts.begin(), g_line_counts.end(), count) != g_line_counts.end();
}
bool  cast_aim() { return g_cast_aim.load(); }
bool  move_glyph() { return g_move_glyph.load(); }
bool  line_find() { return g_line_find.load(); }
bool  line_anchor() { return g_line_anchor.load(); }
int   line_ms() { return std::clamp(g_line_ms.load(), 0, 5000); }
bool  casting()
{
    const int64_t ms = std::chrono::duration_cast<std::chrono::milliseconds>(clock::now().time_since_epoch()).count();
    return ms < g_busy_until.load();
}

bool is_rod(uint32_t sig)
{
    if (sig == 0) return false;
    const auto* w = fc5::gameweapon::info(sig);
    return w && w->cls == kRodClass;
}

void note_fight(bool on, const char* why)
{
    if (on == g_in_fight.exchange(on)) return;
    if (on) g_fight_buzz = true;
    if (g_log.load())
        spdlog::info("[Fish] fight {}: {}", on ? "on (the game camera holds still: the right stick from the rod's pointing, mouse sends stopped)"
                                                : "over (mouse aim again)", why ? why : "");
}

void update(const In& in, Out& out)
{
    out = Out{};
    std::lock_guard _{ g_mtx };
    const auto now = clock::now();
    g_in_hand = in.active;
    if (in.active != g_was_active) {
        g_was_active = in.active;
        if (g_log.load())
            spdlog::info("[Fish] {}", in.active ? fmt::format("a fishing rod in the hands (weapon {}): left trigger {}, crank {}, flick cast {}, fight stick {}", in.sig,
                                                              g_reel_trig.load() ? "reels (LT)" : "as before", g_crank.load() ? "reels" : "off",
                                                              g_cast.load() ? "on" : "off", g_fight.load() ? "on" : "off")
                                                : "no fishing rod in the hands any more (or slung, a vehicle, a menu): the controls as before");
        reset_kinematics();
        g_cast_st = Cast::Idle;
        g_out_rt  = false;
        g_lt_was  = false;
        g_sum_t   = now;
        g_sum_polls = g_sum_lt = g_sum_crank = g_sum_rt = 0;
        g_sum_rate_max = g_sum_crank_max = 0.0f;
        if (!in.active) note_fight(false, "the rod is no longer in the hands");
    }
    if (!in.active) return;
    out.active = true;

    const float dt_raw = g_have ? std::chrono::duration<float>(now - g_last_t).count() : 0.0f;
    if (g_have && dt_raw > kGapS) reset_kinematics();
    const bool step = !g_have || dt_raw >= kSampleS;
    if (step) {
        const float dt = g_have ? dt_raw : 0.0f;
        // The rod.
        if (in.rod_ok) {
            if (g_have && dt > 0.0f) g_pitch_rate += ema(dt, kRateTau) * (pitch_rate(g_prev_rot, in.rod_rot, dt) - g_pitch_rate);
            g_prev_rot = in.rod_rot;
        } else {
            g_pitch_rate = 0.0f;
        }
        // The crank: the other hand's velocity turning steadily about one axis.
        if (in.other_ok && g_other_have && dt > 0.0f) {
            const glm::vec3 v = (in.other_pos - g_prev_other) / dt;
            g_vel += ema(dt, kVelTau) * (v - g_vel);
            const float sp = glm::length(g_vel), sp_prev = glm::length(g_prev_vel);
            float       signed_ang = 0.0f;
            if (g_prev_vel_ok && sp > kCrankMinSpeed && sp_prev > kCrankMinSpeed) {
                const glm::vec3 a = g_prev_vel / sp_prev, b = g_vel / sp;
                const glm::vec3 c = glm::cross(a, b);
                const float     s = glm::length(c);
                const float     ang = std::atan2(s, glm::dot(a, b));
                if (s > 1e-4f) {
                    const glm::vec3 ax = c / s;
                    if (glm::length(g_axis) < 1e-3f) g_axis = ax * ang;
                    signed_ang = glm::dot(ax, g_axis) >= 0.0f ? ang : -ang;
                    g_axis     = 0.85f * g_axis + 0.15f * ax * signed_ang;
                }
            }
            g_crank_rate += ema(dt, kCrankTau) * (signed_ang / dt - g_crank_rate);
            g_prev_vel    = g_vel;
            g_prev_vel_ok = true;
            if (signed_ang > 0.0f) g_crank_turned += signed_ang;
        } else if (!in.other_ok) {
            g_prev_vel_ok = false;
            g_crank_rate  = 0.0f;
        }
        if (in.other_ok) {
            g_prev_other = in.other_pos;
            g_other_have = true;
        }
        g_have   = true;
        g_last_t = now;
    }

    // Reel: the left trigger, or the crank turning near the rod hand.
    const float rev  = std::max(0.0f, g_crank_rate) / glm::two_pi<float>();
    const bool  in_zone = in.other_ok && in.rod_ok && glm::length(in.other_pos - in.rod_pos) <= std::clamp(g_reel_zone.load(), 0.1f, 1.5f);
    const float on_r = std::clamp(g_crank_rev.load(), 0.2f, 5.0f);
    const bool  was_cranking = g_cranking;
    if (!g_crank.load() || !in_zone) {
        g_cranking = false;
    } else if (!g_cranking) {
        if (rev >= on_r) {
            g_cranking  = true;
            g_crank_low = false;
        }
    } else if (rev < 0.6f * on_r) {
        if (!g_crank_low) {
            g_crank_low       = true;
            g_crank_low_since = now;
        } else if (now - g_crank_low_since >= std::chrono::milliseconds(kCrankOffMs)) {
            g_cranking = false;
        }
    } else {
        g_crank_low = false;
    }
    if (g_cranking != was_cranking && say())
        spdlog::info("[Fish] crank {} ({:.2f} turns/s, the hands {:.2f} m apart)", g_cranking ? "turning: reels (LT)" : "stopped", rev,
                     in.other_ok && in.rod_ok ? glm::length(in.other_pos - in.rod_pos) : -1.0f);
    if (g_cranking && g_crank_turned >= glm::two_pi<float>()) {   // a light tick on the cranking hand at each turn
        g_crank_turned = 0.0f;
        buzz(out, kCrank, 0.15f, 0.02f);
    }
    if (!g_cranking) g_crank_turned = 0.0f;
    out.ltrig_taken = g_reel_trig.load();
    out.lt          = (g_reel_trig.load() && in.ltrig) || g_cranking;
    if (out.lt != g_lt_was) {
        g_lt_was = out.lt;
        if (say()) spdlog::info("[Fish] reel {} ({})", out.lt ? "on (LT held)" : "off", g_cranking ? "the crank" : in.ltrig ? "the left trigger" : "-");
    }

    // Cast: a flick back holds RT, a flick forward lets it go. The trigger itself owns RT while held.
    const float up = std::max(30.0f, g_flick_up.load()), down = std::max(30.0f, g_flick_down.load());
    const Cast  cast_was = g_cast_st;
    if (!g_cast.load() || in.rtrig || !in.rod_ok) {
        if (g_cast_st == Cast::Back || g_cast_st == Cast::Release) g_cool_until = now + std::chrono::milliseconds(kCooldownMs);
        g_cast_st = g_cast_st == Cast::Idle ? Cast::Idle : Cast::Cooldown;
        g_out_rt  = false;
    }
    switch (g_cast_st) {
    case Cast::Idle:
        if (g_cast.load() && !in.rtrig && in.rod_ok && g_pitch_rate > up) {
            g_cast_st  = Cast::Back;
            g_cast_t   = now;
            g_motion_t = now;
            g_out_rt   = true;
        }
        break;
    case Cast::Back: {
        const auto held = now - g_cast_t;
        if (g_pitch_rate < -down) {
            g_cast_st    = Cast::Release;
            g_release_at = g_cast_t + std::chrono::milliseconds(std::max(kMinRtMs, std::clamp(g_cast_ms.load(), 0, 3000)));
            ++g_casts;
            buzz(out, kRod, 0.5f, 0.08f);
        } else if (held > std::chrono::milliseconds(std::clamp(g_cast_max.load(), 300, 10000))) {
            g_cast_st    = Cast::Release;
            g_release_at = now;
            if (say()) spdlog::info("[Fish] cast: RT held {} ms by the flick back with no forward flick: let go (fishcastmax)", g_cast_max.load());
        } else {
            if (std::abs(g_pitch_rate) >= kStillDegS) g_motion_t = now;
            if (now - g_motion_t >= std::chrono::milliseconds(std::clamp(g_strike_ms.load(), 100, 3000)) && held >= std::chrono::milliseconds(kMinRtMs)) {
                g_cast_st    = Cast::Release;
                g_release_at = now;
                ++g_strikes;
                buzz(out, kRod, 0.35f, 0.05f);
                if (say()) spdlog::info("[Fish] strike: a flick back and the rod still {} ms: RT let go after {} ms (a hook set, no cast)", g_strike_ms.load(),
                                        std::chrono::duration_cast<std::chrono::milliseconds>(held).count());
            }
        }
        break;
    }
    case Cast::Release:
        if (now >= g_release_at) {
            g_cast_st    = Cast::Cooldown;
            g_cool_until = now + std::chrono::milliseconds(kCooldownMs);
            g_out_rt     = false;
        }
        break;
    case Cast::Cooldown:
        g_out_rt = false;
        if (now >= g_cool_until) g_cast_st = Cast::Idle;
        break;
    }
    if (g_cast_st != cast_was && say())
        spdlog::info("[Fish] cast: {} -> {} (rod pitch rate {:+.0f} deg/s, RT {} ms so far)", cast_name(cast_was), cast_name(g_cast_st), g_pitch_rate,
                     g_cast_st == Cast::Idle || g_cast_st == Cast::Back ? 0 : std::chrono::duration_cast<std::chrono::milliseconds>(now - g_cast_t).count());
    out.rt = g_out_rt;
    // casting(): a cast or strike under way (the flick's states, or RT held by hand or by the flick), and 600 ms after: fishlinealign holds the
    // game's rod pose it follows meanwhile (the cast's swing is the game's animation, not where the rod is held).
    if (g_cast_st != Cast::Idle || g_out_rt || in.rtrig)
        g_busy_until = std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()).count() + 600;

    if (g_fight_buzz.exchange(false)) buzz(out, kRod, 0.8f, 0.25f);   // the aim loop's fight began: a fish is on

    // Every 5 s with the rod in the hands.
    ++g_sum_polls;
    if (out.lt) ++g_sum_lt;
    if (g_cranking) ++g_sum_crank;
    if (out.rt || in.rtrig) ++g_sum_rt;
    g_sum_rate_max  = std::max(g_sum_rate_max, std::abs(g_pitch_rate));
    g_sum_crank_max = std::max(g_sum_crank_max, rev);
    if (now - g_sum_t >= std::chrono::seconds(5)) {
        if (g_log.load() && g_sum_polls > 0)
            spdlog::info("[Fish] last 5 s with the rod: {} polls, LT held {:.0f} % (crank {:.0f} %), RT held {:.0f} %, rod pitch rate max {:.0f} deg/s, crank max "
                         "{:.2f} turns/s, {} casts and {} strikes so far, fight {}", g_sum_polls, 100.0f * g_sum_lt / g_sum_polls, 100.0f * g_sum_crank / g_sum_polls,
                         100.0f * g_sum_rt / g_sum_polls, g_sum_rate_max, g_sum_crank_max, g_casts, g_strikes, g_in_fight.load() ? "on" : "off");
        g_sum_t     = now;
        g_sum_polls = g_sum_lt = g_sum_crank = g_sum_rt = 0;
        g_sum_rate_max = g_sum_crank_max = 0.0f;
    }
}

bool command(const std::string& cmd, const std::string& arg, float fv, std::istream& rest, bool& persist)
{
    (void)rest;
    if (cmd.rfind("fish", 0) != 0) return false;
    const bool on_arg = arg.empty() || arg == "on" || arg == "1" || arg == "true";
    auto       flag   = [&](std::atomic<bool>& v, const char* what) {
        v       = on_arg;
        persist = true;
        spdlog::info("[Fish] {} {}", cmd, on_arg ? "on" : "off");
        (void)what;
        return true;
    };
    if (cmd == "fishing") {
        g_on    = on_arg;
        persist = true;
        spdlog::info("[Fish] fishing {}", on_arg ? "on: with a fishing rod in the hands the left trigger / crank reel, a flick casts, the rod moves against the fish"
                                                 : "off: a fishing rod is handled as any other weapon");
        return true;
    }
    if (cmd == "fishreeltrigger") return flag(g_reel_trig, "");
    if (cmd == "fishcrank") return flag(g_crank, "");
    if (cmd == "fishcast") return flag(g_cast, "");
    if (cmd == "fishfight") {
        flag(g_fight, "");
        if (!on_arg) note_fight(false, "fishfight off");
        return true;
    }
    if (cmd == "fishlog") {
        g_log   = on_arg;
        persist = false;
        spdlog::info("[Fish] fishlog {}", on_arg ? "on" : "off");
        return true;
    }
    auto num = [&](auto& v, float lo, float hi, const char* unit) {
        if (!(fv >= lo && fv <= hi)) {
            spdlog::warn("[Fish] {} {}: out of range ({}-{} {})", cmd, arg, lo, hi, unit);
            return true;
        }
        using T = typename std::decay_t<decltype(v)>::value_type;
        v       = T(fv);
        persist = true;
        spdlog::info("[Fish] {} {} {}", cmd, fv, unit);
        return true;
    };
    if (cmd == "fishcrankrev") return num(g_crank_rev, 0.2f, 5.0f, "turns/s");
    if (cmd == "fishreelzone") return num(g_reel_zone, 0.1f, 1.5f, "m");
    if (cmd == "fishflickup") return num(g_flick_up, 30.0f, 3000.0f, "deg/s");
    if (cmd == "fishflickdown") return num(g_flick_down, 30.0f, 3000.0f, "deg/s");
    if (cmd == "fishcastms") return num(g_cast_ms, 0.0f, 3000.0f, "ms");
    if (cmd == "fishstrikems") return num(g_strike_ms, 100.0f, 3000.0f, "ms");
    if (cmd == "fishcastmax") return num(g_cast_max, 300.0f, 10000.0f, "ms");
    if (cmd == "fishfightsends") return num(g_fight_sends, 4.0f, 120.0f, "sends");
    if (cmd == "fishstickdeg") return num(g_stick_deg, 3.0f, 90.0f, "deg");
    if (cmd == "fishstickdead") return num(g_stick_dead, 0.0f, 20.0f, "deg");
    if (cmd == "fishaimcalm") return flag(g_aim_calm, "");
    if (cmd == "fishaimsmooth") return num(g_aim_smooth_ms, 0.0f, 1000.0f, "ms");
    if (cmd == "fishaimhold") return num(g_aim_hold, 0.0f, 10.0f, "deg");
    if (cmd == "fishaimmax") return num(g_aim_max, 0.2f, 30.0f, "deg per send");
    if (cmd == "fishlinealign") {   // retired (round 4): read and ignored, not saved
        persist = false;
        spdlog::info("[Fish] fishlinealign: retired (it turned the game's aim off the rod); fishlinefix draws the line from the drawn rod's tip instead");
        return true;
    }
    if (cmd == "fishrodhold") return flag(g_rod_hold, "");
    if (cmd == "fishrodpitch") return num(g_rod_pitch, -45.0f, 80.0f, "deg");
    if (cmd == "fishlinefix") return flag(g_line_fix, "");
    if (cmd == "fishlinecounts") {   // fishlinecounts N N ... | none
        std::vector<uint32_t> v;
        if (arg != "none" && !arg.empty()) {
            try { v.push_back(uint32_t(std::stoul(arg))); } catch (...) {}
            std::string t;
            while (rest >> t) {
                try { v.push_back(uint32_t(std::stoul(t))); } catch (...) {}
            }
        }
        std::string list;
        for (auto c : v) list += fmt::format(" {}", c);
        {
            std::lock_guard _{ g_line_mtx };
            g_line_counts = v;
        }
        persist = true;
        spdlog::info("[Fish] fishlinecounts:{}", list.empty() ? " none" : list);
        return true;
    }
    if (cmd == "fishcastaim") return flag(g_cast_aim, "");
    if (cmd == "fishmoveglyph") return flag(g_move_glyph, "");
    if (cmd == "fishlinefind") return flag(g_line_find, "");
    if (cmd == "fishlineanchor") return flag(g_line_anchor, "");
    if (cmd == "fishlinems") return num(g_line_ms, 0.0f, 5000.0f, "ms");
    return false;
}

void draw_menu(std::string& cmds, const std::function<void(const char*)>& hint)
{
    bool f = g_on.load();
    if (fc5::vodka::toggle("Fishing rod: motion fishing##fishing", &f)) cmds += f ? "fishing on\n" : "fishing off\n";
    hint("With a fishing rod in your hand: flick the rod back then forward to cast (or hold and let go of the right trigger), hold the left trigger or turn "
         "circles with your left hand near the rod to reel, flick the rod up to set the hook, and point the rod away from the fish to tire it.");
    if (!f) return;
    ImGui::Indent();
    bool rt = g_reel_trig.load();
    if (fc5::vodka::toggle("Left trigger reels##fishreeltrigger", &rt)) cmds += rt ? "fishreeltrigger on\n" : "fishreeltrigger off\n";
    bool cr = g_crank.load();
    if (fc5::vodka::toggle("Turning the left hand near the rod reels##fishcrank", &cr)) cmds += cr ? "fishcrank on\n" : "fishcrank off\n";
    bool ca = g_cast.load();
    if (fc5::vodka::toggle("Flick the rod to cast##fishcast", &ca)) cmds += ca ? "fishcast on\n" : "fishcast off\n";
    bool fi = g_fight.load();
    if (fc5::vodka::toggle("Point the rod to fight the fish##fishfight", &fi)) cmds += fi ? "fishfight on\n" : "fishfight off\n";
    hint("Off: the right stick is not sent while a fish is on; the mouse aim keeps trying to turn the game camera onto the rod.");
    if (fi) {
        bool mg = g_move_glyph.load();
        ImGui::Indent();
        if (fc5::vodka::toggle("The fight's prompt shows a controller to move around##fishmoveglyph", &mg))
            cmds += mg ? "fishmoveglyph on\n" : "fishmoveglyph off\n";
        hint("Off: the prompt shows the game's right stick (the mod sends that stick from where the rod points).");
        ImGui::Unindent();
    }
    bool calm = g_aim_calm.load();
    if (fc5::vodka::toggle("Calmer rod: small hand moves do not move the game's rod##fishaimcalm", &calm)) cmds += calm ? "fishaimcalm on\n" : "fishaimcalm off\n";
    hint("On: the game follows the rod smoothly, ignores moves under the dead zone below, and turns at most a little per frame. Off: as before 28 Nov.");
    if (calm) {
        ImGui::Indent();
        float hold = g_aim_hold.load();
        if (fc5::vodka::slider("Dead zone (deg)##fishaimhold", &hold, 0.0f, 6.0f, "%.1f")) cmds += fmt::format("fishaimhold {:.1f}\n", hold);
        int sm = g_aim_smooth_ms.load();
        if (fc5::vodka::slider("Smoothing (ms)##fishaimsmooth", &sm, 0, 500, "%d")) cmds += fmt::format("fishaimsmooth {}\n", sm);
        float mx = g_aim_max.load();
        if (fc5::vodka::slider("Fastest turn (deg per frame)##fishaimmax", &mx, 0.5f, 10.0f, "%.1f")) cmds += fmt::format("fishaimmax {:.1f}\n", mx);
        ImGui::Unindent();
    }
    bool rh = g_rod_hold.load();
    if (fc5::vodka::toggle("Rod lies along your controller, handle in your hand##fishrodhold", &rh)) cmds += rh ? "fishrodhold on\n" : "fishrodhold off\n";
    hint("On: the rod points where your controller points, a little raised, its handle in your hand; the left hand never grabs it. Off: held as any other weapon.");
    if (rh) {
        ImGui::Indent();
        float pr = g_rod_pitch.load();
        if (fc5::vodka::slider("Rod raised above the controller (deg)##fishrodpitch", &pr, -30.0f, 60.0f, "%.0f")) cmds += fmt::format("fishrodpitch {:.0f}\n", pr);
        ImGui::Unindent();
    }
    bool lf = g_line_fix.load();
    if (fc5::vodka::toggle("Cast line from the rod's tip into the world##fishlinefix", &lf)) cmds += lf ? "fishlinefix on\n" : "fishlinefix off\n";
    hint("On: the cast line leaves the tip of the rod in your hand and stays where the game put it in the world. Off: it moves with the rod in your hand.");
    if (lf) {
        ImGui::Indent();
        bool la = g_line_anchor.load();
        if (fc5::vodka::toggle("Start the line where the game ties it to the rod##fishlineanchor", &la)) cmds += la ? "fishlineanchor on\n" : "fishlineanchor off\n";
        hint("On: the line's start follows the game's own tie point on the rod (the rod bends). Off: the tip of the straight rod.");
        ImGui::Unindent();
    }
    bool lfd = g_line_find.load();
    if (fc5::vodka::toggle("Find the game's fishing line and tie it to the rod you hold##fishlinefind", &lfd)) cmds += lfd ? "fishlinefind on\n" : "fishlinefind off\n";
    hint("On: the mod finds the line by its shape (it runs from the game's rod tip), starts it at the tip of the rod in your hand and keeps its "
         "far end at the lure on the water; the lure stays where the game throws it. Off: the lure is moved to the rod's tip in the world as before.");
    bool cam = g_cast_aim.load();
    if (fc5::vodka::toggle("Cast where the rod points##fishcastaim", &cam)) cmds += cam ? "fishcastaim on\n" : "fishcastaim off\n";
    hint("On: when you cast, the game's aim is taken at once to where the rod pointed just before the cast, so the line flies that way. Off: the line goes "
         "where the game's view is turned (it follows the rod slowly with the calmer rod).");
    ImGui::Unindent();
}
}
