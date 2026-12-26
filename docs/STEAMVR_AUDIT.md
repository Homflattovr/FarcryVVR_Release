# SteamVR and VDXR audit for v1.1.4-nightly

This is a source review and a test plan. The isolated suites use simulated runtime data. Live headset results are still pending for this revision.

## Runtime selection and controllers

- The launcher probes the selected 64-bit OpenXR manifest and passes `XR_RUNTIME_JSON` to its helper and direct launch children. It leaves the system default alone. A running storefront may start the game with its existing environment. Confirm the runtime name in the game log.
- `VR.cpp` retains upstream's OpenVR-first loader, OpenXR fallback and Steam Frame profile negotiation. A local OpenVR library can change which backend the game uses. An explicit OpenXR manifest identifies a simulator only when `OpenXR::fc5_simulator_runtime()` detects one.
- `OpenXR.cpp` uses the session focus and render flags. Headset wear requires the user-presence extension, system support and an event for the current session. Without refresh-rate support the HUD shows unknown Hz. A paced frame interval cannot establish the panel refresh rate.
- `ModConfig.cpp` routes controller input to F11 and OFXR before the gameplay pad. Check right-stick pointing, right-trigger dragging, left-stick arrows, A to select and B to close. Confirm that climbing on the rope still uses both triggers and that casting and reeling still work.

## Rendering and teardown

| Path | Checks |
| --- | --- |
| Swapchains | `D3D11Component.cpp` rejects empty image lists and clears the inspected slot during destruction. Unused depth contexts can have index -1. The game HUD waits for a successful image release and can reuse the previous image. |
| Stereo | `OpenXRSubmission.hpp` checks the final projection pair after menu overrides. It normalizes scaled rotations and rejects nonfinite poses, empty crops, unknown handles and invalid slices. One invalid eye drops the pair. Upstream's deferred quad views still resolve into two submitted eyes. |
| Quads | Check space, image bounds and positive finite dimensions. Keep the upstream minimum menu width, flat-screen pose, in-eye menu path and zero-layer frames when the runtime skips rendering. |
| Color and depth | The renderer keeps its sRGB color swapchains. Reconstruction depth stays separate from compositor layers. The DX11 target clears to transparent black. The panel uses opaque backing with rounded corners and premultiplied alpha at the edges. |
| Session | Normal STOPPING ends a running session. Forced destruction skips the end call outside STOPPING. Retest headset reconnection and window replacement. |
| Window | A cancelled close, a replacement window or an invalidated worker must prevent forced exit. The watchdog waits 2.5 seconds after destruction, bounds its logger wait and rechecks the headless state. |

## OFXR Bridge v681

`FarCry5OfxrControl.cpp` validates the process and per-game profile before writing settings. APPLIED means the enabled revision was acknowledged with no pending update. Check generated FPS and output FPS separately. The desktop measurement request and the headset menu use separate leases. The menu's cursor hold setting affects game imports so the bridge retains its own pointer handling.

## Verification

Run `tests\run-phase2-tests.bat` with VS 2022 x64 tools. The combined fixture uses the MinHook library under `fc5vr/build/build-test-msvc/_deps/minhook-build` and the ImGui core from `OFXR-v681-source.zip` in `FCVVR_DEPS_CACHE` or an already prepared test directory. Run `launcher-enhanced\Build-EnhancedLauncher.ps1` for the isolated runtime, fallback, icon and launcher checks.

For live testing, record runtime name, graphics adapter, optional extensions, active controller profile and any layer errors on SteamVR OpenXR and VDXR.

1. Compare stereo, AFW, quad views, scopes, loading screens and F11 at different resolutions. Check the pointer, scroll range, HUD contrast and water reflections.
2. Open the dashboard, remove the headset, switch desktop focus, reconnect and resize. Compare wait, begin and end counts. Confirm the first HUD image appears after release and mouse clipping follows window ownership.
3. Compare OFXR off and applied with SteamVR Motion Smoothing or VD SSW off. Check controller bindings, aim after focus returns and the first trigger press. Verify menu clicks never fire a weapon.
