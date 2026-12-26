Far Cry 5 VR (VVR v1.1.4-nightly)

Getting started

1. Run the EasyInstall EXE. For the portable ZIP, extract the entire folder
   and run Setup.exe. Keep FC5VR.exe and internal together.
2. Check the detected folder. It should contain bin and data_final.
   Under Advanced you can choose an empty tool folder outside the game.
   Uninstall any earlier EasyInstall copy first.
3. Select Install Far Cry 5 VR. Leave the local save backup checked to copy
   bin\SAVES. The launcher keeps profile backups in internal\state.
4. Open Launcher > Prerequisites / Diagnostics. Install ViGEmBus and
   Visual C++ x64 if missing. Restart if prompted. Run Far Cry 5 normally
   once if you need to create a game profile.
5. Connect your headset. Choose Virtual Desktop (VDXR) or SteamVR and
   select Play in VR. Press F11 for the VR menu. Use the top-right X to
   close it. Open Far Cry 5 VR Settings from Start to return to the launcher.

VVR manages graphics options at startup. The launcher can back up your
profile and set your gamepad layout to Default (0). Select Official VVR
Launcher for Homard's settings.

Frame Gen starts OFXR Bridge. When using it, turn off Synchronous Spacewarp
in Virtual Desktop or Motion Smoothing in SteamVR. The launcher leaves the
system OpenXR default alone. The OFXR counter starts hidden.

Play checks your preferred runtime first. If only the other runtime has
a ready headset, Play can use it for this session. Selecting a runtime
explicitly pins that choice. You can also switch on the waiting screen.
A running storefront may launch the game with the system runtime instead.

Command line (from the installed tool folder)

FC5VR.exe --launcher            Open settings
FC5VR.exe --play                Wait for a headset and play
FC5VR.exe --play -Runtime VDXR  Select Virtual Desktop for this launch
FC5VR.exe --play -Runtime SteamVR
FC5VR.exe --play -NoOfxr        Skip OFXR for one launch
FC5VR.exe --play -ShowSetup     Open the guide before playing
FC5VR.exe --play -DebugOnce     Collect diagnostics for this session
FC5VR.exe --setup               Open the optional guide
FC5VR.exe --official-launcher   Open Homard's launcher
FC5VR.exe --verify              Check installed files
FC5VR.exe --uninstall           Review removal and confirm

Review reports in internal\feedback before sharing. Nothing is uploaded.

Removal

Close the game and OFXR. Choose Uninstall in the launcher or Windows
Installed Apps. This removes unchanged mod files and owned shortcuts.
If only the launcher changed the gamepad layout, it restores the original
profile. Later edits, saves and logs stay in place. Keep the tool folder
until you've reviewed the backups in internal\state.

Credits and notices

Based on Homard's Far Cry VVR v1.1.4-nightly. This package replaces dxgi.dll and
retains the eight official companion files, including the original guide.
https://github.com/Homflattovr/FarcryVVR_Release
See internal\licenses for the MIT licence, acknowledgments and NVIDIA
DLSS licence. NVIDIA components retain their vendor terms.

OFXR Bridge 0.3.1 v681 provides optional frame generation.
https://github.com/tig3rmast3r/OFXR-Bridge
See internal\ofxr\LICENSE and internal\ofxr\licenses for GPL-3.0,
original OFXR LGPL-3.0, NVIDIA DLSS and other component notices.
See internal\sources for OFXR-v681-source.zip and wait_headset.cpp.
