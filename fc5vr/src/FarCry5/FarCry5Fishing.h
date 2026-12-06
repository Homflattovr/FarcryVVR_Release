#pragma once
// fishing (author 27 Nov 2026). The game's own fishing on a pad: hold RT and let go to
// cast, LT reels the line in (slowly: the bait draws a fish), RT when a fish bites sets the hook, then LT reels while the right stick moves the
// rod away from where the fish swims; let LT go while the line shows orange / red or it breaks. Before this patch, with motion controls on foot:
//   - LT was never sent on foot (gripads off, the sling takes the right grip; the left trigger is the D-pad modifier with footbuttons, else LB):
//     the line could be cast but never reeled in;
//   - the right stick never reaches the game on foot (the mod turns the body with it), so the rod could not be moved against the fish except
//     through the aim loop's mouse sends;
//   - RT went through the fire gate (held until the game's aim is on the barrel's line), and a game camera that stops answering the mouse
//     (a locked fishing camera) paused the aim, moved it onto the pad's right stick for good, and made right B the pop-up's Esc (popupesc).
//
// With a fishing rod in the hands (the game's weapon data: selWeaponClass 18, FarCry5WeaponTable.h), on foot with motion controls, not slung:
//   fishing on|off (saved, default on)   the whole mode below; off: the rod is any other weapon, as before.
//   Reel (LT):
//     fishreeltrigger on|off (saved, default on)   the left trigger held is the game's reel (LT); it is not the D-pad modifier or LB then.
//     fishcrank on|off (saved, default on)          the other hand turning circles (a reel's crank) near the rod hand is LT too.
//     fishcrankrev F (saved, default 0.6)           turns per second from which the crank reels (stops under 60 % of it).
//     fishreelzone M (saved, default 0.60; 0.45 until 28 Nov) the cranking hand at most this far from the rod hand's controller (m).
//   Cast (RT):
//     fishcast on|off (saved, default on)           a rod flicked back (the controller's tip up faster than fishflickup deg/s) holds RT, a flick
//                                                   forward (tip down faster than fishflickdown) lets it go: the line flies at the forward flick.
//                                                   A flick back with no forward one (a strike to set the hook) lets RT go once the rod has been
//                                                   still fishstrikems; RT is never held by the flick past fishcastmax ms. The right trigger
//                                                   works as on a pad either way (hold, let go).
//     fishflickup N / fishflickdown N (deg/s, saved, defaults 250 / 300), fishcastms N (ms, saved, default 0: the shortest RT hold from a flick
//     back; raise it if casts land short), fishstrikems N (default 350), fishcastmax N (default 2500).
//   Rod against the fish (the aim loop, FarCry5Stereo::motion_post_present):
//     The trigger is never held back for the rod (no fire gate). The game camera not answering the mouse with the rod in hand is not a pop-up
//     and not a dead mouse: no popupesc, no aim pause, no stick-aim fallback. fishfight on|off (saved, default on): once the camera has answered
//     none of fishfightsends (default 12) mouse sends in a row, the rod is "in the fight": the mouse sends stop (a 30-count probe every 0.5 s
//     instead) and the pad's right stick is sent from where the real rod points against the game camera (the direction the game holds on the
//     fish): fishstickdeg (default 25) deg off is a full push, under fishstickdead (default 3) nothing. A probe the camera follows (at least half
//     of it, the right way) ends the fight and the mouse aim comes back.
//   fishlog on|off (not saved, default on): a [Fish] line at each change (rod in hand, cast, crank, fight) and a summary every 5 s with the rod.
#include <cstdint>
#include <functional>
#include <iosfwd>
#include <string>
#include <glm/glm.hpp>

namespace fc5::fishing
{
    struct In
    {
        bool      active{ false };     // fishing on, a rod in the game's hands, on foot with motion controls, not slung, no menu or cutscene
        uint32_t  sig{ 0 };            // the weapon id in hand (for the log)
        glm::vec3 rod_pos{ 0.0f };     // the weapon hand's controller, tracking space (m, y up)
        glm::mat3 rod_rot{ 1.0f };     // its axes (-z where it points)
        bool      rod_ok{ false };
        glm::vec3 other_pos{ 0.0f };   // the other hand's controller, tracking space
        bool      other_ok{ false };
        bool      ltrig{ false };      // the other hand's trigger now (raw, the load popup's block applied)
        bool      rtrig{ false };      // the weapon hand's trigger now
    };

    struct Out
    {
        bool  active{ false };        // the fishing mode ran this poll
        bool  lt{ false };            // pad LT held (the reel)
        bool  rt{ false };            // pad RT held by the cast flick (the trigger's own RT is the caller's)
        bool  ltrig_taken{ false };   // the left trigger is the reel: not the D-pad modifier or LB this poll
        float buzz[2]{};              // by role (gesture::Hand): amplitude, and length (s)
        float buzz_s[2]{};
    };

    void update(const In& in, Out& out);   // every pad poll (both pollers; FarCry5Stereo::fish_poll)

    bool on();                     // fishing
    bool is_rod(uint32_t sig);     // the game's data says that weapon id is a fishing rod (class 18)
    bool rod_in_hand();            // the last poll was active (read by the aim loop on the render thread)
    bool reel_trigger();           // fishreeltrigger

