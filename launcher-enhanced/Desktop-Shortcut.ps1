function Get-ShortcutLocations($State){
    $folder=Join-Path $State.startMenu 'Far Cry 5 VR'
    @(
        @{id='desktop';folder=$State.desktop;name='Far Cry 5 VR.lnk';argument=''}
        @{id='play';folder=$folder;name='Far Cry 5 VR.lnk';argument=''}
        @{id='settings';folder=$folder;name='Far Cry 5 VR Settings.lnk';argument='--launcher'}
    )
}
function New-CustomerShortcuts($State){
    $exe=Join-Path $State.installRoot 'FC5VR.exe'
    if(-not [IO.File]::Exists($exe)){throw 'FC5VR.exe is missing.'}
    $shell=New-Object -ComObject WScript.Shell
    try {
        foreach($item in Get-ShortcutLocations $State){
            $link=$null
            $replace=$false
            $path=Join-Path $item.folder $item.name
            $record=Join-Path $State.installRoot ('internal\state\shortcut-'+$item.id+'.json')
            $temp=Join-Path $item.folder ([guid]::NewGuid().ToString('N')+'.lnk')
            try {
                if(Test-Path -LiteralPath $path){
                    if(Test-Path -LiteralPath $record){
                        $old=Get-Content -LiteralPath $record -Raw -Encoding UTF8|ConvertFrom-Json
                        if($old.path -eq $path -and (Hash $path) -eq $old.sha256){
                            $existing=$shell.CreateShortcut($path)
                            try {
                                if($existing.TargetPath -eq $exe -and $existing.Arguments -eq $item.argument){continue}
                                $replace=$existing.TargetPath -eq $exe -and $existing.Arguments -eq '--play' -and !$item.argument
                            } finally {[void][Runtime.InteropServices.Marshal]::FinalReleaseComObject($existing)}
                        }
                    }
                    if(-not $replace){Write-Warning "Kept existing shortcut $path";continue}
                }
                [void][IO.Directory]::CreateDirectory($item.folder)
                $link=$shell.CreateShortcut($temp)
                $link.TargetPath=$exe
                $link.Arguments=$item.argument
                $link.WorkingDirectory=$State.installRoot
                $link.IconLocation=$exe+',0'
                $link.Description='Far Cry 5 VR'
                $link.Save()
                if($replace){
                    if((Hash $path) -ne $old.sha256){Write-Warning "Kept modified shortcut $path";continue}
                    [IO.File]::Replace($temp,$path,[System.Management.Automation.Language.NullString]::Value)
                }else{[IO.File]::Move($temp,$path)}
                Write-AtomicText $record ([pscustomobject]@{path=$path;sha256=(Hash $path)}|ConvertTo-Json)
            } catch {Write-Warning "Could not create $path. $($_.Exception.Message)"}
            finally {
                if($link){[void][Runtime.InteropServices.Marshal]::FinalReleaseComObject($link)}
                if([IO.File]::Exists($temp)){[IO.File]::Delete($temp)}
            }
        }
    } finally {[void][Runtime.InteropServices.Marshal]::FinalReleaseComObject($shell)}
}
function Remove-CustomerShortcuts($State){
    foreach($item in Get-ShortcutLocations $State){
        $record=Join-Path $State.installRoot ('internal\state\shortcut-'+$item.id+'.json')
        $path=Join-Path $item.folder $item.name
        if(-not [IO.File]::Exists($record) -or -not [IO.File]::Exists($path)){continue}
        $saved=Get-Content -LiteralPath $record -Raw -Encoding UTF8|ConvertFrom-Json
        if($saved.path -eq $path -and (Hash $path) -eq $saved.sha256){Remove-Item -LiteralPath $path}
        else {Write-Warning "Kept modified shortcut $path"}
    }
    $folder=Join-Path $State.startMenu 'Far Cry 5 VR'
    if($State.createdMenu -and [IO.Directory]::Exists($folder) -and -not [IO.Directory]::GetFileSystemEntries($folder).Length){
        [IO.Directory]::Delete($folder,$false)
    }
}
$registrationKey='HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\FCVVR-EasyInstall'
function Register-CustomerApp($State){
    if($State.skipRegistration){return}
    if(Test-Path -LiteralPath $registrationKey){throw 'An EasyInstall registration already exists. Uninstall that copy first.'}
    $exe=Join-Path $State.installRoot 'FC5VR.exe'
    $values=@{
        DisplayName='Far Cry 5 VR';DisplayVersion='1.1.4-nightly';Publisher='Far Cry VVR EasyInstall'
        InstallLocation=$State.installRoot;DisplayIcon=('"'+$exe+'",0')
        UninstallString=('"'+$exe+'" --uninstall');InstallId=$State.id
    }
    New-Item -Path $registrationKey | Out-Null
    try {
        foreach($name in $values.Keys){New-ItemProperty -LiteralPath $registrationKey -Name $name -PropertyType String -Value $values[$name]|Out-Null}
        foreach($name in 'NoModify','NoRepair'){New-ItemProperty -LiteralPath $registrationKey -Name $name -PropertyType DWord -Value 1|Out-Null}
    } catch {Remove-Item -LiteralPath $registrationKey;throw}
}
function Unregister-CustomerApp($State,[bool]$Skip=$false){
    if($State.skipRegistration -or $Skip){return}
    if(Test-Path -LiteralPath $registrationKey){
        $entry=Get-ItemProperty -LiteralPath $registrationKey
        if($entry.InstallId -eq $State.id -and $entry.InstallLocation -eq $State.installRoot){Remove-Item -LiteralPath $registrationKey}
        else {Write-Warning 'Kept the Installed Apps entry belonging to another installation.'}
    }
}
