# Recognize cloud placeholders, not redirecting junctions/symlinks. Used only
# for the customer's Documents game profile, never game/payload destinations.
if(-not ('CustomRender.CloudPath' -as [type])) {
Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
namespace CustomRender {
 public static class CloudPath {
  [StructLayout(LayoutKind.Sequential)] struct TagInfo {public uint Attributes;public uint Tag;}
  [DllImport("kernel32.dll",CharSet=CharSet.Unicode,SetLastError=true)] static extern IntPtr CreateFile(string path,uint access,uint share,IntPtr security,uint creation,uint flags,IntPtr template);
  [DllImport("kernel32.dll",SetLastError=true)] static extern bool GetFileInformationByHandleEx(IntPtr h,int kind,out TagInfo info,uint size);
  [DllImport("kernel32.dll")] static extern bool CloseHandle(IntPtr h);
  public static bool AllowedTag(uint tag){return (tag & 0xFFFF0FFFu)==0x9000001Au;}
  public static bool IsCloud(string path){
   var h=CreateFile(path,0,7,IntPtr.Zero,3,0x02200000,IntPtr.Zero);
   if(h==new IntPtr(-1))return false;
   try {TagInfo info;return GetFileInformationByHandleEx(h,9,out info,8)&&AllowedTag(info.Tag);}
   finally {CloseHandle(h);}
  }
 }
}
'@
}
