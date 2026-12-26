param([ValidateSet('VDXR','SteamVR')][string]$Runtime,[switch]$PreflightOnly,[switch]$NoOfxr,[switch]$ShowSetup,[switch]$DebugOnce,[switch]$CaptureFreezeDump)
$ErrorActionPreference='Stop'
$scripts=$PSScriptRoot
$kit=if((Split-Path $scripts -Leaf) -eq 'scripts'){Split-Path $scripts -Parent}else{Join-Path $scripts 'internal'}
. (Join-Path $scripts 'Runtime.ps1')
. (Join-Path $scripts 'Launcher-UI.ps1')
try {
$s=Get-Content -LiteralPath (Join-Path $kit 'installation.json') -Raw -Encoding UTF8|ConvertFrom-Json
$bin=Join-Path $s.gameRoot 'bin'
$plan=& (Join-Path $scripts 'LaunchPlan.ps1') -GameRoot $s.gameRoot
. (Join-Path $scripts 'ProfileSession.ps1')
$sharedOfxr=Join-Path $env:LOCALAPPDATA 'ofxr-bridge'
& (Join-Path $scripts 'Manage.ps1') -Action Verify
if($PreflightOnly){$plan|ConvertTo-Json -Compress;'PASS portable renderer/OFXR/waiter stack; no runtime registration or game launch performed.';exit}
if($ShowSetup){& (Join-Path $scripts 'Setup-Reminder.ps1') -Force}
. (Join-Path $scripts 'Debug-Session.ps1') -LibraryOnly
$debugEnabled=[bool]($DebugOnce -or (Get-DebugEnabled $kit))
if($CaptureFreezeDump -and -not $debugEnabled){throw 'Freeze capture requires debug logging. Use -DebugOnce -CaptureFreezeDump only when requested for diagnosis.'}
if($CaptureFreezeDump -and $plan.method -eq 'uri'){throw 'Explicit freeze capture is supported only for direct launches.'}
if($CaptureFreezeDump -and -not(Get-Command cdb.exe -ErrorAction SilentlyContinue)){throw 'Explicit freeze capture requires an installed cdb.exe on PATH.'}
$sessionStarted=[datetime]::UtcNow;$game=$null
if($plan.method -eq 'uri') {
    foreach($keyPath in @('HKCU:\SOFTWARE\Khronos\OpenXR\1\ApiLayers\Implicit','HKLM:\SOFTWARE\Khronos\OpenXR\1\ApiLayers\Implicit')) {
        $key=Get-Item -LiteralPath $keyPath -ErrorAction SilentlyContinue
        if($key){foreach($name in $key.GetValueNames()){if($name -match 'fc5[_-]hands' -and $key.GetValue($name) -eq 0){throw 'A separate fc5-hands layer is active. Disable it with its own manager before storefront launch; an already-running storefront cannot inherit our per-process isolation. No global layer was changed.'}}}
    }
}
if(Get-Process FarCry5,OFXRBridgeTray -ErrorAction SilentlyContinue){throw 'Close the game and other OFXR sessions first.'}
if(-not(Get-Service ViGEmBus -ErrorAction SilentlyContinue)){throw 'ViGEmBus is missing. Run the bundled prerequisite installer, then reboot if requested.'}
if(-not(Test-Path "$env:WINDIR\System32\vcruntime140_1.dll")){throw 'Install the bundled Visual C++ x64 runtime first.'}
function Write-RuntimeSelection($Message){
    $Message
    Add-Content -LiteralPath (Join-Path $kit 'state\launcher.log') -Value "$([datetime]::UtcNow.ToString('o')) $Message" -Encoding UTF8
}
if(-not [IO.File]::Exists($s.profilePath)){throw 'Run Far Cry 5 normally once to create gamerprofile.xml, then close it and try again.'}
function Layers {
    foreach($p in @('HKCU:\SOFTWARE\Khronos\OpenXR\1\ApiLayers\Implicit','HKLM:\SOFTWARE\Khronos\OpenXR\1\ApiLayers\Implicit')) {
        $k=Get-Item -LiteralPath $p -ErrorAction SilentlyContinue
        if($k){foreach($n in $k.GetValueNames()){if($n -match 'ofxr' -and $k.GetValue($n) -eq 0){$n}}}
    }
}
$mutex=New-Object Threading.Mutex($false,'Local\FCVVR_Repack.CustomerLaunch')
$owned=$false;$tray=$null;$profilesStaged=$false;$launchCard=$null;$restoreDebug=$false
function StartChild($exe,$cwd) {
    $p=New-Object Diagnostics.ProcessStartInfo $exe;$p.WorkingDirectory=$cwd;$p.UseShellExecute=$false;$p.CreateNoWindow=$true
    $p.EnvironmentVariables['XR_RUNTIME_JSON']=$xr.path
    $p.EnvironmentVariables['OFXR_BRIDGE_PROFILE_DIR']=$sharedOfxr
    # Never inherit developer logging/dump opt-ins into a normal customer session.
    $p.EnvironmentVariables.Remove('FC5VR_FREEZE_DEBUGGER')
    $p.EnvironmentVariables['FC5VR_DEBUG_LOGGING']=if($debugEnabled){'1'}else{'0'}
    if($CaptureFreezeDump){$p.EnvironmentVariables['FC5VR_FREEZE_DEBUGGER']=(Get-Command cdb.exe -ErrorAction Stop).Source}
    [Diagnostics.Process]::Start($p)
}
try {
    try{$owned=$mutex.WaitOne(0)}catch [Threading.AbandonedMutexException]{$owned=$true}
    if(-not $owned){throw 'A customer launcher is already waiting or running.'}
    Clear-StaleOfxrRegistrations
    if(@(Layers).Count){throw 'An OFXR registration is already active. Disable it in its owning tray first.'}
    $prefs=Get-UserPrefs $kit
    $xr=Resolve-PlayRuntime -PreferredRuntime $prefs.preferredRuntime -Runtime $Runtime -HelperPath (Join-Path $kit 'helpers\wait_headset.exe')
    if($xr.runtime -eq 'Missing'){
        $requested=if($Runtime){$Runtime}else{$prefs.preferredRuntime}
        throw "No installed $requested OpenXR manifest found. Check the selected runtime installation."
    }
    if(-not $Runtime -and $xr.runtime -ne $prefs.preferredRuntime){
        Write-RuntimeSelection "Auto-detected headset on $($xr.runtime) for this launch. Saved preference: $($prefs.preferredRuntime)."
    }
    "Selected OpenXR manifest: $($xr.path)"
    $useOfxr=$prefs.frameGen -and -not $NoOfxr
    if($useOfxr -and -not (Show-FrameGenWarning $kit $prefs $xr.runtime -Launching)){return}
    & (Join-Path $scripts 'Manage.ps1') -Action BackupProfile
    $layout=Read-Layout $s
    if($layout -and $layout.Value -ne '0'){
        $choice=Show-CustomerChoice 'Gamepad layout' "ControllerLayout is $($layout.Value). VVR expects the default Xbox controls." @('Back up & set to Default (0)','Continue without changing','Cancel')
        if($choice -eq 0){& (Join-Path $scripts 'Manage.ps1') -Action FixControllerLayout}
        elseif($choice -ne 1){return}
    }
    if(Get-Process DS4Windows -ErrorAction SilentlyContinue){
        $choice=Show-CustomerChoice 'Controller warning' "DS4Windows is running and can interfere with VVR's virtual Xbox controller. Close DS4Windows from your system tray for best results." @('Continue anyway','Cancel launch')
        if($choice -ne 0){return}
    }
    'Waiting for headset connection. Use Cancel on the connection card to stop.'
    $launchCard=New-CustomerLaunchCard
    while($true){
        Wait-CustomerRuntime -Root $kit -Card $launchCard -Info $xr
        if(-not $launchCard.SwitchTo){break}
        $launchCard.Form.Hide()
        $xr=Get-OpenXRInfo -Runtime $launchCard.SwitchTo
        if(-not $xr.path){throw "The $($launchCard.SwitchTo) OpenXR manifest is no longer installed."}
        Write-RuntimeSelection "Switched to $($xr.runtime) for this launch. OpenXR manifest: $($xr.path)"
        if($useOfxr -and -not (Show-FrameGenWarning $kit $prefs $xr.runtime -Launching)){return}
    }
    'Headset ready.'
    & (Join-Path $scripts 'Manage.ps1') -Action Verify
    if(Get-Process FarCry5,OFXRBridgeTray -ErrorAction SilentlyContinue){throw 'A game/OFXR session started while waiting; refusing overlap.'}
    if(@(Layers).Count){throw 'Another OFXR layer became active while waiting.'}
    if((Get-OpenXRInfo -Runtime $xr.runtime).path -ne $xr.path){throw 'OpenXR runtime changed while waiting. Start Play again to check the new runtime.'}
    $currentPrefs=Get-UserPrefs $kit
    if(-not $NoOfxr -and $currentPrefs.frameGen -ne $prefs.frameGen){
        throw 'Frame Gen changed while waiting. Start Play again to use your new setting.'
    }
    Restore-OfxrProfiles $kit $sharedOfxr
    Sync-OfxrPreferences $kit $currentPrefs
    $restoreDebug=[bool]$DebugOnce
    Initialize-DebugSession $kit $bin $debugEnabled
    $sessionStarted=[datetime]::UtcNow
    if($useOfxr) {
        Update-CustomerLaunchCard $launchCard 'Starting the VR bridge' 'Your headset is connected. Preparing OFXR for this game.' 'HEADSET CONNECTED'
        Start-OfxrProfiles $kit $sharedOfxr;$profilesStaged=$true
        Set-DebugRuntimeLogging $sharedOfxr $debugEnabled
        $tray=StartChild (Join-Path $kit 'ofxr\OFXRBridgeTray.exe') (Join-Path $kit 'ofxr')
        $ready=$false
        for($i=0;$i -lt 60;$i++){[Windows.Forms.Application]::DoEvents();if($launchCard.Cancelled){throw [OperationCanceledException]::new('Launch cancelled before starting game.')};if($tray.HasExited){throw 'OFXR exited before activation.'};if(@(Layers|Where-Object {$_ -match ('manual-'+$tray.Id+'-')}).Count){$ready=$true;break};Start-Sleep -Milliseconds 500}
        if(-not $ready){throw 'OFXR activation was not verified. Game not started.'}
    }
    Update-CustomerLaunchCard $launchCard 'Launching Far Cry 5' 'Starting your selected game installation with Far Cry VVR 1.1.4-nightly. This can take a moment.' 'READY TO START'
    if($launchCard.Cancelled){throw [OperationCanceledException]::new('Launch cancelled before starting game.')}
    'Launching through '+$plan.store
    if($plan.method -eq 'uri'){
        $notice='An already-running storefront cannot inherit XR_RUNTIME_JSON. The game may use the system runtime.'
        Write-Warning $notice
        Add-Content -LiteralPath (Join-Path $kit 'state\launcher.log') -Value "$([datetime]::UtcNow.ToString('o')) $notice" -Encoding UTF8
        $old=$env:XR_RUNTIME_JSON
        try {$env:XR_RUNTIME_JSON=$xr.path;Start-Process -FilePath $plan.target|Out-Null}
        finally {$env:XR_RUNTIME_JSON=$old}
    }else{$starter=StartChild $plan.target $bin}
    $launchCard.CanClose=$true;$launchCard.Cancel.Text='Hide'
    $game=$null
    for($i=0;$i -lt 180;$i++) {
        [Windows.Forms.Application]::DoEvents()
        $all=@(Get-Process FarCry5 -ErrorAction SilentlyContinue)
        foreach($p in $all){if($p.Path -eq $plan.expectedExe){$game=$p;break}}
        if($game){break}
        if($all.Count){throw 'A different Far Cry 5 installation started; no game process was terminated. Close it before retrying.'}
        Start-Sleep -Seconds 1
    }
    if(-not $game){throw 'Game did not appear within three minutes. Check the storefront login/account link. No launch success claimed.'}
    'Game PID '+$game.Id
    Close-CustomerLaunchCard $launchCard
    $foregroundSent=$false
    $settle=[Diagnostics.Stopwatch]::StartNew()
    $startupDeadline=[datetime]::UtcNow.AddMinutes(3)
    while($settle.Elapsed.TotalSeconds -lt 30 -and [datetime]::UtcNow -lt $startupDeadline){
        [Windows.Forms.Application]::DoEvents();Start-Sleep -Milliseconds 200;$game.Refresh()
        if(-not $foregroundSent -and -not $game.HasExited -and $game.MainWindowHandle -ne [IntPtr]::Zero){
            [void][CustomRenderDialogVisibility]::SetForegroundWindow($game.MainWindowHandle)
            $foregroundSent=$true
        }
        if($game.HasExited){
            # Storefront bootstrap processes may hand off to another same-path PID.
            $replacement=$null
            for($retry=0;$retry -lt 25;$retry++){
                $replacement=Get-Process FarCry5 -ErrorAction SilentlyContinue|Where-Object {$_.Id -ne $game.Id -and $_.Path -eq $plan.expectedExe}|Select-Object -First 1
                if($replacement){break};[Windows.Forms.Application]::DoEvents();Start-Sleep -Milliseconds 200
            }
            if(-not $replacement){break}
            $game=$replacement;$settle.Restart();'Game handoff PID '+$game.Id
        }
    }
    if($game.HasExited){throw ('Far Cry 5 closed during startup (exit '+$game.ExitCode+'). See bin\fc5vr_logs for a crash report. No automatic retry was started.')}
    'Game remained open through startup monitoring; headset/play acceptance not inferred.'
    $game.WaitForExit()
    'Game exited with code '+$game.ExitCode
} finally {
    Close-CustomerLaunchCard $launchCard
    if($tray -and -not $tray.HasExited){if(-not $tray.CloseMainWindow() -or -not $tray.WaitForExit(5000)){Stop-Process -Id $tray.Id -ErrorAction SilentlyContinue}}
    if($tray){for($i=0;$i -lt 30;$i++){if(-not @(Layers).Count){break};Start-Sleep -Milliseconds 500};if(@(Layers).Count){Write-Warning 'OFXR registration remains; disable it with the owning tray before another VR session.'}}
    try {if($profilesStaged){
        Restore-OfxrProfiles $kit $sharedOfxr
        Sync-OfxrPreferences $kit (Get-UserPrefs $kit)
    }}
    finally {
        if($owned){$mutex.ReleaseMutex()};$mutex.Dispose()
        try {
            $feedbackReport=$null
            if($debugEnabled -and $game -and $game.HasExited){$feedbackReport=New-CombinedDebugReport $kit $bin $sessionStarted $game.Id ([string]$game.ExitCode)}
            # Restore the saved preference before a feedback dialog can be left open.
            if($restoreDebug -and -not(Get-Process FarCry5 -ErrorAction SilentlyContinue)){
                Initialize-DebugSession $kit $bin (Get-DebugEnabled $kit)
                $restoreDebug=$false
            }
            if($feedbackReport){Show-DebugFeedback $true $kit $bin $sessionStarted $game.Id ([string]$game.ExitCode) $feedbackReport}
        } catch {Write-Warning ('Feedback report failed: '+$_.Exception.Message)}
        finally {
            if($restoreDebug -and -not(Get-Process FarCry5 -ErrorAction SilentlyContinue)){Initialize-DebugSession $kit $bin (Get-DebugEnabled $kit)}
        }
    }
}
} catch {
    if($_.Exception -is [OperationCanceledException]){'Launch cancelled.';return}
    if(-not $PreflightOnly){Show-CustomerLaunchError $_.Exception.Message; 'FC5VR_ERROR_SHOWN'}
    throw
}
