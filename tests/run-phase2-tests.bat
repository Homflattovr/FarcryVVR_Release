@echo off
setlocal
cd /d "%~dp0" || exit /b 1
set "OUT=%~dp0..\fc5vr\build\phase2-tests"
if not exist "%OUT%" mkdir "%OUT%" || exit /b 1
set "TMP=%OUT%"
set "TEMP=%OUT%"
set "PATH=%PATH%;%ProgramFiles(x86)%\Microsoft Visual Studio\Installer"
set "VCVARS=%ProgramFiles(x86)%\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat"
if not exist "%VCVARS%" for /f "usebackq delims=" %%i in (`vswhere.exe -version "[17.0,18.0)" -products * -latest -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VCVARS=%%i\VC\Auxiliary\Build\vcvars64.bat"
if not exist "%VCVARS%" (echo VS 2022 C++ tools unavailable & exit /b 1)
call "%VCVARS%" >nul || exit /b 1
cd /d "%~dp0" || exit /b 1
for %%t in (shutdown_tests desktop_input_v2_tests ofxr_control_tests dinput_filter_tests openxr_submission_tests) do (
    cl /nologo /EHsc /std:c++20 /W4 /UNDEBUG "%%t.cpp" /Fo"%OUT%\%%t.obj" /Fe"%OUT%\%%t.exe" || exit /b 1
    "%OUT%\%%t.exe" || exit /b 1
)
set "IMGUI=%OUT%\imgui"
set "SRC=%~dp0..\fc5vr\src\FarCry5"
set "MH=%~dp0..\fc5vr\build\build-test-msvc\_deps\minhook-build\minhook.x64.lib"
powershell.exe -NoProfile -NonInteractive -ExecutionPolicy Bypass -File "%~dp0prepare-imgui.ps1" -Out "%IMGUI%" || exit /b 1
pushd "%OUT%" || exit /b 1
set "OPTIONS=/nologo /EHsc /std:c++latest /MD /UNDEBUG /DNOMINMAX /DWIN32_LEAN_AND_MEAN /DIMGUI_USE_WCHAR32 /I"%SRC%" /I"%IMGUI%" /I"%~dp0fixture""
cl %OPTIONS% "%~dp0shutdown_worker_tests.cpp" user32.lib /Feshutdown_worker_tests.exe || exit /b 1
shutdown_worker_tests.exe || exit /b 1
cl %OPTIONS% /Zs "%~dp0..\fc5vr\extern\vrframework\src\DInputHook.cpp" "%SRC%\FarCry5DesktopInput.cpp" "%SRC%\FarCry5OfxrControl.cpp" || exit /b 1
ml64 /nologo /c /Fochain.obj "%~dp0fixture\chain.asm" || exit /b 1
cl %OPTIONS% chain.obj ^
    "%~dp0phase2_fixture.cpp" "%SRC%\FarCry5VodkaStyle.cpp" "%IMGUI%\imgui.cpp" "%IMGUI%\imgui_draw.cpp" ^
    "%IMGUI%\imgui_tables.cpp" "%IMGUI%\imgui_widgets.cpp" "%MH%" user32.lib shell32.lib ole32.lib uuid.lib ^
    /Fephase2_fixture.exe || exit /b 1
phase2_fixture.exe || exit /b 1
popd
exit /b 0
