<#
.SYNOPSIS
Build EasyInstall and manual archives from a reviewed DLL and the matching upstream ZIP.
.DESCRIPTION
Supply the v1.1.4-nightly ZIP and its independently verified SHA-256, the
release name, the OFXR v681 kit, dependencies, and headset helper EXE and source.
DepsCache must contain OFXR-v681-source.zip, VC_redist.x64.exe and
ViGEmBus_1.22.0_x64_x86_arm64.exe. OfxrKit supplies ofxr and ofxr-profile.
Outputs and checksums go to dist unless OutDir is set.
#>
# Windows PowerShell 5.1, x64. All input paths are read-only.
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$DllPath,
    [ValidatePattern('^[A-Za-z0-9][A-Za-z0-9._-]*$')][string]$Version = 'v1.1.4-nightly',
    [Parameter(Mandatory)][string]$OfficialZip,
    [Parameter(Mandatory)][ValidatePattern('^[0-9A-Fa-f]{64}$')][string]$OfficialZipSha256,
    [Parameter(Mandatory)][string]$DepsCache,
    [Parameter(Mandatory)][string]$OfxrKit,
    [Parameter(Mandatory)][string]$WaitHeadsetExe,
    [Parameter(Mandatory)][string]$WaitHeadsetSrc,
    [string]$OutDir = (Join-Path (Split-Path $PSScriptRoot -Parent) 'dist'),
    [ValidatePattern('^[A-Za-z0-9][A-Za-z0-9._-]*$')][Parameter(Mandatory)][string]$ReleaseName
)
$ErrorActionPreference = 'Stop'
Set-StrictMode -Version 2
Add-Type -AssemblyName System.IO.Compression,System.IO.Compression.FileSystem

$launcher = Join-Path (Split-Path $PSScriptRoot -Parent) 'launcher-enhanced'
$csc = Join-Path $env:WINDIR 'Microsoft.NET\Framework64\v4.0.30319\csc.exe'
$manualFiles = @('dxgi.dll','FC5VR_Launcher.exe','FC5VR_README.txt','KNOWN_ISSUES.txt',
    'LICENSE.txt','ACKNOWLEDGMENTS.txt','fc5vr_settings.txt')
$deployFiles = $manualFiles + @('nvngx_dlss.dll','openxr_loader.dll')
$scripts = @('Manage.ps1','Play.ps1','LaunchPlan.ps1','ProfileSession.ps1','Discover.ps1',
    'Setup-Reminder.ps1','Runtime.ps1','Debug-Session.ps1','Cloud-ProfilePath.ps1',
    'Dialog-Visibility.ps1','Launcher-UI.ps1','Desktop-Shortcut.ps1')
$package = "$ReleaseName-EasyInstall"
$utf8 = [Text.UTF8Encoding]::new($false)

function Get-FileRecord([string]$Root, [string]$Relative) {
    $file = Get-Item -LiteralPath (Join-Path $Root $Relative) -Force
    [pscustomobject]@{
        path = $Relative
        sha256 = (Get-FileHash -LiteralPath $file.FullName -Algorithm SHA256).Hash
        bytes = $file.Length
    }
}

# Use forward slashes even with older .NET Framework ZIP writers.
function Add-ArchiveFiles([string]$Zip, [string]$Root, [string[]]$Names, [switch]$Append) {
    $mode = if ($Append) { 'Update' } else { 'Create' }
    $archive = [IO.Compression.ZipFile]::Open($Zip, $mode)
    try {
        foreach ($name in $Names) {
            [void][IO.Compression.ZipFileExtensions]::CreateEntryFromFile(
                $archive, (Join-Path $Root $name), $name, [IO.Compression.CompressionLevel]::Optimal)
        }
    } finally { $archive.Dispose() }
}

function Copy-GameFiles([string]$Destination) {
    $archive = [IO.Compression.ZipFile]::OpenRead($OfficialZip)
    try {
        foreach ($name in $deployFiles) {
            $target = Join-Path $Destination $name
            if ($name -eq 'dxgi.dll') {
                Copy-Item -LiteralPath $DllPath -Destination $target
            } else {
                $entry = $archive.GetEntry("bin/$name")
                if (!$entry) { throw "Missing official file: bin/$name" }
                [IO.Compression.ZipFileExtensions]::ExtractToFile($entry, $target)
            }
        }
    } finally { $archive.Dispose() }
}

