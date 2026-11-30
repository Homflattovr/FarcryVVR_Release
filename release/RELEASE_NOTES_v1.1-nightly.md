# Far Cry 5 VR 1.1 (nightly)

**A nightly build: a pre-release for testers.** Most of what is new here has not been tried in the headset yet. If
you want the tested version, stay on [1.0.6](https://github.com/Homflattovr/FarcryVVR_Release/releases/latest).
Download `FC5VR_v1.1-nightly.zip` below and follow the
[install steps](https://github.com/Homflattovr/FarcryVVR_Release#install).

> **Strongly recommended: Virtual Desktop with its OpenXR runtime (VDXR).** SteamVR works but is not recommended.
>
> **If you have a problem with the hands or legs, change your skin (outfit) first.**
>
> **Keep your settings or take the new defaults?** The new defaults below only reach you with a fresh
> `fc5vr_settings.txt`: delete the one in the game's `bin` folder before the first start (the mod writes a new one),
> or change the same options in F11.

## New

- **Fishing with motion controls.** Hold the game's fishing rod in your hand: flick it to cast, reel with the left
  trigger, and point the rod to fight the fish (the prompt shows a controller to move around). The rod can go on the
  sling. F11 > Layout > On foot: switches, "Fishing rod: motion fishing". The line is not always drawn in the right
  place yet.
- **Pistols in two hands.** Grip with the other hand near a pistol's grip and that hand holds it the way the game
  holds the 1911. The gun still follows the weapon hand alone. F11 > Controls, under "Machine pistols: one hand only".
- **OFXR Bridge's menu.** While its menu is open, the right stick moves its pointer and the right trigger clicks.
  F11 > HUD and menus > "OFXR menu".
- **Stopping without rocking.** The view no longer sways forward and back when you stop walking. F11 > Comfort >
  Smooth motion, "Stopping: no rocking".
- **Launcher: install folder check.** It warns when the game is in a protected folder (Program Files or Windows)
  where the mod cannot save its settings and log, and says how to move the game.
- **Steam Frame** in the launcher's headset list.
- **Quad views (experimental, off by default):** a sharper centre for each eye, at a large cost in frame rate.
  F11 > Experimental > Foveated DLSS.

## Fixes

- **Lamps stay on their bulbs.** With bullet tracers on "Follow the muzzle", lamps and lit tubes moved towards the gun
  (or vanished with "Hidden"). Lamp glows also sat below or beside their lamps.
- **Water:** black patches on river and lake beds are gone, and there should be fewer black blinks on the water.
- **Manual reload:** the pouch now offers rounds when the reserve is empty but rounds are left in the gun.
- **Headset not ready at start** (seen on a Pico 4 Ultra): the mod waits for the headset instead of starting the game flat.
- **Menus** are never smaller than a third of your view.
- **Mouse aim:** the game's "Invert Y axis" is turned off at every VR start (it inverted the aim).
- **Stability:** a freeze and several rare crashes found in a code review.

## New defaults

- **F11 opens at the Advanced level.** The Debug level is still one click away.
- **Even frame pacing is on.** When the game can't keep up with the headset, it drops to an even half rate instead
  of stuttering (F11 > Comfort > Smooth motion).
- **Sharper foliage and decals.** "Sharpen clamped foliage / decal textures" is on (F11 > Display > Image quality).
- **No GPU timing in the log.** It was a test tool.
- **Pistol support hand:** a learnt hold ships with the mod, so new players don't need to learn it first.

## Known issues

See [KNOWN_ISSUES.txt](https://github.com/Homflattovr/FarcryVVR_Release/blob/main/release/KNOWN_ISSUES.txt).
