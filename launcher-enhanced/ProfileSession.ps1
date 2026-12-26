# Official storefront clients may already be running and do not inherit child
# environment variables. Stage only the two OFXR profile files transactionally.
function Get-OfxrHash([string]$Path){$stream=[IO.File]::OpenRead($Path);$sha=[Security.Cryptography.SHA256]::Create();try{[BitConverter]::ToString($sha.ComputeHash($stream)).Replace('-','')}finally{$stream.Dispose();$sha.Dispose()}}
function Assert-ProfilePath([string]$Path) {
    $full=[IO.Path]::GetFullPath($Path)
    if(-not [IO.Path]::IsPathRooted($Path) -or $full.StartsWith('\\')){throw 'OFXR profiles require absolute local paths.'}
    $part=$full
    while($part){
        if((Test-Path -LiteralPath $part) -and ((Get-Item -LiteralPath $part -Force).Attributes -band [IO.FileAttributes]::ReparsePoint)){throw 'OFXR profile junction/symlink is not supported.'}
        $parent=Split-Path $part -Parent;if($parent -eq $part){break};$part=$parent
    }
}
function Restore-OfxrProfiles([string]$Kit,[string]$Shared,[bool]$KeepChanges=$true) {
    $journal=Join-Path $Kit 'state\ofxr-session.json'
    Assert-ProfilePath $journal
    if(-not(Test-Path -LiteralPath $journal)){return}
    $j=Get-Content -LiteralPath $journal -Raw|ConvertFrom-Json
    if([IO.Path]::GetFullPath($j.shared) -ne [IO.Path]::GetFullPath($Shared)){throw 'OFXR recovery location mismatch.'}
    # Validate both backups before touching either shared profile.
    foreach($name in @('ofxr-bridge.ini','Profiles\FarCry5.exe.ini','RuntimeLayer\v681\ofxr_bridge.ini')) {
        $entry=@($j.files|Where-Object {$_.name -eq $name})
        if($entry.Count -ne 1){throw 'Invalid profile recovery record.'}
        $dst=Join-Path $Shared $name;$backup=Join-Path $Kit ('state\ofxr-original\'+$name)
        Assert-ProfilePath $dst;Assert-ProfilePath $backup;Assert-ProfilePath (Join-Path $Kit ('ofxr-profile\'+$name))
        if($entry[0].existed -and (Get-OfxrHash $backup) -ne $entry[0].hash){throw 'OFXR profile backup is not intact.'}
    }
    foreach($name in @('ofxr-bridge.ini','Profiles\FarCry5.exe.ini','RuntimeLayer\v681\ofxr_bridge.ini')) {
        $entry=@($j.files|Where-Object {$_.name -eq $name})
        $dst=Join-Path $Shared $name;$backup=Join-Path $Kit ('state\ofxr-original\'+$name)
        if($KeepChanges -and $name -notlike 'RuntimeLayer\*' -and (Test-Path -LiteralPath $dst)){Copy-Item -LiteralPath $dst -Destination (Join-Path $Kit ('ofxr-profile\'+$name)) -Force}
        if($entry[0].existed) {
            if((Get-OfxrHash $backup) -ne $entry[0].hash){throw 'OFXR profile backup is not intact.'}
            Copy-Item -LiteralPath $backup -Destination $dst -Force
        } elseif(Test-Path -LiteralPath $dst){Remove-Item -LiteralPath $dst}
    }
    Remove-Item -LiteralPath $journal
}
function Start-OfxrProfiles([string]$Kit,[string]$Shared) {
    Restore-OfxrProfiles $Kit $Shared
    foreach($name in @('ofxr-bridge.ini','Profiles\FarCry5.exe.ini','RuntimeLayer\v681\ofxr_bridge.ini')) {
        Assert-ProfilePath (Join-Path $Shared $name)
        Assert-ProfilePath (Join-Path $Kit ('state\ofxr-original\'+$name))
        Assert-ProfilePath (Join-Path $Kit ('ofxr-profile\'+$name))
    }
    $files=@()
    foreach($name in @('ofxr-bridge.ini','Profiles\FarCry5.exe.ini','RuntimeLayer\v681\ofxr_bridge.ini')) {
        $dst=Join-Path $Shared $name;$backup=Join-Path $Kit ('state\ofxr-original\'+$name)
        New-Item -ItemType Directory -Force -Path (Split-Path $backup),(Split-Path $dst)|Out-Null
        $exists=Test-Path -LiteralPath $dst
        if($exists){Copy-Item -LiteralPath $dst -Destination $backup -Force}
        $files+=[pscustomobject]@{name=$name;existed=$exists;hash=$(if($exists){Get-OfxrHash $dst}else{''})}
    }
    [pscustomobject]@{shared=[IO.Path]::GetFullPath($Shared);files=$files}|ConvertTo-Json -Depth 4|Set-Content -LiteralPath (Join-Path $Kit 'state\ofxr-session.json') -Encoding UTF8
    try {foreach($name in @('ofxr-bridge.ini','Profiles\FarCry5.exe.ini')){Copy-Item -LiteralPath (Join-Path $Kit ('ofxr-profile\'+$name)) -Destination (Join-Path $Shared $name) -Force}}
    catch {Restore-OfxrProfiles $Kit $Shared $false;throw}
}
