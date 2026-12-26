[CmdletBinding()]
param()
$ErrorActionPreference='Stop'
Set-StrictMode -Version 2
$compiler=Join-Path $env:WINDIR 'Microsoft.NET\Framework64\v4.0.30319\csc.exe'
if(-not (Test-Path -LiteralPath $compiler)){throw 'The .NET Framework 4 x64 compiler is required.'}
$work=Join-Path $PSScriptRoot 'obj'
$scripts=Join-Path $PSScriptRoot 'internal\scripts'
[void][IO.Directory]::CreateDirectory($work)
[void][IO.Directory]::CreateDirectory($scripts)
$oldTemp=$env:TEMP
$oldTmp=$env:TMP
Push-Location $PSScriptRoot
try {
    $env:TMP=$env:TEMP=$work
    foreach($file in Get-ChildItem -LiteralPath $PSScriptRoot -Filter '*.ps1' -File){
        $errors=$null
        [void][Management.Automation.Language.Parser]::ParseFile($file.FullName,[ref]$null,[ref]$errors)
        if($errors){throw "$($file.Name) $errors"}
        if($file.Name -notlike 'Test-*' -and $file.Name -ne 'Build-EnhancedLauncher.ps1'){
            Copy-Item -LiteralPath $file.FullName -Destination $scripts -Force
        }
    }
    $options=@('/nologo','/platform:x64','/optimize+','/warnaserror+','/r:System.Drawing.dll',
        '/r:System.Windows.Forms.dll','/r:System.Web.Extensions.dll','AppUI.cs','FC5VR.cs','RuntimeTile.cs')
    & $compiler /target:winexe /out:FC5VR.exe @options
    if($LASTEXITCODE){throw 'FC5VR compilation failed.'}
    & $compiler /target:exe /main:LauncherSmoke /out:obj\LauncherSmoke.exe @options LauncherSmoke.cs
    if($LASTEXITCODE){throw 'Launcher smoke test compilation failed.'}
    & .\Test-EnhancedLauncher.ps1 -Scripts $scripts -Work $work
    & .\obj\LauncherSmoke.exe $work
    if($LASTEXITCODE){throw 'Launcher smoke tests failed.'}
    'PASS FC5VR.exe and enhanced launcher tests'
} finally {
    $env:TMP=$oldTmp
    $env:TEMP=$oldTemp
    Pop-Location
}
