# Far Cry 5 VR 1.1.2 (nightly hotfix)

**A hotfix of 1.1.1 nightly: a pre-release for testers.** It limits 1.1.1's Radeon crash fix to AMD and other
non-NVIDIA cards and fixes pistols held in two hands. The left arm and the Desert Eagle recoil change below have not
been tried in the headset yet. If you want the tested version, stay on
[1.0.6](https://github.com/Homflattovr/FarcryVVR_Release/releases/latest).
Download `FC5VR_v1.1.2-nightly.zip` below and follow the
[install steps](https://github.com/Homflattovr/FarcryVVR_Release#install). Everything in
[1.1.1 nightly](https://github.com/Homflattovr/FarcryVVR_Release/releases/tag/v1.1.1-nightly) and
[1.1 nightly](https://github.com/Homflattovr/FarcryVVR_Release/releases/tag/v1.1-nightly) is in it too.

> **Strongly recommended: Virtual Desktop with its OpenXR runtime (VDXR).** SteamVR works but is not recommended.
>
> **If you have a problem with the hands or legs, change your skin (outfit) first.**
>
> Your settings carry over: nothing here needs a fresh `fc5vr_settings.txt`.

## Fixes

- **The Radeon crash fix now applies only on AMD and other non-NVIDIA cards.** 1.1.1's fix for the driver timeout
  at every start after the first (the kept weapon copies on the sling and hip, `bin\fc5vr_weaponcopies`) changed how
  those copies are drawn on every card. NVIDIA cards now draw them exactly as in 1.1; AMD, Intel and other cards keep
  the 1.1.1 fix. The log says which at the first kept copy drawn (`[Holster] weaponcache: kept copies' view check on`
  or `off`). Still not tried on an AMD card: if the crash still happens, please send a report from the launcher.
- **The Desert Eagle (and other pistols) in two hands no longer shakes.** A pistol held in both hands took the full
  one-hand recoil kick, so after each shot the Desert Eagle's front flipped up with a shake. Pistols in two hands now
  kick at the "With two hands" share (F11 > Weapon > Recoil, 0.6 by default) as other guns in two hands do, and both
  controllers buzz on a shot. The left hand's place on the grip is no longer learnt while firing, so it stops moving
  with each shot. Not tried in the headset yet.

## Changes

- **Pistols in two hands: the left arm bends like the right arm, mirrored.** The elbow no longer flips and the
  forearm no longer twists when you tilt or turn the gun. Not tried in the headset yet.
- **The left-hand sliders from 1.1.1 are gone.** The six sliders for the left hand's place on a pistol (and their
  reset button) and the "Left arm lined up with the hand on the pistol" slider are removed from F11; the left hand
  stays where it was in 1.1.1. "The left hand wraps round the right hand" is still under the pistol option in
  F11 > Debug > Hands and weapon.

## Known issues

See [KNOWN_ISSUES.txt](https://github.com/Homflattovr/FarcryVVR_Release/blob/main/release/KNOWN_ISSUES.txt).