    // The aim loop's fight state (FarCry5Stereo::motion_post_present, render thread).
    bool  fight_on();              // fishfight
    int   fight_sends();           // fishfightsends
    float stick_deg();             // fishstickdeg
    float stick_dead();            // fishstickdead
    void  note_fight(bool on, const char* why);   // the aim loop's verdict (logged once per change, a buzz on the rod hand when it starts)
    bool  in_fight();

    // fishaimcalm on|off (saved, default on; author 28 Nov). His 12:53-12:59
    // log: with the rod in hand the game moves its camera on its own (the fishing camera, the cast) and answers the mouse at another rate, so
    // the aim loop's mouse scale swung from 0.022 to 0.0015-0.068 deg/count and its sends grew up to 15 times too large: every hand tremor or
    // move became a big pull on the game's rod. With the rod in hand: the mouse scale is not learned (kept from before the rod), the rod's
    // direction is smoothed over fishaimsmooth ms (default 150), the game's aim stays put until the rod is fishaimhold deg (default 1.5) off
    // it (then follows until within a third of that), and a send turns it at most fishaimmax deg (default 2). Off: as before 28 Nov.
    bool  aim_calm();
    int   aim_smooth_ms();
    float aim_hold_deg();
    float aim_max_deg();
    // fishlinealign (28 Nov, retired 28 Nov evening, round 4): it turned the game's aim so the game's rod lay along the drawn one. In the author's
    // 21:14-21:20 log it turned the aim 60-95 deg off the rod (pitched down to -86 deg) with the two rods' hands 1.0-1.3 m apart: worse
    // line and rod. The command is read and ignored (not saved); line_align() is false. fishlinefix below replaces it.
    bool  line_align();
    int   line_ms();
    bool  casting();   // a flick's cast or strike, or RT held, and 600 ms after

    // fishrodhold on|off (saved, default on; round 4, author 28 Nov 20:22Z). His log: the rod (59007) was held at a pose
    // gunstill learned during the fishing animation, the reference SMG's grip point on the controller (the rod's own never measured) 37 cm
    // from the rod's handle, the game holding its mesh 68 deg off the aim (so gunaxes kept the game's pose), and the two-handed hold turning
    // it 32-101 deg off the controller. Now a rod in hand: its length (the mesh's long axis, read once from its vertices; +Y until read) along
    // the controller, raised fishrodpitch deg (default 15), turned from the game's own hold of it (its roll kept), the game's right hand on it
    // (or its origin until measured) at the grip point; never the two-handed hold, never a learned standing pose, no "reload" from pad X.
    bool  rod_hold();
    float rod_pitch_deg();
    // fishlinefix on|off (saved, default on; round 4): the cast line (weapon-pass draws fishlinecounts, default 3465) is drawn with the eye's own
    // camera moved so the game's rod tip sits on the drawn rod tip (as flameworld does for flames), not with the weapon pass's move that put
    // the line far from the rod with every turn of the hand. fishlinecounts N N ... (saved): the index counts of those draws.
    bool  line_fix();
    bool  line_count(uint32_t count);
    // fishlineanchor on|off (saved, default on; round 5, author 28 Nov 21:28Z). His
    // 22:19-22:25 log: the rod mesh (59007) is skinned (its bones bend it) and the line's own object sits 1.16-1.70 m from the rod's origin
    // where the straight rod's tip is 1.66 m: the line is tied to the bent rod's tip. On: fishlinefix moves the line so its own object origin
    // (when 0.3-2.5 m from the rod's) lands where the pass draws that point; off, or out of that range: the straight rod's tip as in round 4.
    bool  line_anchor();
    // fishcastaim on|off (saved, default on; round 5, author). The game casts along its aim; in his log every cast left with the aim 50-80 deg off the rod (fishaimcalm
    // turns it at most fishaimmax deg a send, after smoothing). On: when a cast or strike begins (casting()), the rod's direction from 250 ms
    // before (before the flick back) is locked as the aim's target until it ends, without fishaimcalm's smoothing, dead zone or cap.
    bool  cast_aim();
    // fishmoveglyph on|off (saved, default on; author 30 Nov: the prompt showed the right stick; a sign to move the
    // controller around asked for instead). With a rod in the hands and fishfight on, the pad glyph for the right stick is drawn as a
    // controller with motion arcs (FarCry5PadGlyph.cpp). The prompt's text is the game's own and is unchanged.
    bool  move_glyph();
    // fishlinefind on|off (saved, default on; 6 Dec, research 2026-11-28_fishing\2026-12-06_fishlineshear_README.md and its correction): the
    // draws fishlinefix moved in the world pass (3465, and 1464 / 462 / 156 by their learned shader) are the LURE (one small model at its
    // detail levels), not the line; the line was never identified. On: the lure is left where the game puts it in the world pass (its shader is
    // learned while the weapon is a rod, from a fishlinecounts draw within 3 m of the game's rod tip); the line is found by its geometry (a
    // draw whose vertices run from the game's rod tip to over 1.5 m away, its end following the tip; FarCry5Stereo fish_line_find) and drawn
    // with the eye's camera sheared so its near end sits on the drawn rod's tip and its far end stays at the lure on the water. Off: fishlinefix
    // in the world pass as before.
    bool  line_find();

    bool command(const std::string& cmd, const std::string& arg, float fv, std::istream& rest, bool& persist);
    void draw_menu(std::string& cmds, const std::function<void(const char*)>& hint);   // F11 Layout, "On foot: switches"
}
