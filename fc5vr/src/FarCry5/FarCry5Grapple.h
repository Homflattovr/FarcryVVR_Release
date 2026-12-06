#pragma once

#include <cstdint>
#include <functional>
#include <iosfwd>
#include <string>

#include <glm/vec3.hpp>

// Grappling hook (author 6 Dec 2026). His 09:49-09:59 log (build 61DA7D07, release 1.1.3):
//  - He hung on the rope once, 09:54:19-09:54:29 (the game's GetPawnStance 3 the whole time and never else in 30 logs). The game's pad data
//    (research\keybinding\hid_input_settings.xml) climbs the rope with CONTROL_TRIGGER_AXIS (RT less LT, grapple_climb) and swings it with the
//    left stick's Y (grapple_swing); B lets go (grapple_detach). On foot the mod gave neither trigger to the game there: the weapon hung on the
//    sling, so the right trigger sent no RT ("Sling: a weapon hanging on the sling does not fire"), with it in hand the fire gate held RT back,
//    and the left trigger is the D-pad modifier on foot (footbuttons), so it sent no LT and turned the left stick (the swing) into the D-pad
//    (09:54:29.237 "D-pad 2 ... left trigger modifier true; sticks L (-0.21,-0.82)"). Half a second later he pulled the right stick down,
//    which on foot is crouch (stickjump: pad B), B let go of the rope, and he fell to his death (09:54:29.750 crouch (B), 09:54:30.896 dead).
//  - The prompt: the game shows the grapple's prompt when its aim is on the anchor. With a weapon in hand (fireready) the game's aim is kept on
//    the barrel, not where the head looks, so with the M60 held low the prompt only came up when the gun itself pointed at the anchor (anchors
//    are above the head). With the weapon on the sling the aim follows the head, and his one catch (09:54:18.69, left Y held 748 ms) came then.
//
// grapplepad on|off (saved, default on; F11 Layout > On foot: switches): while the game says the player hangs on the grapple's rope (stance 3):
//   - the right and left triggers are the game's RT and LT as pressed (the rope's climb; whatever the sling, the fire gate or footbuttons say),
//   - the right stick pushed up climbs up and pulled down climbs down (the trigger the climb up / down was last seen on, see below), the further
//     the faster; it is never jump (A) or crouch (B) there, so it can no longer drop you off the rope. Its left / right still turns.
//   - the left stick is the game's own (the swing), never the D-pad, the walk basis or roomscale's push,
//   - left X is the game's B: let go of the rope (on foot it is the weapon wheel, which the rope has no use for),
//   - the game's aim follows the head (no fireready), so looking at the next anchor shows its prompt.
//   Which trigger climbs up: grappleup lt|rt (saved, default lt), and learnt while hanging: a trigger sent alone for 0.6 s that moves the game
//   camera 0.4 m up or down twice in a row the same way sets it for the session ([Grapple] line).
// firereadycone DEG (saved, default 40, 0 = off; F11 Layout > On foot: switches): fireready keeps the game's aim on the barrel only while the
//   barrel points within DEG of where the head looks (+10 deg before it lets go): a gun held low or to the side leaves the aim on the head, so
//   the game's look prompts (the grapple's anchor, loot, doors) follow the eyes. The trigger still turns the aim onto the barrel at once (firefast),
//   as before fireready. An aim change: the Shooting checks are owed (HEADSET_QUEUE).
// grapplelog on|off (not saved, default on): [Grapple] lines on the rope (attached, let go, climb sends, what was learnt).
namespace fc5::grapple
{
    bool on();             // grapplepad
    bool on_rope();        // the last pad poll saw the game's stance 3 with grapplepad on (any thread)
    void note_cam_z(float z);   // render thread, every motion update: the game camera's height (world metres, z up)

    struct In
    {
        bool  allowed{ false };   // motion controls, on foot (no vehicle seat), not the flat screen, no load, no F11 menu
        bool  ltrig{ false }, rtrig{ false };   // the triggers (raw, the load block applied)
        float rsx{ 0.0f }, rsy{ 0.0f };         // the weapon hand's stick (-1..1, up positive)
        bool  left_x{ false };                  // left X (the left controller's lower face button)
    };
    struct Out
    {
        bool    active{ false };    // on the rope: the pad's triggers, left X and the right stick's Y are set from below
        uint8_t lt{ 0 }, rt{ 0 };   // the game's LT / RT
        bool    b{ false };         // pad B (let go)
    };
    // Every pad poll (both pollers; same input, same answer).
    Out poll(const In& in);

    // fireready's cone (render thread, the aim loop): true while the barrel (aim) is close enough to the head's look (head) to keep the game's
    // aim on it. Both world directions.
    bool ready_cone_ok(const glm::vec3& aim, const glm::vec3& head);

    bool command(const std::string& cmd, const std::string& arg, float fv, std::istream& rest, bool& persist);
    void draw_menu(std::string& cmds, const std::function<void(const char*)>& hint);   // F11 Layout, "On foot: switches"
}
