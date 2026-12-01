FAR CRY 5 VR MOD - {RELEASE}, build of {DATE} (commit {SHA})

Version 1.1.1 (nightly hotfix). Read KNOWN_ISSUES.txt before you report something.
It works with the Steam copy and the Ubisoft Connect copy of Far Cry 5. A copy bought on the Epic Games Store
runs through Ubisoft Connect too: follow the Ubisoft Connect steps for it.

BEFORE YOU START
- Strongly recommended: Virtual Desktop with its own OpenXR runtime, VDXR (Virtual Desktop Streamer > OpenXR
  Runtime: VDXR). The mod is made and tested with it. SteamVR works but is not recommended.
- If you have a problem with the hands or legs, change your skin (outfit) first.

1. INSTALL BEFORE
- ViGEmBus driver (the controllers reach the game as a virtual Xbox pad):
  https://github.com/nefarius/ViGEmBus/releases/download/v1.22.0/ViGEmBus_1.22.0_x64_x86_arm64.exe
- An OpenXR runtime set as the system default. Strongly recommended: Virtual Desktop with VDXR
  (Virtual Desktop Streamer > OpenXR Runtime: VDXR), tested on a Quest 3. Quest Link and other OpenXR runtimes should
  work but are untested; SteamVR works but is not recommended.
- An NVIDIA RTX graphics card (the mod uses DLSS). Other cards can try FSR instead: see "Upscaler" in 4.

STRONGLY RECOMMENDED (foliage: trees and grass judder at a low frame rate and smear in a compressed stream)
- OFXR Bridge (frame generation for OpenXR games; the mod works with it, DLSS frame generation included):
  https://github.com/tig3rmast3r/OFXR-Bridge/releases
- A high-bitrate codec when streaming (Quest with Virtual Desktop or Quest Link). In Virtual Desktop: H.264+ at
  300-400 Mbps if your Wi-Fi holds it, or AV1 10-bit at about 200 Mbps, with automatic bitrate turned off.

2. FIND THE GAME FOLDER (the folder that holds the "bin" and "data_final" folders; FarCry5.exe is in bin)
- Steam: in the Steam library right-click Far Cry 5 > Manage > Browse local files.
  Usually: C:\Program Files (x86)\Steam\steamapps\common\FarCry5
  (or <your Steam library folder>\steamapps\common\FarCry5 on another drive).
- Ubisoft Connect: Games > Far Cry 5 > Properties (or Manage) > Local files: "Open folder".
  Usually: C:\Program Files (x86)\Ubisoft\Ubisoft Game Launcher\games\Far Cry 5
- Epic Games Store: Library > Far Cry 5 > the three dots > Manage > Installation (folder icon).
  Usually: C:\Program Files\Epic Games\FarCry5

3. INSTALL THE MOD
- The zip holds one folder, "bin", laid out like the game's. Extract the zip into the game folder (or drag the zip's
  bin folder onto the game folder) and let Windows merge the folders. Every file lands in the game's bin folder, next
  to FarCry5.exe. The mod itself is dxgi.dll, openxr_loader.dll, nvngx_dlss.dll, FC5VR_Launcher.exe and
  fc5vr_settings.txt; the other .txt files are to read. A mod manager that installs into the game folder works too.
- Check: dxgi.dll and FC5VR_Launcher.exe must sit next to FarCry5.exe. If you see bin\bin\dxgi.dll, the zip went
  one folder too deep: move the files of the inner bin up into the game's bin.
  Under C:\Program Files (the usual Ubisoft Connect place) Windows asks for administrator permission: allow it.
  The launcher's install checks then say whether the mod can save its settings and log there ("Install folder");
  if not, they say how to move the game out of the protected folder.
- If Windows asks, replace the old files. fc5vr_settings.txt holds the recommended mod settings: replace it when you
  update from an older version of the mod. If it is missing, the mod writes the same settings itself at the first start.