function Write-CleanProfiles([string]$Stage) {
    . (Join-Path $launcher 'Debug-Session.ps1') -LibraryOnly
    foreach ($rel in 'ofxr-bridge.ini','Profiles\FarCry5.exe.ini') {
        $text = [IO.File]::ReadAllText((Join-Path $OfxrKit "ofxr-profile\$rel"))
        $text = $text -replace '(?m)^[ \t]*;[^\r\n]*\r?\n?', ''
        $text = $text -replace '(?ms)^\[dlssg\].*?(?=^\[|\z)', ''
        $path = Join-Path $Stage "ofxr-profile\$rel"
        [IO.File]::WriteAllText($path, $text.Trim() + [Environment]::NewLine, $utf8)
        Set-DebugIni $path dlssg preset 3
        Set-DebugIni $path dlssg executable '@GAME_EXE@'
        Set-DebugIni $path ofxr enabled 1
        Set-DebugIni $path ofxr diagnostics 0
        Set-DebugIni $path ofxr benchmark_csv 0
        Set-DebugIni $path ofxr overlay_position 0
        if ($rel -eq 'ofxr-bridge.ini') {
            Set-DebugIni $path tray diagnostics 0
            Set-DebugIni $path tray overlay_position off
        } else {
            Set-DebugIni $path ofxr lower_vram 0
            Set-DebugIni $path ofxr separate_synthesis 0
            Set-DebugIni $path ofxr native_scale 100
        }
    }
}

foreach ($path in $DllPath,$OfficialZip,$WaitHeadsetExe,$WaitHeadsetSrc,$csc) {
    if (!(Test-Path -LiteralPath $path -PathType Leaf)) { throw "Missing input: $path" }
}
$OfficialZip = (Get-Item -LiteralPath $OfficialZip).FullName
$OfxrKit = (Get-Item -LiteralPath $OfxrKit).FullName
$zipHash = (Get-FileHash -LiteralPath $OfficialZip -Algorithm SHA256).Hash
if ($zipHash -ne $OfficialZipSha256) { throw "Upstream ZIP SHA-256 mismatch: $zipHash" }
$dllHash = (Get-FileHash -LiteralPath $DllPath -Algorithm SHA256).Hash

