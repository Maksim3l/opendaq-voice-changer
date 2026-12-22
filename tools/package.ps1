# Makes the zip of a release from a finished build. Takes only the voices that are part of the app, never your own.
param([string]$Build = 'build', [string]$Version = '0.1.0')
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot
$build = (Resolve-Path (Join-Path $root $Build)).Path
$bin = Join-Path $build 'bin'
$deps = Join-Path $build '_deps'

# A local copy of the voice module, if the build uses one
$local = Select-String -LiteralPath (Join-Path $build 'CMakeCache.txt') -Pattern '^FETCHCONTENT_SOURCE_DIR_VOICE_FB_MODULE:\w+=(.+)$'
$module = if ($local) { $local.Matches[0].Groups[1].Value } else { Join-Path $deps 'voice_fb_module-src' }

$name = "opendaq-voice-changer-$Version-win64"
$out = Join-Path $root "dist\$name"
if (Test-Path $out) { throw "$out is already there" }
New-Item -ItemType Directory $out, "$out\voices", "$out\licenses" | Out-Null

Copy-Item "$bin\opendaq-gui.exe", "$bin\*.ttf" $out
Copy-Item "$bin\*.dll" $out
Copy-Item -Recurse "$bin\voice_sounds" $out
Copy-Item "$module\download_models.ps1", "$module\download_*_model.cmake" $out
foreach ($file in git -C $root -c core.quotepath=off ls-files voices) { Copy-Item -LiteralPath (Join-Path $root $file) "$out\voices" }

Copy-Item "$root\LICENSE" "$out\licenses\openDAQ Graph GUI.txt"
Copy-Item "$module\LICENSE" "$out\licenses\openDAQ voice module.txt"
$licenses = @{ 'openDAQ' = 'opendaq-src\LICENSE'; 'SDL2' = 'sdl2-src\LICENSE.txt'; 'Dear ImGui' = 'imgui-src\LICENSE.txt'; 'ImPlot' = 'implot-src\LICENSE'
    'ImSearch' = 'imsearch-src\LICENSE'; 'ImGuiNotify' = 'imgui_notify-src\LICENSE'; 'IconFontCppHeaders' = 'iconfontcppheaders-src\licence.txt'
    'ONNX Runtime' = 'onnxruntime-src\LICENSE'; 'ONNX Runtime third party' = 'onnxruntime-src\ThirdPartyNotices.txt' }
foreach ($entry in $licenses.GetEnumerator()) { Copy-Item (Join-Path $deps $entry.Value) "$out\licenses\$($entry.Key).txt" }

Set-Content "$out\Start voice changer.cmd" "@echo off`r`ncd /d `"%~dp0`"`r`nstart `"`" opendaq-gui.exe -c voice"
Set-Content "$out\Download AI voices.cmd" "@echo off`r`npowershell -NoProfile -ExecutionPolicy Bypass -File `"%~dp0download_models.ps1`"`r`npause"

& "$env:SystemRoot\System32\tar.exe" -a -c -f "$out.zip" -C (Join-Path $root 'dist') $name
if ($LASTEXITCODE -ne 0) { throw "The zip was not made" }
Get-Item "$out.zip"
