# Far Cry 5 VR 1.1.4 (nightly hotfix)

**A hotfix after 1.1.3 nightly: a pre-release for testers.** It fixes the grappling hook's rope with motion
controls, makes the fishing line start at the rod's tip, and has two fixes for the short black flickers on the
water. **None of these changes has been tried in the headset yet, apart from an earlier version of the fishing
line fix.** If you want the tested version, stay on
[1.0.6](https://github.com/Homflattovr/FarcryVVR_Release/releases/latest).
Download `FC5VR_v1.1.4-nightly.zip` below and follow the
[install steps](https://github.com/Homflattovr/FarcryVVR_Release#install). Everything in
[1.1.3 nightly](https://github.com/Homflattovr/FarcryVVR_Release/releases/tag/v1.1.3-nightly),
[1.1.2 nightly](https://github.com/Homflattovr/FarcryVVR_Release/releases/tag/v1.1.2-nightly),
[1.1.1 nightly](https://github.com/Homflattovr/FarcryVVR_Release/releases/tag/v1.1.1-nightly) and
[1.1 nightly](https://github.com/Homflattovr/FarcryVVR_Release/releases/tag/v1.1-nightly) is in it too.

> **Strongly recommended: Virtual Desktop with its OpenXR runtime (VDXR).** SteamVR works but is not recommended.
>
> **If you have a problem with the hands or legs, change your skin (outfit) first.**
>
> Your settings carry over: nothing here needs a fresh `fc5vr_settings.txt`.

## Fixes

- **The grappling hook works with motion controls.** On the rope, the mod used to keep both triggers from the game
  (the right one because the weapon hangs on the sling, the left one because it is the D-pad modifier on foot), so
  you could not climb, the left stick became the D-pad instead of the swing, and pulling the right stick down
  crouched, which let go of the rope. Now, while you hang on the rope:
  - the triggers climb (the game's own climb), and the right stick up / down climbs up / down too, the further the
    faster; it never jumps or crouches there, so it can no longer drop you off the rope;
  - the left stick swings on the rope;
  - left X lets go of the rope;
  - the game's aim follows your head, so looking at the next anchor shows its prompt.

  If the right stick climbs the wrong way, `grappleup rt` (or `lt`) switches it; the mod also learns it while you
  hang on the rope. Switch: F11 > Layout > On foot: switches, "grapplepad" (on by default).
- **The grapple's prompt (and other look prompts) follow your eyes when the gun is held low.** With a weapon in
  your hand the game's aim stayed on the barrel, so with the gun pointing down the grapple's anchor (above your
  head) only showed its prompt when the gun itself pointed at it. Now the game's aim is kept on the barrel only
  while the barrel points within 40 degrees of where you look; pulling the trigger still turns it onto the barrel
  at once. `firereadycone 0` gives the old way; F11 > Layout > On foot: switches sets the angle. This touches the
  aim: shooting has not been re-checked in the headset with it yet.
- **The fishing line starts at the rod's tip.** The line used to hang from a point away from the rod you see. The
  mod now finds the line in the game's picture and draws it from the tip of the rod in your hand to the lure on the
  water, and leaves the lure where the game puts it. Switch: F11 > Fishing, "fishlinefind" (on by default). An
  earlier version of this fix was tried in the headset and was much better, though a little wobbly, but the line
  left the tip while a fish bent the rod. This release also follows the bent rod's tip and should wobble less: that part is
  not tried in the headset yet.
- **Water: two fixes for short black flickers.** The water's lighting read empty cells of the game's light grid,
  which turned some water pixels black for a moment; those cells now read the game's open-sky value (`watergi off`
  for the old way). The water could also lose the sky's reflection for a picture or two while the game re-renders
  its sky map; the water now reads a steadied copy of that map (`waterenv off` for the old way). Neither is
  confirmed in the headset yet.

## Changes

- **F11 > Main: pick the weapon slot each shoulder takes.** "Shoulders: left takes slot 1-4" and "right takes slot
  1-4", the same setting as F11 > Gestures > Shoulders (`shoulderleftslot` / `shoulderrightslot`). Not tried in the
  headset yet.

## Known issues

See [KNOWN_ISSUES.txt](https://github.com/Homflattovr/FarcryVVR_Release/blob/main/release/KNOWN_ISSUES.txt).
