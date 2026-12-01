# Far Cry 5 VR 1.1.1 (nightly hotfix)

**A hotfix of 1.1 nightly: a pre-release for testers.** It fixes a crash on Radeon cards and a few things testers
reported in 1.1. Most of it has not been tried in the headset yet. If you want the tested version, stay on
[1.0.6](https://github.com/Homflattovr/FarcryVVR_Release/releases/latest).
Download `FC5VR_v1.1.1-nightly.zip` below and follow the
[install steps](https://github.com/Homflattovr/FarcryVVR_Release#install). Everything in
[1.1 nightly](https://github.com/Homflattovr/FarcryVVR_Release/releases/tag/v1.1-nightly) is in it too.

> **Strongly recommended: Virtual Desktop with its OpenXR runtime (VDXR).** SteamVR works but is not recommended.
>
> **If you have a problem with the hands or legs, change your skin (outfit) first.**
>
> **Keep your settings or take the new defaults?** The new weapon data below only reaches you with a fresh
> `fc5vr_settings.txt`: delete the one in the game's `bin` folder before the first start (the mod writes a new one).

## Fixes

- **AMD (Radeon) cards: driver timeout on every start after the first.** The mod keeps copies of your weapons
  between sessions (`bin\fc5vr_weaponcopies`) to show them on the sling and hip right after a load. Drawing those
  copies before the game had drawn a weapon of its own could time out a Radeon driver, so the game crashed at every
  start until the mod was reinstalled. The copies now never borrow the wrong kind of resource from another draw. If
  you had this crash, you don't need to delete anything. Not tried on an AMD card yet: if it still happens, please
  send a report from the launcher.
- **Silencers and scopes no longer vanish.** Gun parts the game places outside the view (a silencer, a scope, a
  barrel) disappeared when the gun was held far to the side, while sprinting or on the sling. Nothing close to your
  head is hidden now (F11 > Head tracking and view, "Nothing culled this close to the head").
- **The magazine's height on the hip keeps working.** Raising the spare magazine by about 15 cm, or lowering it by
  about 25 cm, sent it back to its old place and the slider stopped moving it (F11 > Gestures > Manual reload >
  Magazine position).

## Changes

- **Pistols in two hands: a better hold.** The left hand now wraps round the right hand, thumb up along the frame
  and the wrist straight, and the left forearm lines up with it. Six sliders under the pistol option in F11 >
  Controls fine-tune it; untick "The left hand wraps round the right hand" to get the 1.1 hold back.
- **More built-in weapon data:** the fishing rod's hold, the M60's reload sounds, the AR-C's magazine spot and the
  left hand's magazine grip on the .308 and both AK-47s ship with the mod, so new players don't need to learn them.
- **Crash reports show memory.** A crash report now records the PC's memory at the crash, the log warns when
  Windows is close to running out of memory, and the launcher's install checks warn when the page file is missing or too small.
- **The readme in the zip** now has the controls and keys, the same as on GitHub (the D-pad is the left trigger held
  plus either stick).

## Known issues

See [KNOWN_ISSUES.txt](https://github.com/Homflattovr/FarcryVVR_Release/blob/main/release/KNOWN_ISSUES.txt).