$OutDir = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($OutDir)
$work = Join-Path $OutDir ('.pack-' + [guid]::NewGuid().ToString('N').Substring(0,12))
$payload = Join-Path $work 'payload'
$stage = Join-Path $payload 'internal'
$game = Join-Path $stage 'gamefiles'
[void][IO.Directory]::CreateDirectory($OutDir)
if (Test-Path -LiteralPath $work) { throw "Staging directory exists: $work" }
[void][IO.Directory]::CreateDirectory($work)
try {
    foreach ($name in 'scripts','state','gamefiles','helpers','licenses','sources','prerequisites','ofxr-profile\Profiles') {
        [void][IO.Directory]::CreateDirectory((Join-Path $stage $name))
    }

    $icon = Join-Path $work 'fc5vr.ico'
    & (Join-Path $PSScriptRoot 'Generate-Icon.ps1') -Path $icon
    $common = @('/nologo','/target:winexe','/platform:x64','/optimize+','/debug-','/langversion:5',
        "/win32icon:$icon",'/reference:System.Windows.Forms.dll','/reference:System.Drawing.dll',
        '/reference:System.Web.Extensions.dll')
    & $csc @common "/out:$payload\FC5VR.exe" "$launcher\AppUI.cs" "$launcher\FC5VR.cs" "$launcher\RuntimeTile.cs"
    if ($LASTEXITCODE) { throw 'Launcher compilation failed.' }

    foreach ($name in $scripts) {
        $source = if ($name -eq 'Discover.ps1') { $PSScriptRoot } else { $launcher }
        $dest = Join-Path $stage "scripts\$name"
        Copy-Item -LiteralPath (Join-Path $source $name) -Destination $dest
        if ($name -eq 'Manage.ps1') {
            # ValidatePayload and ReadState both check this exact package identity.
            $code = [IO.File]::ReadAllText($dest)
            $old = '$release=''FCVVR-EasyInstall'''
            if (!$code.Contains($old)) { throw 'Review the Manage.ps1 release identity before packaging.' }
            [IO.File]::WriteAllText($dest, $code.Replace($old, ('$release=''' + $package + '''')), [Text.Encoding]::UTF8)
        }
        $errors = $null
        [void][Management.Automation.Language.Parser]::ParseFile($dest,[ref]$null,[ref]$errors)
        if ($errors) { throw "Script syntax error in $name - $errors" }
    }
    Copy-Item -LiteralPath "$PSScriptRoot\README.txt" -Destination $stage
    Copy-GameFiles $game
    if ((Get-FileHash -LiteralPath "$game\dxgi.dll").Hash -ne $dllHash) { throw 'DLL changed while staging.' }
    # Report compiler-injected ASCII or UTF-16 paths without altering the input or logging usernames.
    $dllText = [Text.Encoding]::ASCII.GetString([IO.File]::ReadAllBytes("$game\dxgi.dll")).Replace([string][char]0,'')
    $dllHasUserPaths = $dllText -match '[A-Za-z]:[\\/]+Users[\\/]+[^\\/\s]+[\\/]'
    $dllText = $null
    if ($dllHasUserPaths) { Write-Warning 'dxgi.dll contains embedded user profile paths. Review before publishing.' }
    Copy-Item -LiteralPath "$game\LICENSE.txt" -Destination "$stage\licenses\VVR-MIT.txt"
    Copy-Item -LiteralPath "$game\ACKNOWLEDGMENTS.txt" -Destination "$stage\licenses\VVR-ACKNOWLEDGMENTS.txt"
    Copy-Item -LiteralPath "$OfxrKit\ofxr\OFXR-BRIDGE-0.3.1-v681" -Destination "$stage\ofxr" -Recurse -Force
    foreach ($notice in 'OFXR-LGPL-3.0.txt','GPL-3.0-or-later.txt','NVIDIA-DLSS-LICENSE.txt') {
        Copy-Item -LiteralPath "$stage\ofxr\licenses\$notice" -Destination "$stage\licenses"
    }
    Copy-Item -LiteralPath $WaitHeadsetExe -Destination "$stage\helpers\wait_headset.exe"
    Copy-Item -LiteralPath "$game\openxr_loader.dll" -Destination "$stage\helpers"
    Copy-Item -LiteralPath $WaitHeadsetSrc -Destination "$stage\sources\wait_headset.cpp"
    Copy-Item -LiteralPath "$DepsCache\OFXR-v681-source.zip" -Destination "$stage\sources"
    Write-CleanProfiles $stage

    foreach ($name in 'VC_redist.x64.exe','ViGEmBus_1.22.0_x64_x86_arm64.exe') {
        $dest = Join-Path $stage "prerequisites\$name"
        Copy-Item -LiteralPath (Join-Path $DepsCache $name) -Destination $dest
        $signature = Get-AuthenticodeSignature -LiteralPath $dest
        if ($signature.Status -ne 'Valid') { throw "Invalid prerequisite signature: $name ($($signature.Status))" }
    }

    $files = @(foreach ($file in (Get-ChildItem -LiteralPath $payload -Recurse -File -Force | Sort-Object FullName)) {
        $rel = $file.FullName.Substring($payload.Length + 1).Replace('\','/')
        if ($file.Extension -in '.dmp','.log','.sav','.save','.pdb','.jsonl') { throw "Unwanted payload file: $rel" }
        if ($file.Extension -notin '.dll','.exe','.zip') {
            $raw = [IO.File]::ReadAllText($file.FullName)
            if ($raw -match '(?i)[a-z]:[\\/]+Users[\\/]+(?!Public[\\/])|\.claude[\\/]+projects') {
                throw "Local profile path in $rel"
            }
        }
        Get-FileRecord $payload $rel
    })
    $manifest = [ordered]@{
        release = $package
        version = $Version
        upstreamVersion = 'v1.1.4-nightly'
        upstreamZipSha = $zipHash
        totalBytes = [long]($files | Measure-Object bytes -Sum).Sum
        deploy = $deployFiles
        files = $files
    }
    $manifest | ConvertTo-Json -Depth 5 | Set-Content -LiteralPath "$stage\payload-manifest.json" -Encoding UTF8

    $zip = Join-Path $work 'payload.zip'
    Add-ArchiveFiles $zip $payload ($files.path + 'internal/payload-manifest.json')
    $setup = $common + @('/reference:System.IO.Compression.dll','/reference:System.IO.Compression.FileSystem.dll')
    $sources = @("$launcher\AppUI.cs","$PSScriptRoot\Installer.cs")
    & $csc @setup "/resource:$zip,payload.zip" "/out:$work\$package.exe" @sources
    if ($LASTEXITCODE) { throw 'EasyInstall compilation failed.' }

    # The folder edition reads the adjacent payload directly. Only the EXE self-extracts.
    & $csc @setup /define:PORTABLE "/out:$work\Setup.exe" @sources
    if ($LASTEXITCODE) { throw 'Portable setup compilation failed.' }
    $portable = Join-Path $work "$package.zip"
    [IO.File]::Move($zip, $portable)
    Add-ArchiveFiles $portable $work @('Setup.exe') -Append
    Add-ArchiveFiles "$work\$ReleaseName-Manual.zip" $game $manualFiles

    $artifacts = @(foreach ($name in "$package.exe","$package.zip","$ReleaseName-Manual.zip") {
        Get-FileRecord $work $name
    })
    $artifacts | ForEach-Object { "$($_.sha256)  $($_.path)" } |
        Set-Content -LiteralPath "$work\SHA256SUMS.txt" -Encoding ASCII
    $result = [ordered]@{
        release = $ReleaseName
        version = $Version
        upstreamZipSha = $zipHash
        dllSha256 = $dllHash
        dllHasUserPaths = $dllHasUserPaths
        totalBytes = $manifest.totalBytes
        deployFiles = $deployFiles
        artifacts = $artifacts
    }
    $result | ConvertTo-Json -Depth 4 | Set-Content -LiteralPath "$work\build-result.json" -Encoding UTF8

    # Only replace this release's outputs after all three distributions have built.
    foreach ($name in ($artifacts.path + @('SHA256SUMS.txt','build-result.json'))) {
        [IO.File]::Copy((Join-Path $work $name), (Join-Path $OutDir $name), $true)
    }
    Get-Content -LiteralPath "$OutDir\build-result.json"
} finally {
    if ((Split-Path $work -Parent) -eq $OutDir.TrimEnd('\') -and (Split-Path $work -Leaf) -match '^\.pack-[0-9a-f]{12}$') {
        Remove-Item -LiteralPath $work -Recurse -Force
    }
}
