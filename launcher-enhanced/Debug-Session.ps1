param([string]$KitRoot=(Split-Path $PSScriptRoot -Parent),[switch]$LibraryOnly)
$ErrorActionPreference='Stop'
. (Join-Path $PSScriptRoot 'Dialog-Visibility.ps1')
function Get-DebugEnabled([string]$Kit) {
    $p=Join-Path $Kit 'state\debug-options.json'
    if(-not(Test-Path -LiteralPath $p)){return $false}
    try {$v=Get-Content -LiteralPath $p -Raw|ConvertFrom-Json;return ($v.enabled -is [bool] -and $v.enabled)}catch{return $false}
}
function Set-DebugEnabled([string]$Kit,[bool]$Enabled) {
    New-Item -ItemType Directory -Path (Join-Path $Kit 'state') -Force|Out-Null
    [pscustomobject]@{enabled=$Enabled}|ConvertTo-Json|Set-Content -LiteralPath (Join-Path $Kit 'state\debug-options.json') -Encoding UTF8
}
function Set-DebugIni([string]$Path,[string]$Section,[string]$Key,[string]$Value) {
    $lines=[IO.File]::ReadAllLines($Path);$output=New-Object 'Collections.Generic.List[string]'
    $inside=$false;$seen=$false;$written=$false
    foreach($line in $lines) {
        if($line -match '^\[([^\]]+)\]') {
            if($inside -and -not $written){$output.Add($Key+'='+$Value);$written=$true}
            $inside=$Matches[1] -eq $Section;if($inside){$seen=$true}
        }
        if($inside -and $line -match ('^'+[regex]::Escape($Key)+'\s*=')){$output.Add($Key+'='+$Value);$written=$true}else{$output.Add($line)}
    }
    if(-not $seen){$output.Add('['+$Section+']')}
    if(-not $written){$output.Add($Key+'='+$Value)}
    [IO.File]::WriteAllLines($Path,$output.ToArray(),[Text.UTF8Encoding]::new($false))
}
function Initialize-DebugSession([string]$Kit,[string]$Bin,[bool]$Enabled) {
    if(Get-Process FarCry5 -ErrorAction SilentlyContinue){throw 'Cannot change debug session while Far Cry 5 is running.'}
    $number=if($Enabled){'1'}else{'0'}
    foreach($rel in @('ofxr-profile\ofxr-bridge.ini','ofxr-profile\Profiles\FarCry5.exe.ini')) {
        $path=Join-Path $Kit $rel
        Set-DebugIni $path 'ofxr' 'diagnostics' $number
        Set-DebugIni $path 'ofxr' 'benchmark_csv' $number
        if($rel -eq 'ofxr-profile\ofxr-bridge.ini'){Set-DebugIni $path 'tray' 'diagnostics' $number}
    }
}
function Read-DebugTail([string]$Path,[int]$Limit=524288) {
    $stream=[IO.File]::Open($Path,[IO.FileMode]::Open,[IO.FileAccess]::Read,([IO.FileShare]::ReadWrite -bor [IO.FileShare]::Delete))
    try {
        $start=[math]::Max(0,$stream.Length-$Limit);[void]$stream.Seek($start,[IO.SeekOrigin]::Begin)
        $buffer=New-Object byte[] ([int][math]::Min($Limit,$stream.Length));$count=$stream.Read($buffer,0,$buffer.Length)
        $text=[Text.Encoding]::UTF8.GetString($buffer,0,$count)
        if($start -gt 0){$text="[Earlier bytes omitted; bounded log tail]`r`n"+$text}
        return $text
    } finally {$stream.Dispose()}
}
function Set-DebugRuntimeLogging([string]$Shared,[bool]$Enabled) {
    # Call only after Start-OfxrProfiles journals this exact runtime INI.
    $path=Join-Path $Shared 'RuntimeLayer\v681\ofxr_bridge.ini'
    New-Item -ItemType Directory -Path (Split-Path $path) -Force|Out-Null
    if(-not(Test-Path -LiteralPath $path)){[IO.File]::WriteAllText($path,'')}
    $value=if($Enabled){'1'}else{'0'}
    Set-DebugIni $path 'diagnostics' 'logging_enabled' $value
    if(-not $Enabled){foreach($key in @('crash_debug','timing_capture','pose_cadence_capture','gpu_instrumentation_enabled')){Set-DebugIni $path 'diagnostics' $key '0'}}
}
function New-CombinedDebugReport([string]$Kit,[string]$Bin,[datetime]$StartedUtc,[int]$GameId,[string]$ExitCode,[string]$OfxrLogs=(Join-Path $env:LOCALAPPDATA 'ofxr-bridge\RuntimeLayer\v681'),[string]$VdLog='C:\ProgramData\Virtual Desktop\OpenXR.log') {
    $paths=New-Object 'Collections.Generic.List[string]'
    foreach($name in @('fc5vr_log.txt','fc5vr_settings.txt','fc5vr_resolution.txt','fc5vr_debug.txt')){if(Test-Path -LiteralPath (Join-Path $Bin $name)){$paths.Add((Join-Path $Bin $name))}}
    foreach($folder in @((Join-Path $Bin 'fc5vr_logs'),$OfxrLogs)) {
        if(-not(Test-Path -LiteralPath $folder)){continue}
        foreach($f in Get-ChildItem -LiteralPath $folder -File -Recurse|Where-Object {$_.LastWriteTimeUtc -ge $StartedUtc -and $_.Extension -in @('.txt','.log','.csv') -and $_.Name -notlike '*.dmp*'}|Sort-Object LastWriteTimeUtc -Descending|Select-Object -First 12) {
            if($f.Name -match 'pid(\d+)' -and [int]$Matches[1] -ne $GameId){continue}
            if($folder -eq $OfxrLogs -and $f.Name -notmatch ('pid'+$GameId+'(?:\D|$)')){continue}
            $paths.Add($f.FullName)
        }
    }
    if((Test-Path -LiteralPath $VdLog) -and (Get-Item -LiteralPath $VdLog).LastWriteTimeUtc -ge $StartedUtc){$paths.Add($VdLog)}
    foreach($rel in @('ofxr-profile\ofxr-bridge.ini','ofxr-profile\Profiles\FarCry5.exe.ini')){if(Test-Path -LiteralPath (Join-Path $Kit $rel)){$paths.Add((Join-Path $Kit $rel))}}
    $text=New-Object Text.StringBuilder
    if([string]::IsNullOrWhiteSpace($ExitCode)){$ExitCode='unavailable (not evidence of a clean exit)'}
    [void]$text.AppendLine("Far Cry 5 VR (VVR 1.1.4-nightly EasyInstall) combined debug feedback`r`nSession UTC: $($StartedUtc.ToString('o'))`r`nGame PID: $GameId; exit code: $ExitCode`r`nReview before sharing. Bounded text only; no memory dumps, saves or screenshots. Nothing uploaded.`r`nA no-frame watchdog warning can also follow headset sleep/disconnection. It does not by itself prove a game crash.`r`nWhen sharing, describe what happened and whether the headset was connected.")
    foreach($path in $paths|Select-Object -Unique) {
        if($text.Length -ge 4MB){[void]$text.AppendLine('[Report size limit reached]');break}
        if((Split-Path $path -Leaf) -eq 'fc5vr_log.txt' -and (Get-Item $path).LastWriteTimeUtc -lt $StartedUtc){continue}
        [void]$text.AppendLine("`r`n===== $(Split-Path $path -Leaf) =====")
        try {[void]$text.AppendLine((Read-DebugTail $path))}catch{[void]$text.AppendLine('[File unavailable at collection time]')}
    }
    $safe=[regex]::Replace($text.ToString(),'(?i)[A-Z]:[\\/]Users[\\/][^\\/\s"'']+','<USER>')
    $safe=[regex]::Replace($safe,'\b(?:\d{1,3}\.){3}\d{1,3}\b','<IP>')
    $folder=Join-Path $Kit 'feedback';New-Item -ItemType Directory -Path $folder -Force|Out-Null
    $path=Join-Path $folder ('debug-'+$StartedUtc.ToString('yyyyMMdd-HHmmssfff')+'-pid'+$GameId+'.txt')
    if(Test-Path -LiteralPath $path){throw 'Report already exists; not overwritten.'}
    [IO.File]::WriteAllText($path,$safe,[Text.UTF8Encoding]::new($false));return $path
}
function New-DebugFeedbackArchive([string]$Report) {
    Add-Type -AssemblyName System.IO.Compression,System.IO.Compression.FileSystem
    $item=Get-Item -LiteralPath $Report -ErrorAction Stop
    if($item.Length -gt 16MB){throw 'Feedback report exceeds the safe ZIP input limit.'}
    $zip=[IO.Path]::ChangeExtension($item.FullName,'.zip')
    # CreateNew refuses an existing file. Only this bounded, redacted report is included.
    $stream=[IO.File]::Open($zip,[IO.FileMode]::CreateNew,[IO.FileAccess]::ReadWrite,[IO.FileShare]::None)
    try {
        $archive=New-Object IO.Compression.ZipArchive($stream,[IO.Compression.ZipArchiveMode]::Create,$true)
        try {[void][IO.Compression.ZipFileExtensions]::CreateEntryFromFile($archive,$item.FullName,'report.txt',[IO.Compression.CompressionLevel]::Optimal)}finally{$archive.Dispose()}
    } finally {$stream.Dispose()}
    return $zip
}
function New-DebugArchiveClipboardData([string]$Path) {
    Add-Type -AssemblyName System.Windows.Forms
    $file=Get-Item -LiteralPath $Path -ErrorAction Stop
    if($file.Extension -ne '.zip'){throw 'Only a feedback ZIP can be copied.'}
    $list=New-Object Collections.Specialized.StringCollection;[void]$list.Add($file.FullName)
    $data=New-Object Windows.Forms.DataObject;$data.SetFileDropList($list)
    $data.SetData('Preferred DropEffect',(New-Object IO.MemoryStream(,[byte[]](1,0,0,0))))
    return $data
}
function Show-DebugFeedback([bool]$Enabled,[string]$Kit,[string]$Bin,[datetime]$StartedUtc,[int]$GameId,[string]$ExitCode,[string]$PreparedReport='') {
    if(-not $Enabled -or $GameId -le 0){return}
    Add-Type -AssemblyName System.Windows.Forms,System.Drawing
    $report=$PreparedReport
    if(-not $report){$report=New-CombinedDebugReport $Kit $Bin $StartedUtc $GameId $ExitCode}
    $zip=New-DebugFeedbackArchive $report
    . (Join-Path $PSScriptRoot 'Launcher-UI.ps1')
    $form=New-UiForm 'Game session ended - debug feedback' 570
    $form.Controls.Clear()
    $label=New-UiLabel '' 10
    $label.Dock='Top'
    $label.MaximumSize=New-Object Drawing.Size(510,0)
    $label.Text="Copy the feedback ZIP to send with your report? ($([math]::Round((Get-Item $zip).Length/1KB,1)) KB)`r`nCopy ZIP copies the actual file, not text. Paste it into a chat that accepts files.`r`nReview the report below. Memory dumps are excluded. Nothing is sent automatically."
    $box=New-Object Windows.Forms.TextBox;$box.Multiline=$true;$box.ReadOnly=$true;$box.ScrollBars='Both';$box.WordWrap=$false;$box.Dock='Fill';$box.Text=[IO.File]::ReadAllText($report)
    $buttons=New-Object Windows.Forms.FlowLayoutPanel;$buttons.Dock='Bottom';$buttons.AutoSize=$true
    $box.BackColor=Ui-Color '#0B0F17';$box.ForeColor=Ui-Color '#CBD5E1'
    $copy=New-UiButton 'Copy ZIP' $true
    $close=New-UiButton 'Not now'
    $form.Tag=[pscustomobject]@{Path=$zip}
    $copy.Add_Click({try {$data=New-DebugArchiveClipboardData $this.FindForm().Tag.Path;[Windows.Forms.Clipboard]::SetDataObject($data,$true);$this.Text='ZIP copied'}catch{[void][Windows.Forms.MessageBox]::Show($_.Exception.Message)}})
    $close.Add_Click({$this.FindForm().Close()});$buttons.Controls.AddRange(@($copy,$close))
    $form.Controls.Add($box);$form.Controls.Add($buttons);$form.Controls.Add($label)
    try {[void]$form.ShowDialog()}finally{$form.Dispose()}
}
function Show-DebugOptions([string]$Kit) {
    . (Join-Path $PSScriptRoot 'Launcher-UI.ps1')
    $status=if(Get-DebugEnabled $Kit){'ON'}else{'OFF'}
    $answer=Show-CustomerChoice "Debug logging  /  $status" 'Enable OFXR logs for future launches and offer a feedback ZIP after each session. Nothing uploads automatically.' @('Enable logging','Disable logging','Cancel') '#38BDF8'
    if($answer -in 0,1){Set-DebugEnabled $Kit ($answer -eq 0)}
}
if(-not $LibraryOnly){Show-DebugOptions $KitRoot}
