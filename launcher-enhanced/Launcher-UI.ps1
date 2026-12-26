. (Join-Path $PSScriptRoot 'Dialog-Visibility.ps1')
Add-Type -AssemblyName System.Windows.Forms,System.Drawing
function Ui-Color($Hex){[Drawing.ColorTranslator]::FromHtml($Hex)}
function New-UiLabel([string]$Text,[float]$Size=11,[string]$Color='#CBD5E1',[bool]$Bold=$false) {
    $c=New-Object Windows.Forms.Label
    $c.Text=$Text;$c.ForeColor=Ui-Color $Color;$c.UseMnemonic=$false
    $style=if($Bold){[Drawing.FontStyle]::Bold}else{[Drawing.FontStyle]::Regular}
    $c.Font=New-Object Drawing.Font('Segoe UI',$Size,$style)
    $c.AutoSize=$true;$c.Dock='Fill';$c.Margin=New-Object Windows.Forms.Padding(4,6,4,8)
    return $c
}
function New-UiButton([string]$Text,[bool]$Primary=$false) {
    $b=New-Object Windows.Forms.Button
    $b.Text=$Text;$b.UseMnemonic=$false;$b.FlatStyle='Flat';$b.FlatAppearance.BorderSize=0
    $b.BackColor=Ui-Color $(if($Primary){'#00F0FF'}else{'#121622'})
    $b.ForeColor=Ui-Color $(if($Primary){'#0B0F17'}else{'#F1F5F9'})
    $b.Font=New-Object Drawing.Font('Segoe UI',10,[Drawing.FontStyle]::Bold)
    $b.Cursor=[Windows.Forms.Cursors]::Hand;$b.Dock='Fill';$b.AutoSize=$true
    $b.Padding=New-Object Windows.Forms.Padding(6)
    return $b
}
function New-UiForm([string]$Title,[int]$Height) {
    [Windows.Forms.Application]::EnableVisualStyles()
    $f=New-Object Windows.Forms.Form
    $f.Text=$Title;$f.BackColor=Ui-Color '#090B10';$f.ForeColor=Ui-Color '#F1F5F9'
    $f.Font=New-Object Drawing.Font('Segoe UI',10)
    $f.StartPosition='CenterScreen';$f.AutoScaleDimensions=New-Object Drawing.SizeF(96,96)
    $f.AutoScaleMode='Dpi';$f.AutoScroll=$true;$f.ClientSize=New-Object Drawing.Size(570,$Height)
    $f.Padding=New-Object Windows.Forms.Padding(22)
    Register-CustomerDialogVisibility $f
    $table=New-Object Windows.Forms.TableLayoutPanel
    $table.Dock='Top';$table.AutoSize=$true;$table.ColumnCount=1
    [void]$table.ColumnStyles.Add([Windows.Forms.ColumnStyle]::new('Percent',100))
    $f.Controls.Add($table)
    $f.Add_Shown({
        $area=[Windows.Forms.Screen]::FromControl($this).WorkingArea
        $this.Height=[Math]::Min($this.Height,($area.Height-20))
        $this.Width=[Math]::Min($this.Width,($area.Width-20))
        $this.Top=[Math]::Max($area.Top,$this.Top)
        $this.Left=[Math]::Max($area.Left,$this.Left)
    })
    $table.Controls.Add((New-UiLabel 'FAR CRY 5 VR     /     VVR 1.1.4-nightly' 9 '#00F0FF' $true))
    return $f
}
function Show-CustomerChoice([string]$Title,[string]$Message,[string[]]$Choices,[string]$Color='#F59E0B'){
    $form=New-UiForm 'Far Cry 5 VR' (310+48*$Choices.Length)
    $table=$form.Controls[0]
    $table.Controls.Add((New-UiLabel $Title 18 $Color $true))
    $detail=New-UiLabel $Message
    $detail.BackColor=Ui-Color '#121622';$detail.Padding=New-Object Windows.Forms.Padding(14)
    $table.Controls.Add($detail)
    $form.Tag=-1
    for($i=0;$i -lt $Choices.Length;$i++){
        $button=New-UiButton $Choices[$i] ($i -eq 0)
        $button.Tag=$i
        $button.Add_Click({$owner=$this.FindForm();$owner.Tag=$this.Tag;$owner.Close()})
        $table.Controls.Add($button)
    }
    try {[void]$form.ShowDialog();return $form.Tag}finally{$form.Dispose()}
}
function New-CustomerLaunchCard {
    $form=New-UiForm 'Far Cry 5 VR' 455
    $title=New-UiLabel 'Waiting for your headset' 20 '#F1F5F9' $true
    $detail=New-UiLabel 'The game will start once OpenXR detects your headset.'
    $status=New-UiLabel 'CHECKING CONNECTION' 10 '#00F0FF' $true
    $steps=New-UiLabel 'Connect your headset in your VR software. Put it on and wake the display.'
    $steps.BackColor=Ui-Color '#121622';$steps.Padding=New-Object Windows.Forms.Padding(14)
    $elapsed=New-UiLabel 'You can cancel before the game starts.' 9 '#8E9AB0'
    $change=New-UiButton ''
    $change.Enabled=$false
    $change.ForeColor=Ui-Color '#00F0FF'
    $cancel=New-UiButton 'Cancel'
    $card=[pscustomobject]@{Form=$form;Title=$title;Detail=$detail;Status=$status;Steps=$steps;Elapsed=$elapsed;Cancel=$cancel;Cancelled=$false;CanClose=$false;Started=[datetime]::UtcNow;SwitchButton=$change;SwitchTo=$null}
    $change.Add_Click({
        if($this.Enabled){
            $this.FindForm().Tag.SwitchTo=$this.Tag
            $this.Enabled=$false
        }
    })
    $form.Tag=$card;$cancel.Add_Click({$this.FindForm().Close()})
    $form.Add_FormClosing({if(-not $this.Tag.CanClose){$this.Tag.Cancelled=$true}})
    $form.Controls[0].Controls.AddRange(@($title,$detail,$status,$steps,$elapsed,$change,$cancel))
    return $card
}
function Set-CustomerWaitRuntime($Card,$Info) {
    $Card.SwitchTo=$null
    $other=Get-OtherRuntime $Info.runtime
    $Card.SwitchButton.Tag=$other
    $Card.SwitchButton.Text=if($other -eq 'SteamVR'){'Switch to SteamVR'}else{'Switch to Virtual Desktop'}
    $otherPath=if($other -eq 'SteamVR'){$Info.steamPath}else{$Info.vdPath}
    $Card.SwitchButton.Enabled=[IO.File]::Exists($otherPath)
    $name=if($Info.runtime -eq 'SteamVR'){'SteamVR'}else{'Virtual Desktop (VDXR)'}
    Update-CustomerLaunchCard $Card 'Waiting for your headset' "Waiting for $name to detect your headset." 'CHECKING CONNECTION'
}
function Update-CustomerLaunchCard($Card,[string]$Title,[string]$Detail,[string]$Status='PLEASE WAIT') {
    if($Card.Form.IsDisposed){return}
    $Card.Title.Text=$Title;$Card.Detail.Text=$Detail;$Card.Status.Text=$Status
    [Windows.Forms.Application]::DoEvents()
}
function Wait-CustomerRuntime([string]$Root,$Card,$Info) {
    Set-CustomerWaitRuntime $Card $Info
    if(-not $Card.Form.Visible){$Card.Form.Show()}
    if($Info.runtime -eq 'SteamVR' -and -not (Get-Process vrserver -ErrorAction SilentlyContinue)){
        Update-CustomerLaunchCard $Card 'Starting SteamVR' 'Waiting for the SteamVR server.' 'STARTING'
        if($Card.Cancelled){throw [OperationCanceledException]::new('Launch cancelled.')}
        if($Card.SwitchTo){return}
        Start-TargetSteamVR $Info
        for($i=0;$i -lt 150;$i++){
            [Windows.Forms.Application]::DoEvents()
            if($Card.Cancelled){throw [OperationCanceledException]::new('Launch cancelled.')}
            if($Card.SwitchTo){return}
            if(Get-Process vrserver -ErrorAction SilentlyContinue){break}
            Start-Sleep -Milliseconds 200
        }
        if($i -ge 150){throw 'SteamVR did not start within 30 seconds. Start it manually and retry.'}
        Set-CustomerWaitRuntime $Card $Info
    }
    if($Card.Cancelled){throw [OperationCanceledException]::new('Launch cancelled.')}
    if(-not $Card.SwitchTo){Wait-CustomerHeadset -Root $Root -Card $Card -RuntimePath $Info.path}
}
function Wait-CustomerHeadset([string]$Root,$Card,[string]$HelperPath,[string]$HelperArguments='',[string]$RuntimePath) {
    if(-not $HelperPath){$HelperPath=Join-Path $Root 'helpers\wait_headset.exe'}
    $info=New-HeadsetStartInfo $HelperPath $HelperArguments $RuntimePath
    $worker=[Diagnostics.Process]::Start($info)
    try {
        $stdout=$worker.StandardOutput.ReadToEndAsync();$stderr=$worker.StandardError.ReadToEndAsync()
        if(-not $Card.Form.Visible){$Card.Form.Show()}
        do {
            $finished=$worker.WaitForExit(150)
            [Windows.Forms.Application]::DoEvents()
            if($Card.Cancelled){throw [OperationCanceledException]::new('Launch cancelled before headset readiness.')}
            if($Card.SwitchTo){return}
            if(-not $Card.Form.IsDisposed){$seconds=[int]([datetime]::UtcNow-$Card.Started).TotalSeconds;$Card.Elapsed.Text="Waiting ${seconds}s. You can cancel safely.";$Card.Status.Text='CHECKING CONNECTION'+('.'*($seconds%4))}
        } until($finished)
        if($worker.ExitCode -ne 0){throw ('Headset check failed (exit '+$worker.ExitCode+'). '+$stdout.Result+' '+$stderr.Result)}
        $Card.SwitchButton.Enabled=$false
        $Card.SwitchButton.Visible=$false
        Update-CustomerLaunchCard $Card 'Headset connected' 'Checking the installed mod before launch.' 'CONNECTED'
        if($Card.Cancelled){throw [OperationCanceledException]::new('Launch cancelled.')}
        if(-not $Card.Form.IsDisposed){$Card.Steps.Text="Keep the headset connected.`r`nThe same Far Cry 5 installation will start next."}
    } finally {Stop-HeadsetWorker $worker}
}
function Close-CustomerLaunchCard($Card) {
    if($Card -and -not $Card.Form.IsDisposed){$Card.CanClose=$true;$Card.Form.Close();$Card.Form.Dispose()}
}
function Show-CustomerLaunchError([string]$Message) {
    [void](Show-CustomerChoice 'Launch stopped' $Message @('Close') '#EF4444')
}
