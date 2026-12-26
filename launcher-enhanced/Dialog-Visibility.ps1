# STARTUPINFO(SW_HIDE), used to hide the PowerShell console, can also hide the
# first WinForms dialog. Explicitly show the dialog after its first show request.
if(-not ('CustomRenderDialogVisibility' -as [type])) {
    Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
public static class CustomRenderDialogVisibility {
 [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h);
 [DllImport("user32.dll")] public static extern bool ShowWindow(IntPtr h,int command);
 [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr h);
 [DllImport("dwmapi.dll")] public static extern int DwmSetWindowAttribute(IntPtr h,int attribute,ref int value,int size);
}
'@
}
function Register-CustomerDialogVisibility($Form) {
    $Form.Add_HandleCreated({
        try {
            $dark=1
            [void][CustomRenderDialogVisibility]::DwmSetWindowAttribute($this.Handle,20,[ref]$dark,4)
        } catch { }
    })
    $Form.Add_Shown({
        $targetForm=$this
        $show={
            if(-not $targetForm.IsDisposed){
                [void][CustomRenderDialogVisibility]::ShowWindow($targetForm.Handle,5)
                if($targetForm.Opacity -gt 0){$targetForm.Activate()}
            }
        }.GetNewClosure()
        [void]$targetForm.BeginInvoke([Action]$show)
    })
}
