param([Parameter(Mandatory=$true)][string]$GameRoot,[string]$EpicManifests=(Join-Path $env:ProgramData 'Epic\EpicGamesLauncher\Data\Manifests'),[string[]]$SteamLibraries)
$ErrorActionPreference='Stop'
$root=[IO.Path]::GetFullPath($GameRoot).TrimEnd('\')
$exe=Join-Path $root 'bin\FarCry5.exe'
if(-not(Test-Path -LiteralPath $exe)){throw 'FarCry5.exe missing from selected game.'}
# A folder name alone is not evidence of a Steam installation.
$common=Split-Path $root -Parent;$steamapps=Split-Path $common -Parent
$acf=Join-Path $steamapps 'appmanifest_552520.acf'
if((Split-Path $common -Leaf) -eq 'common' -and (Test-Path -LiteralPath $acf)) {
    $text=Get-Content -LiteralPath $acf -Raw
    $dir=[regex]::Match($text,'"installdir"\s+"([^"]+)"').Groups[1].Value
    $id=[regex]::Match($text,'"appid"\s+"([^"]+)"').Groups[1].Value
    if($id -eq '552520' -and $dir -eq (Split-Path $root -Leaf)) {
        if(-not $SteamLibraries) {
            $known=New-Object 'Collections.Generic.HashSet[string]' ([StringComparer]::OrdinalIgnoreCase)
            foreach($key in @('HKCU:\SOFTWARE\Valve\Steam','HKLM:\SOFTWARE\WOW6432Node\Valve\Steam','HKLM:\SOFTWARE\Valve\Steam')) {
                $p=Get-ItemProperty $key -ErrorAction SilentlyContinue
                foreach($path in @($p.SteamPath,$p.InstallPath)){if($path){[void]$known.Add([IO.Path]::GetFullPath($path).TrimEnd('\'))}}
            }
            foreach($lib in @($known)) {
                $vdf=Join-Path $lib 'steamapps\libraryfolders.vdf'
                if(Test-Path -LiteralPath $vdf){foreach($line in Get-Content -LiteralPath $vdf){if($line -match '"path"\s+"([^"]+)"'){[void]$known.Add([IO.Path]::GetFullPath(($Matches[1] -replace '\\\\','\')).TrimEnd('\'))}}}
            }
            $SteamLibraries=@($known)
        }
        $library=Split-Path $steamapps -Parent
        if($library -notin $SteamLibraries){throw 'This Steam library is not registered with Steam. Add it to Steam or choose the registered installation; no URI was launched.'}
        [pscustomobject]@{store='Steam';method='uri';target='steam://run/552520';expectedExe=$exe};exit
    }
}
$epic=@()
if(Test-Path -LiteralPath $EpicManifests) {
    foreach($file in Get-ChildItem -LiteralPath $EpicManifests -Filter '*.item' -File) {
        try{$item=Get-Content -LiteralPath $file.FullName -Raw|ConvertFrom-Json
            if($item.InstallLocation -and [IO.Path]::GetFullPath($item.InstallLocation).TrimEnd('\') -eq $root -and $item.AppName){$epic+=$item}
        }catch{}
    }
}
if($epic.Count -gt 1){throw 'Multiple Epic entries match this directory; resolve the duplicate installation first.'}
if($epic.Count -eq 1) {
    $item=$epic[0];$id=$item.AppName
    if($item.CatalogNamespace -and $item.CatalogItemId){$id=$item.CatalogNamespace+':'+$item.CatalogItemId+':'+$item.AppName}
    [pscustomobject]@{store='Epic';method='uri';target=('com.epicgames.launcher://apps/'+[Uri]::EscapeDataString($id)+'?action=launch&silent=true');expectedExe=$exe};exit
}
$store='Direct / manually selected'
foreach($base in @('HKLM:\SOFTWARE\WOW6432Node\Ubisoft\Launcher\Installs','HKLM:\SOFTWARE\Ubisoft\Launcher\Installs')) {
    foreach($key in Get-ChildItem -LiteralPath $base -ErrorAction SilentlyContinue) {
        $p=Get-ItemProperty -LiteralPath $key.PSPath
        if($p.InstallDir -and [IO.Path]::GetFullPath($p.InstallDir).TrimEnd('\') -eq $root){$store='Ubisoft Connect'}
    }
}
[pscustomobject]@{store=$store;method='exe';target=$exe;expectedExe=$exe}
