param([switch]$Force,[switch]$LibraryOnly)
$ErrorActionPreference='Stop'
. (Join-Path $PSScriptRoot 'Runtime.ps1')
function Get-SetupAdvice($Info){
    $body=switch($Info.runtime){
        'VDXR' {
            "Connect the headset in Virtual Desktop and check that streaming works.`r`n`r`nUsing OFXR? Set Streaming > Synchronous Spacewarp to Disabled.`r`n`r`nTo see streaming stats, turn on Streaming > Show performance overlay."
        }
        'SteamVR' {
            "Start SteamVR and confirm that the headset is ready.`r`n`r`nDisable SteamVR Motion Smoothing when using OFXR. For performance details, open SteamVR's frame timing graph."
        }
        'Other' {
            "Connect your headset and confirm it is ready in your OpenXR software. Check support for OpenXR layers before using OFXR. If you have trouble, try Frame Gen OFF."
        }
        default {
            "No usable OpenXR runtime was found. Install or open your headset software, select its OpenXR runtime, then reopen this guide."
        }
    }
    $steam=if($Info.steamInstalled){'SteamVR installed'}else{'SteamVR installation not detected'}
    return "$body`r`n`r`n$steam. This guide leaves your runtime unchanged."
}
if($Force -and -not $LibraryOnly){
    . (Join-Path $PSScriptRoot 'Launcher-UI.ps1')
    $kit=if((Split-Path $PSScriptRoot -Leaf) -eq 'scripts'){Split-Path $PSScriptRoot -Parent}else{Join-Path $PSScriptRoot 'internal'}
    $info=Get-OpenXRInfo -Runtime (Get-UserPrefs $kit).preferredRuntime
    [void](Show-CustomerChoice ('Setup Guide  /  '+$info.runtime) (Get-SetupAdvice $info) @('Close guide') '#00F0FF')
}