- Uninstall: in the game's bin folder delete dxgi.dll, openxr_loader.dll, nvngx_dlss.dll, FC5VR_Launcher.exe,
  the .txt files of this zip, every file and folder starting with fc5vr_, vr_config.txt and ref_ui.ini.
  If you added FSR, press Remove FSR in the launcher first.

4. START THE GAME WITH THE LAUNCHER
- Run FC5VR_Launcher.exe from the bin folder (a desktop shortcut to it is handy), pick your settings, press Play.
  Each choice has a short explanation under it in the launcher.
  Mode: VR (in the headset) or Flatscreen (the normal game on the monitor, the mod turned off).
  Rendering: Stereo (both eyes every frame, sharpest) or AFW (one eye per frame, faster; early experimental,
  with visible artifacts). F11 > Display > Rendering switches in game.
  Resolution multiplier: x1.0 to x2.0. Higher is sharper and slower. Start at x1.0.
  DLSS: keep it on. Native (DLAA) is the sharpest; Quality, Balanced and Performance are faster and softer.
  Upscaler: DLSS, or FSR for AMD, Intel or GTX cards (experimental). For FSR, download OptiScaler 0.9.4's .7z file
  (52 MB, free) from https://github.com/optiscaler/OptiScaler/releases/tag/v0.9.4 into your Downloads folder, then
  press Add FSR... in the launcher: it installs it. Pick FSR 3.1 (every card) or FSR through FFX (FSR 4 on Radeon
  RX 9000). Remove FSR deletes it again.
  Headset: pick yours. The mod reads its resolution and field of view from the headset; the launcher warns if your
  OpenXR runtime does not match the headset.
- Play starts the game the way your copy starts: the Steam copy through Steam, the Ubisoft Connect (or Epic) copy
  through its FarCry5.exe, which opens Ubisoft Connect to sign you in. Keep Steam or Ubisoft Connect running.
- Close the launcher with Close to keep your choices without starting the game. Starting the game the usual way
  (Play in Steam, Ubisoft Connect or Epic) also starts the mod, with the last choices made in the launcher.

5. REQUIRED GAME OPTIONS
The mod sets these for you in the game's options file (Documents\My Games\Far Cry 5\gamerprofile.xml) each time
the game starts in VR, also when you start it without the launcher; Play in VR sets them too. Your other options
are kept (the first time, a copy of the file is kept as gamerprofile.xml.fc5vr_backup). The log (fc5vr_log.txt)
says what was set in its [GameOptions] lines. To keep your own values, add the line "gameoptions off" to
fc5vr_settings.txt.
- Window mode: Borderless (not Fullscreen). In VR the mod makes the game's picture headset-sized in a window of
  its own, so exclusive Fullscreen is not needed and is not tested.
- Field of view: 120
- Anti-aliasing: SMAA
- V-Sync: Off
- Frame rate limit: Off
- Motion blur: Off
- Resolution scale: 100 %, dynamic resolution: Off
- HDR: Off
- Controls: the game's default gamepad layout (not checked by the launcher)
- Crosshair: Off (Options > Interface > Reticle: Off). The game's crosshair stays fixed in the middle of the HUD and
  does not follow the gun in your hand. To keep it, add the line "reticleoff off" to fc5vr_settings.txt.

What you see first: the intro videos, the main menu and loading screens show on a flat screen in the dark in front of
you (about 2 m wide, 2.5 m away). That is the mod working, not the game starting flat: the 3D world around you starts
once you are in the game (Continue or Load a save). F11 > HUD and menus > Menus, map and loading screens sets its
distance.

Tips: F11 (or both stick clicks) opens the mod's menu, at the Advanced level (its Main tab has the common
choices; "Settings shown" at the top switches to Basic or Debug). If the hands or legs look wrong, change
your skin (outfit) first. If the picture looks blurry on the very first start, restart the game once.
When something looks wrong, send what you did, Stereo or AFW, a short video if you can, and fc5vr_log.txt from the
bin folder (right after closing the game).

