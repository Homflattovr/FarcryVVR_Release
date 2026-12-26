# Read-only game discovery: checks Steam, Ubisoft Connect, Epic, Uninstall registry,
# common game folders across all local fixed drives, and Desktop/Start Menu shortcuts.
$ErrorActionPreference='Continue'
[Console]::OutputEncoding=[Text.UTF8Encoding]::new($false)
$candidates=New-Object 'Collections.Generic.HashSet[string]' ([StringComparer]::OrdinalIgnoreCase)

function Add-Candidate([string]$Path) {
    if([string]::IsNullOrWhiteSpace($Path)){return}
    $clean=$Path.Trim().Trim('"')
    if($clean -match '(?i)\\bin\\FarCry5\.exe$'){$clean=Split-Path (Split-Path $clean -Parent) -Parent}
    elseif($clean -match '(?i)\\FarCry5\.exe$'){$clean=Split-Path $clean -Parent}
    $clean=$clean.TrimEnd('\','/')
    if($clean){[void]$candidates.Add($clean)}
}

# 1. Steam libraries + appmanifest_552520.acf
$roots=New-Object 'Collections.Generic.HashSet[string]' ([StringComparer]::OrdinalIgnoreCase)
foreach($key in @('HKCU:\SOFTWARE\Valve\Steam','HKLM:\SOFTWARE\WOW6432Node\Valve\Steam','HKLM:\SOFTWARE\Valve\Steam')) {
    $p=Get-ItemProperty $key -ErrorAction SilentlyContinue
    foreach($path in @($p.SteamPath,$p.InstallPath)){if($path){[void]$roots.Add($path)}}
}
foreach($root in @($roots)) {
    $file=Join-Path $root 'steamapps\libraryfolders.vdf'
    if(Test-Path -LiteralPath $file){foreach($line in Get-Content -LiteralPath $file){if($line -match '"path"\s+"([^"]+)"'){[void]$roots.Add(($Matches[1] -replace '\\\\','\'))}}}
}
foreach($root in $roots) {
    try {
        $acf=[IO.Path]::Combine($root,'steamapps\appmanifest_552520.acf')
        if([IO.File]::Exists($acf)) {
            $text=Get-Content -LiteralPath $acf -Raw
            $dir=[regex]::Match($text,'"installdir"\s+"([^"]+)"').Groups[1].Value
            if($dir){Add-Candidate ([IO.Path]::Combine($root,'steamapps\common',$dir))}
        }
        Add-Candidate ([IO.Path]::Combine($root,'steamapps\common\FarCry5'))
        Add-Candidate ([IO.Path]::Combine($root,'steamapps\common\Far Cry 5'))
    } catch {}
}

# 2. Ubisoft Connect registry
foreach($base in @('HKLM:\SOFTWARE\WOW6432Node\Ubisoft\Launcher\Installs','HKLM:\SOFTWARE\Ubisoft\Launcher\Installs')) {
    foreach($key in Get-ChildItem $base -ErrorAction SilentlyContinue) {
        $p=Get-ItemProperty $key.PSPath -ErrorAction SilentlyContinue
        if($p.InstallDir){Add-Candidate $p.InstallDir}
    }
}

# 3. Epic Games Store manifests
$epic=Join-Path $env:ProgramData 'Epic\EpicGamesLauncher\Data\Manifests'
if(Test-Path -LiteralPath $epic) {
    foreach($file in Get-ChildItem $epic -Filter '*.item' -ErrorAction SilentlyContinue) {
        try {
            $p=Get-Content $file.FullName -Raw|ConvertFrom-Json
            if($p.InstallLocation){Add-Candidate $p.InstallLocation}
        } catch {}
    }
}

# 4. Windows Uninstall registry keys
foreach($regPath in @(
    'HKLM:\SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall\*',
    'HKLM:\SOFTWARE\WOW6432Node\Microsoft\Windows\CurrentVersion\Uninstall\*',
    'HKCU:\SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall\*'
)) {
    foreach($item in Get-ItemProperty $regPath -ErrorAction SilentlyContinue) {
        if($item.DisplayName -match 'Far\s*Cry\s*5') {
            Add-Candidate $item.InstallLocation
            if($item.DisplayIcon){Add-Candidate ($item.DisplayIcon -split ',')[0]}
        }
    }
}

# 5. Common install paths across every local fixed drive (C:, D:, E:, ...)
$relPaths=@(
    'Games\Far Cry 5','Games\FarCry5','Games\Far Cry 5 Gold Edition',
    'Far Cry 5','FarCry5',
    'SteamLibrary\steamapps\common\FarCry5','SteamLibrary\steamapps\common\Far Cry 5',
    'Steam\steamapps\common\FarCry5',
    'Program Files (x86)\Steam\steamapps\common\FarCry5',
    'Program Files (x86)\Ubisoft\Ubisoft Game Launcher\games\Far Cry 5',
    'Program Files\Ubisoft\Ubisoft Game Launcher\games\Far Cry 5',
    'Ubisoft\Ubisoft Game Launcher\games\Far Cry 5',
    'Program Files\Epic Games\FarCry5','Program Files\Epic Games\Far Cry 5',
    'Program Files (x86)\Far Cry 5','Program Files\Far Cry 5'
)
foreach($drive in [IO.DriveInfo]::GetDrives()) {
    if($drive.DriveType -ne [IO.DriveType]::Fixed -or -not $drive.IsReady){continue}
    foreach($rel in $relPaths){Add-Candidate (Join-Path $drive.Name $rel)}
}

# 6. Desktop and Start Menu shortcuts pointing to FarCry5.exe
$shortcutDirs=@(
    [Environment]::GetFolderPath('DesktopDirectory'),
    [Environment]::GetFolderPath('CommonDesktopDirectory'),
    [Environment]::GetFolderPath('StartMenu'),
    [Environment]::GetFolderPath('CommonStartMenu')
) | Where-Object { $_ -and (Test-Path -LiteralPath $_) } | Select-Object -Unique
if($shortcutDirs) {
    $shell=$null
    try {
        $shell=New-Object -ComObject WScript.Shell
        foreach($dir in $shortcutDirs) {
            foreach($lnk in Get-ChildItem -LiteralPath $dir -Filter '*.lnk' -Recurse -ErrorAction SilentlyContinue | Where-Object { $_.Name -match 'Far\s*Cry\s*5|FC5' }) {
                try {
                    $sc=$shell.CreateShortcut($lnk.FullName)
                    if($sc.TargetPath -match '(?i)FarCry5\.exe$'){Add-Candidate $sc.TargetPath}
                } catch {}
            }
        }
    } catch {} finally {
        if($shell){[void][Runtime.InteropServices.Marshal]::FinalReleaseComObject($shell)}
    }
}

# Output verified, deduplicated, canonical game roots
$verified=New-Object 'Collections.Generic.HashSet[string]' ([StringComparer]::OrdinalIgnoreCase)
foreach($p in $candidates) {
    try {
        if([IO.File]::Exists([IO.Path]::Combine($p,'bin\FarCry5.exe')) -and
           [IO.File]::Exists([IO.Path]::Combine($p,'bin\FC_m64.dll')) -and
           [IO.Directory]::Exists([IO.Path]::Combine($p,'data_final'))) {
            $canon=[IO.Path]::GetFullPath($p).TrimEnd('\')
            if($verified.Add($canon)){$canon}
        }
    } catch {}
}
