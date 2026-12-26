param(
    [Parameter(Mandatory=$true)][string]$Out,
    [string]$DepsCache = $env:FCVVR_DEPS_CACHE
)
$ErrorActionPreference = 'Stop'
# A prepared fixture is self-contained. Avoid opening external repositories on reruns.
$files = 'imconfig.h','imgui.h','imgui_internal.h','imstb_rectpack.h','imstb_textedit.h','imstb_truetype.h','imgui.cpp','imgui_draw.cpp','imgui_tables.cpp','imgui_widgets.cpp'
if (-not ($files | Where-Object { -not (Test-Path -LiteralPath (Join-Path $Out $_) -PathType Leaf) })) { return }
# Only read the vendored ImGui core from the v681 source archive.
Add-Type -AssemblyName System.IO.Compression.FileSystem
if (-not $DepsCache) { throw 'Set FCVVR_DEPS_CACHE or pass -DepsCache with the folder containing OFXR-v681-source.zip.' }
$source = (Get-Item -LiteralPath (Join-Path $DepsCache 'OFXR-v681-source.zip')).FullName
$archive = [IO.Compression.ZipFile]::OpenRead($source)
try {
    [void][IO.Directory]::CreateDirectory($Out)
    foreach ($file in $files) {
        $entry = @($archive.Entries | Where-Object { $_.FullName -like "*/src/ui/vendor/imgui/$file" })
        if ($entry.Count -ne 1) { throw "Missing or ambiguous ImGui entry $file" }
        [IO.Compression.ZipFileExtensions]::ExtractToFile($entry[0],(Join-Path $Out $file),$true)
    }
} finally { $archive.Dispose() }
