# Far Cry 5 VR 1.1.3 (nightly hotfix)

**A hotfix after 1.1.2 nightly: a pre-release for testers.** It fixes trees and buildings that vanished at some
angles since 1.1.1, and makes the left hand on a pistol close fully and stay steady when you fire. **None of these
changes has been tried in the headset yet.** If you want the tested version, stay on
[1.0.6](https://github.com/Homflattovr/FarcryVVR_Release/releases/latest).
Download `FC5VR_v1.1.3-nightly.zip` below and follow the
[install steps](https://github.com/Homflattovr/FarcryVVR_Release#install). Everything in
[1.1.2 nightly](https://github.com/Homflattovr/FarcryVVR_Release/releases/tag/v1.1.2-nightly),
[1.1.1 nightly](https://github.com/Homflattovr/FarcryVVR_Release/releases/tag/v1.1.1-nightly) and
[1.1 nightly](https://github.com/Homflattovr/FarcryVVR_Release/releases/tag/v1.1-nightly) is in it too.

> **Strongly recommended: Virtual Desktop with its OpenXR runtime (VDXR).** SteamVR works but is not recommended.
>
> **If you have a problem with the hands or legs, change your skin (outfit) first.**
>
> Your settings carry over: nothing here needs a fresh `fc5vr_settings.txt`.

## Fixes

- **Trees and buildings no longer vanish at some angles.** A regression from 1.1.1's fix for vanishing silencers:
  to keep gun parts close to your head drawn, the mod also moved the game's near culling plane behind your head, and
  with the head at some angles the game's own occlusion test then hid houses and trees. Only the four side planes
  are opened now; the near plane stays the game's. Silencers, scopes and other gun parts should still stay drawn
  (F11 > Debug > Head tracking and view, "Nothing culled this close to the head (gun parts, silencers, scopes)").
  Not tried in the headset yet.

## Changes

- **Pistols in two hands: the left grip alone closes the whole left hand.** With the left hand on a pistol's grip,
  holding the left grip is enough for a full fist; you no longer need to touch the trigger and the thumb rest as
  well. Not tried in the headset yet.
- **Pistols in two hands: the left arm stays steady when you fire.** The left hand used to follow the game's right
  hand, which the pistol's firing animation (the slide) moves on every shot, so the left arm shook with each shot.
  It is now placed from the gun as you hold it, so it stays still on the grip while still following the gun's recoil
  kick together with the right hand. When the gun is not held steady by the mod (for example while it eases in), the
  left hand follows the game's right hand as before. Not tried in the headset yet.

## Known issues

See [KNOWN_ISSUES.txt](https://github.com/Homflattovr/FarcryVVR_Release/blob/main/release/KNOWN_ISSUES.txt).
