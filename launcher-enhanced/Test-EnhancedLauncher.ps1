param([string]$Scripts,[string]$Work)
$ErrorActionPreference='Stop'
Set-StrictMode -Version 2
. (Join-Path $Scripts 'Runtime.ps1')
function Assert-Launcher($Condition,$Message){if(-not $Condition){throw $Message}}
function New-TestFile($Path,$Text='{}'){
    [void][IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($Path))
    [IO.File]::WriteAllText($Path,$Text)
    return $Path
}
$root=Join-Path $Work 'fixtures'
$vd=New-TestFile (Join-Path $root 'custom\OpenXR\virtualdesktop-openxr.json')
$steam=New-TestFile (Join-Path $root 'extra library\steamapps\common\SteamVR\steamxr_win64.json')
$source=@{active=$steam;available=@('bad', $vd);steam=@();programFiles=$root}
Assert-Launcher ((Get-OpenXRInfo VDXR $source).path -eq $vd) 'VDXR ignored available runtimes'
Assert-Launcher ((Get-OpenXRInfo SteamVR $source).path -eq $steam) 'Active SteamVR not found'
$source.active=$vd
$source.available=@($steam)
Assert-Launcher ((Get-OpenXRInfo SteamVR $source).path -eq $steam) 'SteamVR ignored available runtimes'
$source.available=@(New-TestFile (Join-Path $root 'SteamVR\steamxr_win32.json'))
Assert-Launcher ((Get-OpenXRInfo SteamVR $source).runtime -eq 'Missing') 'Accepted wrong runtime'
$source.steam=@((Join-Path $root 'Steam'))
$library=(Join-Path $root 'extra library').Replace('\','\\')
[void](New-TestFile (Join-Path $root 'Steam\steamapps\libraryfolders.vdf') ('"path" "'+$library+'"'))
Assert-Launcher ((Get-OpenXRInfo SteamVR $source).path -eq $steam) 'Steam library resolution'
$source.active=$null
$default=New-TestFile (Join-Path $root 'Virtual Desktop Streamer\OpenXR\virtualdesktop-openxr.json')
Assert-Launcher ((Get-OpenXRInfo VDXR $source).path -eq $default) 'Default VD location'
'PASS runtime manifests, inactive targets, Steam libraries and wrong-architecture rejection'

$kit=Join-Path $root 'internal'
$prefsPath=New-TestFile (Join-Path $kit 'state\user-prefs.json') '{"frameGen":false,"overlay":true,"SteamVRAcknowledged":true,"VDXRAcknowledged":true}'
Assert-Launcher ((Get-UserPrefs $kit).preferredRuntime -eq 'VDXR') 'Old preferences'
foreach($target in 'SteamVR','VDXR'){
    & (Join-Path $Scripts 'Manage.ps1') -InstallRoot $root -Action SelectRuntime -Runtime $target
    $prefs=Get-UserPrefs $kit
    Assert-Launcher ($prefs.preferredRuntime -eq $target -and -not $prefs.frameGen -and $prefs.overlay -and
        $prefs.VDXRAcknowledged -and $prefs.SteamVRAcknowledged) 'Preferences round trip'
}
[void](New-TestFile $prefsPath '{"preferredRuntime":"Other"}')
Assert-Launcher ((Get-UserPrefs $kit).preferredRuntime -eq 'VDXR') 'Invalid preference fallback'
'PASS preferredRuntime persistence and legacy preferences'

# Fake RegistryKey, fake process table and local fixture files only.
$key=[pscustomobject]@{Values=@{}}
$key | Add-Member ScriptMethod GetValueNames {return @($this.Values.Keys)}
$key | Add-Member ScriptMethod GetValue {param($Name) return $this.Values[$Name]}
$key | Add-Member ScriptMethod DeleteValue {param($Name,$Throw) $this.Values.Remove($Name)}
$dir=Join-Path $root 'temp'
$dead=New-TestFile (Join-Path $dir 'XR_APILAYER_OFXRBridge_manual-123-dead.json')
$nested=New-TestFile (Join-Path $dir 'nested\XR_APILAYER_OFXRBridge_manual-123-x.json')
$outside=New-TestFile (Join-Path $root 'XR_APILAYER_OFXRBridge_manual-123-outside.json')
$key.Values[$dead]=$key.Values[$nested]=$key.Values[$outside]=0
$keep=@('XR_APILAYER_OFXRBridge_manual-987-live.json','XR_APILAYER_OFXRBridge_manual-456-unknown.json',
    'XR_APILAYER_OFXRBridge_auto-123-x.json','other_manual-123-x.json','XR_APILAYER_OFXRBridge_manual-123-x.json.old')
foreach($file in $keep){$key.Values[(New-TestFile (Join-Path $dir $file))]=0}
Remove-DeadOfxrLayers $key $dir {param($OwnerId) if($OwnerId -eq 456){return $null};return $OwnerId -eq 987}
Assert-Launcher (-not $key.Values.ContainsKey($dead) -and -not [IO.File]::Exists($dead)) 'Stale OFXR registration'
Assert-Launcher (-not $key.Values.ContainsKey($nested) -and -not [IO.File]::Exists($nested)) 'Nested temp cleanup'
Assert-Launcher (-not $key.Values.ContainsKey($outside) -and [IO.File]::Exists($outside)) 'File outside temp deleted'
foreach($file in $keep){
    $path=Join-Path $dir $file
    Assert-Launcher ($key.Values.ContainsKey($path) -and [IO.File]::Exists($path)) 'Unrelated or live layer changed'
}
'PASS mock OFXR cleanup, live and unknown PID protection and path containment'

# Load only the named functions from entry points. Never run the game or installer.
. (Join-Path $Scripts 'Desktop-Shortcut.ps1')
. (Join-Path $Scripts 'Launcher-UI.ps1')
foreach($item in @(@('Play.ps1','StartChild'),@('Manage.ps1','Hash'))){
    $ast=[Management.Automation.Language.Parser]::ParseFile((Join-Path $Scripts $item[0]),[ref]$null,[ref]$null)
    $fn=$ast.Find({param($n) $n -is [Management.Automation.Language.FunctionDefinitionAst] -and $n.Name -eq $item[1]},$false)
    . ([scriptblock]::Create($fn.Extent.Text))
}
$state=@{installRoot=$root;desktop=(Join-Path $root 'Desktop');startMenu=(Join-Path $root 'Start Menu');createdMenu=$true}
$exe=New-TestFile (Join-Path $root 'FC5VR.exe')
$links=@(Get-ShortcutLocations $state)
Assert-Launcher ($links.Count -eq 3 -and !$links[0].argument -and !$links[1].argument -and $links[2].argument -eq '--launcher') 'Shortcut arguments'
$shell=New-Object -ComObject WScript.Shell
try {
    New-CustomerShortcuts $state
    foreach($link in $links){
        $file=Join-Path $link.folder $link.name
        $saved=$shell.CreateShortcut($file)
        try {
            Assert-Launcher ($saved.TargetPath -eq $exe -and $saved.Arguments -eq $link.argument) 'Shortcut target or arguments'
            if($link.id -eq 'settings'){continue}
            $saved.Arguments='--play'
            $saved.Save()
        } finally {[void][Runtime.InteropServices.Marshal]::FinalReleaseComObject($saved)}
        $record=Join-Path $kit ('state\shortcut-'+$link.id+'.json')
        Write-AtomicText $record (@{path=$file;sha256=(Hash $file)} | ConvertTo-Json)
    }
    New-CustomerShortcuts $state
    foreach($link in $links[0..1]){
        $file=Join-Path $link.folder $link.name
        $saved=$shell.CreateShortcut($file)
        try {Assert-Launcher ($saved.TargetPath -eq $exe -and !$saved.Arguments) 'Owned --play shortcut migration'}
        finally {[void][Runtime.InteropServices.Marshal]::FinalReleaseComObject($saved)}
    }
    Remove-CustomerShortcuts $state
    foreach($link in $links){Assert-Launcher (-not (Test-Path -LiteralPath (Join-Path $link.folder $link.name))) 'Shortcut ownership record'}
} finally {[void][Runtime.InteropServices.Marshal]::FinalReleaseComObject($shell)}
'PASS desktop and Start Menu shortcut creation, migration and ownership'

$helper=Join-Path $Work 'LauncherSmoke.exe'
$both=@{active=$vd;available=@($steam);steam=@();programFiles=$root}
$onlyVd=@{active=$vd;available=@();steam=@();programFiles=$root}
$targetFile=Join-Path $Work 'target.txt'
$trace=Join-Path $Work 'probes.txt'
foreach($case in @(
    @{preferred='VDXR';explicit='';ready=$steam;expected=$steam;order=@($vd,$steam)}
    @{preferred='SteamVR';explicit='';ready=$vd;expected=$vd;order=@($steam,$vd)}
    @{preferred='VDXR';explicit='';ready='none';expected=$vd;order=@($vd,$steam)}
    @{preferred='SteamVR';explicit='';ready=$steam;expected=$steam;order=@($steam)}
    @{preferred='VDXR';explicit='SteamVR';ready=$vd;expected=$steam;order=@()}
    @{preferred='VDXR';explicit='VDXR';ready=$steam;expected=$vd;order=@()}
)){
    [IO.File]::WriteAllText($trace,'')
    [IO.File]::WriteAllText($targetFile,$case.ready)
    $result=Resolve-PlayRuntime -PreferredRuntime $case.preferred -Runtime $case.explicit -HelperPath $helper -Sources $both
    Assert-Launcher ($result.path -eq $case.expected) 'Unexpected runtime selection'
    Assert-Launcher (([IO.File]::ReadAllLines($trace) -join '|') -eq ($case.order -join '|')) 'Wrong probe order or explicit runtime probed'
}
[IO.File]::WriteAllText($targetFile,'none')
[IO.File]::WriteAllText($trace,'')
$result=Resolve-PlayRuntime -PreferredRuntime VDXR -HelperPath $helper -Sources $onlyVd
Assert-Launcher ($result.path -eq $vd -and [IO.File]::ReadAllText($trace).Trim() -eq $vd) 'Missing alternative was probed'
'PASS one-second runtime probes, fallback both ways, neither ready, preferred ready, explicit and missing alternative'

$card=[pscustomobject]@{Form=[pscustomobject]@{Visible=$true;IsDisposed=$true};Cancelled=$false;SwitchTo=$null;SwitchButton=@{Enabled=$true;Visible=$true}}
$sharedOfxr=$Work
$debugEnabled=$CaptureFreezeDump=$false
foreach($path in $vd,$steam){
    $xr=[pscustomobject]@{path=$path}
    [IO.File]::WriteAllText((Join-Path $Work 'target.txt'),$path)
    $child=StartChild $helper $Work
    try {Assert-Launcher ($child.WaitForExit(5000) -and $child.ExitCode -eq 0) 'Child runtime inheritance'}
    finally {$child.Dispose()}
    Wait-CustomerHeadset -Root $Work -Card $card -HelperPath $helper -HelperArguments '--probe' -RuntimePath $path
}
'PASS both runtime paths inherited by isolated waiter and launch children'

# Construct actual controls without showing the form. Dispatch the real button
# event while the worker is sleeping and confirm it is gone before switching.
$card=New-CustomerLaunchCard
$form=$card.Form
$timer=[Windows.Forms.Timer]::new()
try {
    $vdInfo=Get-OpenXRInfo VDXR $both
    $steamInfo=Get-OpenXRInfo SteamVR $both
    Set-CustomerWaitRuntime $card (Get-OpenXRInfo VDXR $onlyVd)
    Assert-Launcher (-not $card.SwitchButton.Enabled) 'Switch enabled without a manifest'
    Set-CustomerWaitRuntime $card $vdInfo
    Assert-Launcher ($card.Detail.Text.Contains('VDXR') -and $card.SwitchButton.Text -eq 'Switch to SteamVR' -and $card.SwitchButton.Enabled) 'VDXR wait state'
    $workerFile=Join-Path $Work 'worker.txt'
    [IO.File]::Delete($workerFile)
    $click=$card.SwitchButton.GetType().GetMethod('OnClick',[Reflection.BindingFlags]'Instance,NonPublic')
    $timer.Interval=50
    $timer.Add_Tick({
        if([IO.File]::Exists($workerFile)){
            $this.Stop()
            [void]$click.Invoke($card.SwitchButton,@([EventArgs]::Empty))
        }
    })
    $card.Form=[pscustomobject]@{Visible=$true;IsDisposed=$true}
    $timer.Start()
    Wait-CustomerHeadset -Root $Work -Card $card -HelperPath $helper -HelperArguments '--wait' -RuntimePath $vd
    $card.Form=$form
    $workerId=[int][IO.File]::ReadAllText($workerFile)
    Assert-Launcher (-not (Get-Process -Id $workerId -ErrorAction SilentlyContinue)) 'Orphaned waiter'
    Assert-Launcher ($card.SwitchTo -eq 'SteamVR' -and !$card.Cancelled -and !$card.SwitchButton.Enabled) 'Switch was treated as cancellation'
    Set-CustomerWaitRuntime $card $steamInfo
    Assert-Launcher (!$card.SwitchTo -and $card.Detail.Text.Contains('SteamVR') -and $card.SwitchButton.Text -eq 'Switch to Virtual Desktop') 'SteamVR wait state'
    [void]$click.Invoke($card.SwitchButton,@([EventArgs]::Empty))
    Assert-Launcher ($card.SwitchTo -eq 'VDXR') 'Switch back to VDXR'
    Assert-Launcher (!$form.Visible) 'Unexpected visible test window'
} finally {$timer.Dispose();$form.Dispose()}
'PASS hidden waiting card, both switch directions, unavailable manifest and active worker cleanup'

# Exercise the same wait entry point used after a switch, with no VR processes.
& {
    $server=@{running=$false;starts=0;waits=0;path=$null}
    function Get-Process($Name){
        Assert-Launcher ($Name -eq 'vrserver') 'Unexpected process query'
        if($server.running){return $true}
    }
    function Start-TargetSteamVR($Info){
        Assert-Launcher ($Info.path -eq $steam) 'Wrong SteamVR startup manifest'
        $server.starts++
        $server.running=$true
    }
    function Wait-CustomerHeadset($Root,$Card,$RuntimePath){
        $server.waits++
        $server.path=$RuntimePath
    }
    $testCard=[pscustomobject]@{
        Form=@{Visible=$true;IsDisposed=$false};Cancelled=$false;SwitchTo=$null
        SwitchButton=@{};Title=@{};Detail=@{};Status=@{}
    }
    Wait-CustomerRuntime -Root $Work -Card $testCard -Info $steamInfo
    Assert-Launcher ($server.starts -eq 1 -and $server.waits -eq 1 -and $server.path -eq $steam) 'Cold SteamVR switch'
    Wait-CustomerRuntime -Root $Work -Card $testCard -Info $steamInfo
    Assert-Launcher ($server.starts -eq 1 -and $server.waits -eq 2) 'Restarted a running SteamVR server'
    $server.running=$false
    Wait-CustomerRuntime -Root $Work -Card $testCard -Info $vdInfo
    Assert-Launcher ($server.starts -eq 1 -and $server.waits -eq 3 -and $server.path -eq $vd) 'VDXR switch'
}
'PASS simulated SteamVR startup, running server reuse and VDXR switch back'