CONTROLS (the game's default gamepad layout; F11 > Layout always shows the current one)
Right controller          On foot                                        Driving
- Trigger                 Fire                                           Shoot (your sidearm or the vehicle's guns)
- Grip                    Hold the weapon (from the sling, a shoulder,   Near the wheel or stick: hand on it;
                          the hip or the chest)                          away from it: ready your sidearm
- A                       Jump (as the right stick up)                   Cars, quads, bikes, boats: accelerate
- B                       Quick press: manual reload; hold: heal;        Quick press: reload; hold: heal
                          closes tutorial pop-ups; with the left
                          trigger held: throw
- Stick                   Turn; up: jump; down: crouch / slide; in the   Helicopter: turn and pitch;
                          weapon wheel: pick a slot; with the left       passenger: turn
                          trigger held: D-pad
- Stick click             Melee / takedown                               Horn
Left controller           On foot                                        Driving
- Trigger                 Hold: the modifier (+ either stick: D-pad;     Aircraft: throttle (helicopters: up)
                          + right B: throw; + menu button: map);
                          fishing: reel
- Grip                    Modifier at the ear, two-handed hold, ammo     Aircraft: throttle down; near the wheel
                          from the left hip, work a handle, pump or      or stick: hand on it
                          bolt, take the bow
- X                       Weapon wheel (hold, pick with the right stick) Brake / reverse (held); quick double
                                                                         press, held: handbrake
- Y                       Reload (the game's reload) / hold: use         Hold: get in / out
- Stick                   Move                                           Steer
- Stick click             Sprint                                         Auto-drive
- Menu button             Short press: map; hold: pause menu             The same
On foot, left trigger held: either stick is the D-pad (up: binoculars, left / right: companion orders, down: throw a
rock), right B throws, the menu button opens the map. The left grip pressed at your left ear, then held, does the
same on foot and in vehicles (there the right stick only: the D-pad, up: radio), and with the left stick click it
switches the flat screen.

KEYS
- F11: open / close the mod's menu (or click both sticks). In the headset point with the controller and press A or
  the trigger; the right stick scrolls. "Settings shown" at the top picks Basic, Advanced or Debug.
- F9: recenter the view (holding the Meta button, or Virtual Desktop's recenter, also recenters the game).
- F7: motion controls on / off.
- F12: flat screen on / off (or the left grip pressed at your left ear + left stick click).

IF THE GAME DOES NOT START IN VR (it closes, stays black, or starts flat)
- A flat screen in the dark in the headset during the menus is normal (see "What you see first" above).
- Ubisoft Connect copies: Ubisoft Connect restarts the game from the folder it has registered. The mod must be in
  that copy's bin folder (Ubisoft Connect > Far Cry 5 > Properties shows it). Keep Ubisoft Connect open and signed in
  before Play: when it waits for a sign-in, an update or a cloud save choice on the desktop, the game does not start.
- Start it with FC5VR_Launcher.exe. After Play the launcher waits, minimised, until the game closes. If the game
  closed during the start, crashed, or VR never started, it says so and offers to save a report:
  FC5VR_report_<date>.zip in the bin folder (the folder opens with it selected). Send that zip.
  The launcher's "Make a report" button makes the same zip at any time (for example after a start that hung).
- The zip holds the mod's log (fc5vr_log.txt: how far the start got, step by step), the mod's crash report and
  dump when it wrote one (fc5vr_logs\crash_<date>.txt and .dmp), the mod's settings files, your VR runtime's log,
  your system details (Windows, graphics card and driver, OpenXR runtime and layers, Visual C++ runtime, ViGEmBus,
  the DLLs in bin) and Windows' error events for Far Cry 5. Nothing is uploaded: you send it yourself.
- Before Play, read the warnings under Headset in the launcher: a missing OpenXR runtime, other mods' DLLs in bin
  (openvr_api.dll, d3d11.dll, dinput8.dll, version.dll, winmm.dll, ReShade), an old or missing Visual C++ runtime or a
  missing ViGEmBus driver can each stop VR from starting.

Thanks to the Flat2VR community and to every project this mod builds on: see ACKNOWLEDGMENTS.txt.
