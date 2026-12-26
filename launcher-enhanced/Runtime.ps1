# Keep runtime discovery separate from resolution so tests need no registry.
function Get-RuntimeSources {
    $base='HKLM:\SOFTWARE\Khronos\OpenXR\1'
    $key=Get-Item -LiteralPath $base -ErrorAction SilentlyContinue
    $available=Get-Item -LiteralPath "$base\AvailableRuntimes" -ErrorAction SilentlyContinue
    $active=if($key){$key.GetValue('ActiveRuntime')}
    $files=if($available){$available.GetValueNames()}
    $steam=@(
        foreach($path in 'HKCU:\Software\Valve\Steam','HKLM:\SOFTWARE\WOW6432Node\Valve\Steam','HKLM:\SOFTWARE\Valve\Steam'){
            $k=Get-Item -LiteralPath $path -ErrorAction SilentlyContinue
            if($k){$k.GetValue('SteamPath');$k.GetValue('InstallPath')}
        }
        Join-Path ([Environment]::GetFolderPath('ProgramFilesX86')) 'Steam'
    )
    [pscustomobject]@{active=$active;available=$files;steam=$steam;programFiles=$env:ProgramFiles}
}

function Get-OpenXRInfo([ValidateSet('VDXR','SteamVR')]$Runtime='VDXR',$Sources=(Get-RuntimeSources)){
    $vd='virtualdesktop-openxr.json'
    $sv='steamxr_win64.json'
    $paths=@{}
    $candidates=@(
        $Sources.active
        $Sources.available
        foreach($sub in 'OpenXR','OpenXR\Win64','VDXR','VirtualDesktopXR',''){
            [IO.Path]::Combine($Sources.programFiles,'Virtual Desktop Streamer',$sub,$vd)
        }
        foreach($steam in $Sources.steam){
            if(-not $steam){continue}
            try {
                $rel='steamapps\common\SteamVR\steamxr_win64.json'
                [IO.Path]::Combine($steam,$rel)
                $vdf=Join-Path $steam 'steamapps\libraryfolders.vdf'
                if([IO.File]::Exists($vdf)){
                    foreach($line in [IO.File]::ReadAllLines($vdf)){
                        if($line -match '"(?:path|\d+)"\s+"([^"]+)"'){
                            [IO.Path]::Combine($Matches[1].Replace('\\','\'),$rel)
                        }
                    }
                }
            } catch {} # Offline or inaccessible Steam library.
        }
    )
    foreach($file in $candidates){
        if(-not $file){continue}
        try {
            $file=[Environment]::ExpandEnvironmentVariables($file.Trim('"'))
            $leaf=[IO.Path]::GetFileName($file)
            if($leaf -notin $vd,$sv -or $paths.ContainsKey($leaf)){continue}
            if([IO.Path]::IsPathRooted($file) -and [IO.File]::Exists($file)){
                $paths[$leaf]=[IO.Path]::GetFullPath($file)
            }
        } catch {}
    }
    $target=if($Runtime -eq 'SteamVR'){$sv}else{$vd}
    $kind=if($paths[$target]){$Runtime}else{'Missing'}
    [pscustomobject]@{runtime=$kind;path=$paths[$target];steamInstalled=[bool]$paths[$sv]
        vdPath=$paths[$vd];steamPath=$paths[$sv]}
}

function Get-OtherRuntime([ValidateSet('VDXR','SteamVR')]$Runtime){
    if($Runtime -eq 'SteamVR'){return 'VDXR'}
    return 'SteamVR'
}

function New-HeadsetStartInfo([string]$HelperPath,[string]$HelperArguments,[string]$RuntimePath){
    $info=[Diagnostics.ProcessStartInfo]::new($HelperPath,$HelperArguments)
    $info.UseShellExecute=$false
    $info.CreateNoWindow=$true
    $info.RedirectStandardOutput=$true
    $info.RedirectStandardError=$true
    if($RuntimePath){$info.EnvironmentVariables['XR_RUNTIME_JSON']=$RuntimePath}
    return $info
}

function Stop-HeadsetWorker($Worker){
    try {
        if(-not $Worker.HasExited){
            try {$Worker.Kill()} catch [InvalidOperationException] {if(-not $Worker.HasExited){throw}}
            $Worker.WaitForExit()
        }
    } finally {$Worker.Dispose()}
}

function Test-HeadsetReady([string]$HelperPath,[string]$RuntimePath){
    $worker=[Diagnostics.Process]::Start((New-HeadsetStartInfo $HelperPath '1' $RuntimePath))
    try {
        $worker.BeginOutputReadLine()
        $worker.BeginErrorReadLine()
        # The helper waits one second. Bound a stalled OpenXR initialization too.
        return ($worker.WaitForExit(6000) -and $worker.ExitCode -eq 0)
    } finally {Stop-HeadsetWorker $worker}
}

function Resolve-PlayRuntime([string]$PreferredRuntime,[string]$Runtime,[string]$HelperPath,$Sources=(Get-RuntimeSources)){
    if($Runtime){return Get-OpenXRInfo -Runtime $Runtime -Sources $Sources}
    $preferred=Get-OpenXRInfo -Runtime $PreferredRuntime -Sources $Sources
    if($preferred.path -and (Test-HeadsetReady $HelperPath $preferred.path)){return $preferred}
    $other=Get-OpenXRInfo -Runtime (Get-OtherRuntime $PreferredRuntime) -Sources $Sources
    if($other.path -and (Test-HeadsetReady $HelperPath $other.path)){return $other}
    return $preferred
}

function Start-TargetSteamVR($Info) {
    if($Info.runtime -ne 'SteamVR' -or (Get-Process vrserver -ErrorAction SilentlyContinue)){return}
    $bin=Join-Path (Split-Path $Info.path -Parent) 'bin\win64'
    $monitor=Join-Path $bin 'vrmonitor.exe'
    if(-not [IO.File]::Exists($monitor)){throw 'Start SteamVR, then press Play again. vrmonitor.exe was not found.'}
    $start=[Diagnostics.ProcessStartInfo]::new($monitor)
    $start.WorkingDirectory=$bin
    $start.UseShellExecute=$false
    $start.CreateNoWindow=$true
    $start.EnvironmentVariables['XR_RUNTIME_JSON']=$Info.path
    [Diagnostics.Process]::Start($start).Dispose()
}

# File deletion is stricter than deregistration. Never follow a junction out
# of the temp tree, even when a value has the correct bridge filename.
function Test-TemporaryManifest([string]$File,[string]$Root) {
    $dir=[IO.Path]::GetDirectoryName($File)
    if($dir -eq $Root){return $true}
    while($dir -and $dir.StartsWith($Root+'\',[StringComparison]::OrdinalIgnoreCase)){
        if([IO.File]::GetAttributes($dir) -band [IO.FileAttributes]::ReparsePoint){return $false}
        $dir=[IO.Path]::GetDirectoryName($dir)
        if($dir -eq $Root){return $true}
    }
    return $false
}

# On unknown PID state leave the registration alone.
function Remove-DeadOfxrLayers($Key,[string]$TempRoot,[scriptblock]$IsRunning) {
    $root=[IO.Path]::GetFullPath($TempRoot).TrimEnd('\')
    foreach($name in $Key.GetValueNames()){
        try {
            if(-not [IO.Path]::IsPathRooted($name)){continue}
            $file=[IO.Path]::GetFullPath($name)
            if([IO.Path]::GetFileName($file) -notmatch '\AXR_APILAYER_OFXRBridge_manual-([1-9][0-9]*)-[^\\/:*?"<>|]+\.json\z'){continue}
            $owner=[int]$Matches[1]
            $running=& $IsRunning $owner
            if($running -isnot [bool] -or $running){continue}
            if($null -eq $Key.GetValue($name)){continue}
            $Key.DeleteValue($name,$false)
            if((Test-TemporaryManifest $file $root) -and [IO.File]::Exists($file)){[IO.File]::Delete($file)}
        } catch {Write-Warning ('Could not clean stale OFXR manifest: '+$_.Exception.Message)}
    }
}
function Clear-StaleOfxrRegistrations {
    $key=[Microsoft.Win32.Registry]::CurrentUser.OpenSubKey('SOFTWARE\Khronos\OpenXR\1\ApiLayers\Implicit',$true)
    if(-not $key){return}
    try {
        Remove-DeadOfxrLayers $key ([IO.Path]::GetTempPath()) {
            param($OwnerId)
            try {
                $process=[Diagnostics.Process]::GetProcessById($OwnerId)
                $process.Dispose()
                return $true
            } catch [ArgumentException] {return $false}
        }
    } finally {$key.Dispose()}
}
function Write-AtomicText($Path,$Text){
    $Path=[IO.Path]::GetFullPath($Path)
    [void][IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($Path))
    $temp=$Path+'.'+[guid]::NewGuid().ToString('N')+'.tmp'
    try {
        [IO.File]::WriteAllText($temp,$Text,[Text.UTF8Encoding]::new($false))
        if([IO.File]::Exists($Path)){[IO.File]::Replace($temp,$Path,[System.Management.Automation.Language.NullString]::Value)}
        else {[IO.File]::Move($temp,$Path)}
    } finally {if([IO.File]::Exists($temp)){[IO.File]::Delete($temp)}}
}
function Get-UserPrefs($Kit){
    $path=Join-Path $Kit 'state\user-prefs.json'
    $prefs=[pscustomobject]@{frameGen=$true;overlay=$false;VDXRAcknowledged=$false;SteamVRAcknowledged=$false;preferredRuntime='VDXR'}
    if(Test-Path -LiteralPath $path){
        $saved=Get-Content -LiteralPath $path -Raw -Encoding UTF8 | ConvertFrom-Json
        if($saved.PSObject.Properties['preferredRuntime'] -and $saved.preferredRuntime -in 'VDXR','SteamVR'){
            $prefs.preferredRuntime=[string]$saved.preferredRuntime
        }
        foreach($property in $prefs.PSObject.Properties){
            if($property.Name -eq 'preferredRuntime'){continue}
            $key=$property.Name
            if($saved.PSObject.Properties[$key] -and $saved.$key -is [bool]){$prefs.$key=$saved.$key}
        }
    }
    $prefs
}
function Save-UserPrefs($Kit,$Prefs){
    Write-AtomicText (Join-Path $Kit 'state\user-prefs.json') ($Prefs | ConvertTo-Json)
}
function Sync-OfxrPreferences($Kit,$Prefs){
    # v681 falls back to global [ofxr] and seeds missing game profiles from it.
    # Once bound, the game loads its own profile independently.
    # standalone_launcher.cpp also consumes named [tray] positions globally.
    $position=if($Prefs.overlay){'6'}else{'0'}
    $tray=if($Prefs.overlay){'elliott_bottom'}else{'off'}
    foreach($name in @('ofxr-bridge.ini','Profiles\FarCry5.exe.ini')){
        $path=Join-Path $Kit ('ofxr-profile\'+$name)
        Set-DebugIni $path 'ofxr' 'overlay_position' $position
        Set-DebugIni $path 'ofxr' 'enabled' ([string][int]$Prefs.frameGen)
        if($name -eq 'ofxr-bridge.ini'){Set-DebugIni $path 'tray' 'overlay_position' $tray}
    }
}
function Show-FrameGenWarning($Kit,$Prefs,$Runtime,[switch]$Launching){
    if(-not $Prefs.frameGen -or $Runtime -notin @('VDXR','SteamVR')){return $true}
    $key=$Runtime+'Acknowledged'
    if($Prefs.$key){return $true}
    $instruction=if($Runtime -eq 'VDXR'){
        'In Virtual Desktop, go to Streaming > Synchronous Spacewarp > Disabled.'
    }else{
        'In SteamVR video settings, disable Motion Smoothing.'
    }
    $choices=@('Got it','Remind me next time')
    if($Launching){$choices+='Cancel launch'}
    $answer=Show-CustomerChoice 'Frame generation' "$instruction`r`n`r`nUsing both with OFXR can cause uneven motion. Check this setting yourself. The launcher leaves it unchanged." $choices
    if($answer -eq 0){
        $Prefs.$key=$true
        Save-UserPrefs $Kit $Prefs
    }
    return ($answer -in 0,1)
}

function Read-Layout($s){
    $path=$s.profilePath
    if(-not [IO.File]::Exists($path)){return $null}
    $xml=New-Object Xml.XmlDocument
    $xml.XmlResolver=$null
    $xml.PreserveWhitespace=$true
    $xml.Load($path)
    $node=$xml.SelectSingleNode('//ProfileSpecificGameProfile/@ControllerLayout')
    if($node){return $node}
}
