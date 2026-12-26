param(
    [ValidateSet('SelectRuntime','Install','CheckConflicts','Verify','Status','Uninstall','Prerequisites','Shortcut','BackupProfile','FixControllerLayout','FrameOn','FrameOff','ShowOverlay','HideOverlay')]
    [string]$Action='Verify',
    [ValidateSet('VDXR','SteamVR')][string]$Runtime,
    [string]$GameRoot,[string]$InstallRoot,[string]$ProfilePath,
    [switch]$BackupSaves,[string]$DesktopDirectory,[string]$StartMenuDirectory,[switch]$SkipSystemRegistration
)
$ErrorActionPreference='Stop'
Set-StrictMode -Version 2
[Console]::OutputEncoding=[Text.UTF8Encoding]::new($false)
$release='FCVVR-EasyInstall'
$sourceRoot=if((Split-Path $PSScriptRoot -Leaf) -eq 'scripts'){
    Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
}else{$PSScriptRoot}
if(-not $InstallRoot){$InstallRoot=$sourceRoot}
$kit=Join-Path $InstallRoot 'internal'
. (Join-Path $PSScriptRoot 'Runtime.ps1')
if($Action -eq 'SelectRuntime'){
    if(-not $Runtime){throw 'Choose a runtime.'}
    $prefs=Get-UserPrefs $kit
    $prefs.preferredRuntime=$Runtime
    Save-UserPrefs $kit $prefs
    return
}
function Get-Conflicts($Bin,$Manifest){
    $names=@('CUSTOMRENDER.install.json','FCVVR_REPACK.install.json')+@($Manifest.deploy)
    foreach($name in $names){
        if($name -ne [IO.Path]::GetFileName($name) -or $name -match ':'){throw 'Unsafe deployment entry.'}
    }
    foreach($entry in Get-ChildItem -LiteralPath $Bin -Force){
        if($entry.Name -in $names -or $entry.Name -like '*.on'){$entry.Name}
    }
}
function Full($p){[IO.Path]::GetFullPath($p).TrimEnd('\')}
function Hash($p){$stream=[IO.File]::OpenRead($p);$sha=[Security.Cryptography.SHA256]::Create();try{[BitConverter]::ToString($sha.ComputeHash($stream)).Replace('-','')}finally{$stream.Dispose();$sha.Dispose()}}
function SafePath($p,[switch]$AllowCloud) {
    # IsPathRooted also accepts drive-relative paths such as C:folder.
    if($p -notmatch '^[A-Za-z]:[\\/]'){throw 'Select an absolute local path.'}
    $p=Full $p
    if($p.StartsWith('\\') -or $p -eq [IO.Path]::GetPathRoot($p).TrimEnd('\') -or $p -eq $env:USERPROFILE -or $p -eq $env:WINDIR){throw 'Unsafe destination.'}
    $part=$p
    while($part){if(Test-Path -LiteralPath $part){if((Get-Item -LiteralPath $part -Force).Attributes -band [IO.FileAttributes]::ReparsePoint){if(-not($AllowCloud -and [CustomRender.CloudPath]::IsCloud($part))){throw "Junction/symlink not supported: $part"}}};$parent=Split-Path $part -Parent;if($parent -eq $part){break};$part=$parent}
    $p
}
function Child($root,$relative) {
    if([IO.Path]::IsPathRooted($relative) -or $relative -match '(^|[\\/])\.\.([\\/]|$)|:'){throw 'Unsafe manifest path.'}
    $p=Full (Join-Path $root $relative)
    if(-not $p.StartsWith((Full $root)+'\',[StringComparison]::OrdinalIgnoreCase)){throw 'Path escaped selected directory.'}
    SafePath $p
}
function Get-GameBin($Root){
    $bin=Child (SafePath $Root) 'bin'
    if(-not [IO.Directory]::Exists($bin)){throw 'Choose the Far Cry 5 folder containing bin.'}
    $bin
}
if($Action -eq 'CheckConflicts'){
    try {
        $bin=Get-GameBin $GameRoot
        $manifest=Get-Content -LiteralPath (Join-Path $sourceRoot 'internal\payload-manifest.json') -Raw|ConvertFrom-Json
        $conflicts=@(Get-Conflicts $bin $manifest)
        [pscustomobject]@{blocked=($conflicts.Count -gt 0);conflicts=$conflicts}|ConvertTo-Json -Compress
    } catch {
        [pscustomobject]@{blocked=$true;conflicts=@();error=$_.Exception.Message}|ConvertTo-Json -Compress
    }
    return
}
. (Join-Path $PSScriptRoot 'Cloud-ProfilePath.ps1')
. (Join-Path $PSScriptRoot 'Desktop-Shortcut.ps1')
function Closed($target=$GameRoot) {
    foreach($p in Get-Process FarCry5,OFXRBridgeTray -ErrorAction SilentlyContinue) {
        if(-not $p.Path){throw 'Cannot verify a running game/OFXR process; close it first.'}
        if(($p.Name -eq 'FarCry5' -and $p.Path.StartsWith((Full $target)+'\',[StringComparison]::OrdinalIgnoreCase)) -or $p.Path.StartsWith($InstallRoot+'\',[StringComparison]::OrdinalIgnoreCase)){throw 'Close this game and its OFXR before changing its installation.'}
    }
}
function ReadState {
    $s=Get-Content -LiteralPath (Join-Path $kit 'installation.json') -Raw -Encoding UTF8 | ConvertFrom-Json
    if($s.release -ne $release -or (Full $s.installRoot) -ne (Full $InstallRoot)){throw 'Installation identity mismatch.'}
    SafePath $s.gameRoot | Out-Null
    SafePath $s.profilePath -AllowCloud | Out-Null
    $marker=Join-Path $s.gameRoot 'bin\FCVVR_REPACK.install.json'
    $m=Get-Content -LiteralPath $marker -Raw -Encoding UTF8 | ConvertFrom-Json
    if($m.id -ne $s.id -or (Full $m.installRoot) -ne (Full $InstallRoot)){throw 'Game marker belongs to another installation.'}
    $s
}
function SaveState($s){Write-AtomicText (Join-Path $kit 'installation.json') ($s|ConvertTo-Json -Depth 8)}
function Backup-Profile($s,$CreatedFiles=$null){
    $path=SafePath $s.profilePath -AllowCloud
    $backup=Child $kit 'state\gamerprofile.original.xml'
    if($s.originalHash){
        if(-not [IO.File]::Exists($backup) -or (Hash $backup) -ne $s.originalHash){throw 'Original profile backup is missing or changed.'}
    } elseif([IO.File]::Exists($path)){
        [IO.File]::Copy($path,$backup,$false)
        if($null -ne $CreatedFiles){$CreatedFiles.Add($backup)}
        $s.originalHash=Hash $backup
    }
}
function Fix-Layout($s){
    Closed $s.gameRoot
    Backup-Profile $s
    $path=$s.profilePath
    $before=Hash $path
    $node=Read-Layout $s
    if(-not $node -or $node.Value -eq '0'){return}
    # A previous game run or user change must not be rolled back to install time.
    if($before -ne $s.originalHash){
        $backup=Child $kit ('state\gamerprofile.before-fix-'+$before+'.xml')
        if(-not [IO.File]::Exists($backup)){[IO.File]::Copy($path,$backup,$false)}
        if((Hash $backup) -ne $before){throw 'Could not verify the pre-fix backup.'}
        $s.preserveProfile=$true
    }
    $temp=$path+'.'+[guid]::NewGuid().ToString('N')+'.tmp'
    try {
        $node.Value='0'
        $node.OwnerDocument.Save($temp)
        if((Hash $path) -ne $before){throw 'Profile changed during the update. Try again after closing the game.'}
        $s.profileAppliedHash=Hash $temp
        SaveState $s
        [IO.File]::Replace($temp,$path,[System.Management.Automation.Language.NullString]::Value)
    } finally {if([IO.File]::Exists($temp)){[IO.File]::Delete($temp)}}
    'ControllerLayout set to Default (0).'
}
function ValidatePayload($root,[switch]$Installed){
    $m=Get-Content -LiteralPath (Join-Path $root 'internal\payload-manifest.json') -Raw|ConvertFrom-Json
    if($m.release -ne $release -or 'FC5VR.exe' -notin $m.files.path -or $m.deploy.Count -ne 9){throw 'Wrong or incomplete package.'}
    foreach($f in $m.files){
        $p=Child $root $f.path
        $mutable=$Installed -and $f.path -like 'internal/ofxr-profile/*.ini'
        if(-not [IO.File]::Exists($p) -or (-not $mutable -and (Hash $p) -ne $f.sha256)){throw "Package integrity failed: $($f.path)"}
    }
    $m
}
function Verify-Installation($s){
    $m=ValidatePayload $InstallRoot -Installed
    $bin=Join-Path $s.gameRoot 'bin'
    foreach($name in $m.deploy){
        $p=Child $bin $name
        if(-not [IO.File]::Exists($p)){throw "Missing: $name"}
        $entry=$m.files | Where-Object path -EQ ('internal/gamefiles/'+$name)
        if($name -match '\.(dll|exe)$' -and (Hash $p) -ne $entry.sha256){throw "Changed binary: $name"}
    }
    if(-not [IO.File]::Exists((Join-Path $bin 'FarCry5.exe'))){throw 'FarCry5.exe is missing.'}
}
$InstallRoot=SafePath $InstallRoot
if($Action -eq 'Install'){
    $GameRoot=SafePath $GameRoot
    Closed
    $bin=Get-GameBin $GameRoot
    $manifest=ValidatePayload $sourceRoot
    $conflicts=@(Get-Conflicts $bin $manifest)
    if($conflicts.Count){throw ('Existing files in bin. Remove or disable them first: '+($conflicts -join ', '))}
    if($SkipSystemRegistration -and (-not $DesktopDirectory -or -not $StartMenuDirectory -or -not $ProfilePath)){
        throw 'For an isolated install, specify DesktopDirectory, StartMenuDirectory and ProfilePath.'
    }
    if(-not $DesktopDirectory){$DesktopDirectory=[Environment]::GetFolderPath('DesktopDirectory')}
    if(-not $StartMenuDirectory){$StartMenuDirectory=[Environment]::GetFolderPath('Programs')}
    if(-not $ProfilePath){$ProfilePath=Join-Path ([Environment]::GetFolderPath('MyDocuments')) 'My Games\Far Cry 5\gamerprofile.xml'}
    $ProfilePath=SafePath $ProfilePath -AllowCloud
    foreach($folder in $DesktopDirectory,$StartMenuDirectory){if(-not [IO.Path]::IsPathRooted($folder)){throw 'Shortcut folders must be absolute.'}}
    if($InstallRoot -eq $GameRoot -or $InstallRoot.StartsWith($GameRoot+'\',[StringComparison]::OrdinalIgnoreCase) -or $GameRoot.StartsWith($InstallRoot+'\',[StringComparison]::OrdinalIgnoreCase)){throw 'Keep the tool installation and game in separate directories.'}
    if(-not(Test-Path -LiteralPath (Join-Path $GameRoot 'bin\FarCry5.exe')) -or -not(Test-Path -LiteralPath (Join-Path $GameRoot 'bin\FC_m64.dll')) -or -not(Test-Path -LiteralPath (Join-Path $GameRoot 'data_final'))){throw 'Choose the Far Cry 5 folder containing bin and data_final.'}
    if((Test-Path -LiteralPath $InstallRoot) -and @(Get-ChildItem -LiteralPath $InstallRoot -Force).Count){throw 'Choose an empty installation directory. Existing installations are not overwritten.'}
    foreach($f in $manifest.files){
        $target=Child $InstallRoot $f.path
        if($target.Length -ge 260 -or (Split-Path $target -Parent).Length -ge 248){throw 'Choose a shorter tool installation path for Windows compatibility. No files installed.'}
    }
    if(-not $SkipSystemRegistration -and (Test-Path -LiteralPath $registrationKey)){
        throw 'An EasyInstall registration already exists. Uninstall that copy first.'
    }
    $drive=New-Object IO.DriveInfo ([IO.Path]::GetPathRoot($InstallRoot))
    if($drive.AvailableFreeSpace -lt ([long]$manifest.totalBytes*2+512MB)){throw 'Insufficient free space.'}
    $created=New-Object 'Collections.Generic.List[string]'
    $directories=New-Object 'Collections.Generic.Stack[string]'
    # Track only newly created directories below the selected root, deepest first on rollback.
    function New-InstallDirectory($Path){
        if($Path -eq $InstallRoot -or [IO.Directory]::Exists($Path)){return}
        New-InstallDirectory ([IO.Path]::GetDirectoryName($Path))
        [void][IO.Directory]::CreateDirectory($Path)
        $directories.Push($Path)
    }
    function Copy-SaveBackup($Source,$Destination){
        New-InstallDirectory $Destination
        foreach($item in Get-ChildItem -LiteralPath $Source -Force){
            if($item.Attributes -band [IO.FileAttributes]::ReparsePoint){throw "Cannot back up linked save: $($item.FullName)"}
            $target=Join-Path $Destination $item.Name
            if($item.PSIsContainer){Copy-SaveBackup $item.FullName $target}
            else {
                [IO.File]::Copy($item.FullName,$target,$false)
                $created.Add($target)
            }
        }
    }
    $s=[pscustomobject]@{
        release=$release;id=[guid]::NewGuid().ToString();gameRoot=$GameRoot;installRoot=$InstallRoot
        profilePath=$ProfilePath;originalHash='';profileAppliedHash='';preserveProfile=$false;files=@()
        desktop=$DesktopDirectory;startMenu=$StartMenuDirectory;skipRegistration=[bool]$SkipSystemRegistration
        createdMenu=(-not (Test-Path -LiteralPath (Join-Path $StartMenuDirectory 'Far Cry 5 VR')))
    }
    try {
        New-InstallDirectory (Join-Path $kit 'state')
        foreach($f in $manifest.files){
            $dst=Child $InstallRoot $f.path
            New-InstallDirectory ([IO.Path]::GetDirectoryName($dst))
            [IO.File]::Copy((Child $sourceRoot $f.path),$dst,$false)
            $created.Add($dst)
        }
        $destManifest=Join-Path $kit 'payload-manifest.json'
        [IO.File]::Copy((Join-Path $sourceRoot 'internal\payload-manifest.json'),$destManifest,$false)
        $created.Add($destManifest)
        Backup-Profile $s $created
        Save-UserPrefs $kit (Get-UserPrefs $kit)
        $created.Add((Join-Path $kit 'state\user-prefs.json'))
        if($BackupSaves){
            $savesSrc=Child $bin 'SAVES'
            if([IO.Directory]::Exists($savesSrc)){
                Copy-SaveBackup $savesSrc (Child $kit 'state\saves-backup')
            }
        }
        foreach($name in $manifest.deploy){
            $dst=Child $bin $name
            [IO.File]::Copy((Join-Path $kit ('gamefiles\'+$name)),$dst,$false)
            $created.Add($dst)
            $s.files+=[pscustomobject]@{name=$name;sha256=(Hash $dst)}
        }
        foreach($p in @('ofxr-profile\ofxr-bridge.ini','ofxr-profile\Profiles\FarCry5.exe.ini')){
            $path=Join-Path $kit $p
            $text=[IO.File]::ReadAllText($path).Replace('@GAME_EXE@',(Join-Path $bin 'FarCry5.exe'))
            [IO.File]::WriteAllText($path,$text,[Text.UTF8Encoding]::new($false))
        }
        SaveState $s
        $created.Add((Join-Path $kit 'installation.json'))
        $marker=Join-Path $bin 'FCVVR_REPACK.install.json'
        $stream=[IO.File]::Open($marker,[IO.FileMode]::CreateNew)
        $created.Add($marker)
        try {
            $bytes=[Text.Encoding]::UTF8.GetBytes(($s|Select-Object id,release,installRoot|ConvertTo-Json))
            $stream.Write($bytes,0,$bytes.Length)
        } finally {$stream.Dispose()}
        Register-CustomerApp $s
    } catch {
        foreach($p in $created){
            try {if([IO.File]::Exists($p)){Remove-Item -LiteralPath $p -Force}}
            catch {Write-Warning "Rollback could not remove $p. $($_.Exception.Message)"}
        }
        foreach($dir in $directories){
            try {if([IO.Directory]::Exists($dir)){[IO.Directory]::Delete($dir,$false)}}
            catch {Write-Warning "Rollback kept $dir. $($_.Exception.Message)"}
        }
        throw
    }
    try {New-CustomerShortcuts $s}catch{Write-Warning $_.Exception.Message}
    'Installed Far Cry 5 VR. Open FC5VR.exe for settings and diagnostics.'
    return
}
if($Action -in 'Prerequisites','Status'){
    if(-not $Runtime){$Runtime=(Get-UserPrefs $kit).preferredRuntime}
    $xr=Get-OpenXRInfo -Runtime $Runtime
    $missing=@(
        if(-not (Get-Service ViGEmBus -ErrorAction SilentlyContinue)){'ViGEmBus'}
        if(-not [IO.File]::Exists("$env:WINDIR\System32\vcruntime140_1.dll")){'Visual C++ x64'}
        if($xr.runtime -eq 'Missing'){'OpenXR runtime'}
    )
    if($Action -eq 'Prerequisites'){
        "Selected OpenXR runtime: $($xr.runtime)  $($xr.path)"
        "SteamVR detected on disk: $($xr.steamInstalled)"
        if($missing.Count){'Missing: '+($missing -join ', ')}else{'ViGEmBus and Visual C++ x64 detected.'}
        'Install missing drivers from internal\prerequisites. Select OpenXR in your headset software.'
        return
    }
}
$s=ReadState
switch($Action){
    'Verify' {Verify-Installation $s; 'PASS installed game binaries, launcher, package files and ownership marker.';return}
    'Status' {
        Verify-Installation $s
        $node=Read-Layout $s
        $layout=if($node){$node.Value}else{$null}
        if(-not [IO.File]::Exists($s.profilePath)){$missing+='gamerprofile.xml'}
        [pscustomobject]@{
            runtime=$xr.runtime;runtimePath=$xr.path;vdPath=$xr.vdPath;steamPath=$xr.steamPath;layout=$layout;prefs=(Get-UserPrefs $kit)
            missing=($missing -join ', ')
        }|ConvertTo-Json -Compress
        return
    }
    'Shortcut' {New-CustomerShortcuts $s;return}
    'BackupProfile' {if(-not $s.originalHash){Closed $s.gameRoot;Backup-Profile $s;SaveState $s};return}
    'FixControllerLayout' {Fix-Layout $s;return}
    'Uninstall' {
        Closed $s.gameRoot
        if(Test-Path -LiteralPath (Join-Path $kit 'state\ofxr-session.json')){throw 'OFXR recovery pending. Finish launcher recovery before uninstalling.'}
        $path=SafePath $s.profilePath -AllowCloud
        if($s.originalHash -and (Test-Path -LiteralPath $path)){
            $current=Hash $path
            if($current -eq $s.profileAppliedHash -and -not $s.preserveProfile){
                Backup-Profile $s
                $temp=$path+'.'+[guid]::NewGuid().ToString('N')+'.tmp'
                try {
                    [IO.File]::Copy((Join-Path $kit 'state\gamerprofile.original.xml'),$temp,$false)
                    if((Hash $path) -ne $current){throw 'Profile changed during restore. Try again.'}
                    [IO.File]::Replace($temp,$path,[System.Management.Automation.Language.NullString]::Value)
                    'Restored the original game profile.'
                } finally {if([IO.File]::Exists($temp)){[IO.File]::Delete($temp)}}
            } elseif($current -ne $s.originalHash){
                Write-Warning "Game profile changed. Kept it and the backups in $kit\state."
            }
        }
        foreach($f in $s.files){
            $p=Child (Join-Path $s.gameRoot 'bin') $f.name
            if([IO.File]::Exists($p)){
                if((Hash $p) -eq $f.sha256){Remove-Item -LiteralPath $p}
                else {Write-Warning "Preserved changed file: $p"}
            }
        }
        Remove-CustomerShortcuts $s
        Unregister-CustomerApp $s -Skip ([bool]$SkipSystemRegistration)
        Remove-Item -LiteralPath (Join-Path $s.gameRoot 'bin\FCVVR_REPACK.install.json')
        'Removed the mod from the game. Kept saves, logs, backups and the tool folder.'
        return
    }
}
Closed $s.gameRoot
. (Join-Path $PSScriptRoot 'Debug-Session.ps1') -LibraryOnly
$prefs=Get-UserPrefs $kit
switch($Action){
    'FrameOn' {
        $prefs.frameGen=$true
        . (Join-Path $PSScriptRoot 'Launcher-UI.ps1')
        if(-not $Runtime){$Runtime=$prefs.preferredRuntime}
        [void](Show-FrameGenWarning $kit $prefs (Get-OpenXRInfo -Runtime $Runtime).runtime)
    }
    'FrameOff' {$prefs.frameGen=$false}
    'ShowOverlay' {$prefs.overlay=$true}
    'HideOverlay' {$prefs.overlay=$false}
}
Sync-OfxrPreferences $kit $prefs
Save-UserPrefs $kit $prefs
