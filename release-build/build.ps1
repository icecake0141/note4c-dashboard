[CmdletBinding()]
param([switch]$AssetsOnly,[switch]$Weather,[switch]$FastMenu,[switch]$Sound,[string]$CodecDir)
$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot
$tools=Join-Path $root 'tools'
$python=(Get-Command python -CommandType Application | Select-Object -First 1).Source
if (!$AssetsOnly -and !$env:IDF_PATH) { throw 'Start an ESP-IDF PowerShell session first.' }
$run=[guid]::NewGuid().ToString('N').Substring(0,12)
$out=Join-Path $PSScriptRoot "out/$run"
# ESP-IDF needs a short build path on Windows. No build cache is imported.
$project=if($AssetsOnly){$out}else{Join-Path $env:TEMP "n4c-$run"}
$main=Join-Path $project 'main'
$frames=Join-Path $project 'frames'
function Invoke-ReleasePython([string[]]$Arguments) {
    & $python -I -B -X utf8 @Arguments
    if($LASTEXITCODE){ throw "Build step failed: $([IO.Path]::GetFileName($Arguments[0]))" }
}
if (Test-Path -LiteralPath $project){throw 'Expected a fresh build folder'}
New-Item -ItemType Directory -Path $project | Out-Null
New-Item -ItemType Directory -Path $main,$frames | Out-Null
foreach($file in 'CMakeLists.txt','note4c.csv','battery.h','controller.c','controller.h',
        'datetime_ui.c','datetime_ui.h','schedule.h','terminal.c','terminal.h','vocabulary.c','vocabulary.h'){
    Copy-Item -LiteralPath "$root/firmware/$file" -Destination $project
}
foreach($file in 'device.c','panel.c','panel.h','placement.h','battery.c','online.h','feeds.h','cues.h','live.h','water.h'){
    Copy-Item -LiteralPath "$root/firmware/main/$file" -Destination $main
}
Copy-Item -LiteralPath "$PSScriptRoot/offline.c","$PSScriptRoot/CMakeLists.txt" -Destination $main
if(Select-String -LiteralPath "$main/live.h" -SimpleMatch '"room_settings.h"' -Quiet){
    Copy-Item -LiteralPath "$root/firmware/main/room_settings.h" -Destination $main
}
$mode='offline'
if($FastMenu){
    Copy-Item -LiteralPath "$root/fast-test/main/lut.h" -Destination "$main/menu_lut.h"
    Copy-Item -LiteralPath "$root/fast-test/LICENSE-waveform.txt" -Destination $project
}
if($Sound){
    Copy-Item -LiteralPath "$PSScriptRoot/tones.c" -Destination $main
    if($CodecDir){
        if(!(Select-String -LiteralPath "$CodecDir/idf_component.yml" -Pattern '^version: 1\.5\.11$' -Quiet)){throw 'Expected esp_codec_dev 1.5.11'}
        New-Item -ItemType Directory -Path "$project/components" | Out-Null
        Copy-Item -LiteralPath $CodecDir -Destination "$project/components/esp_codec_dev" -Recurse
    }else{
        Set-Content "$main/idf_component.yml" -Encoding ascii -Value "dependencies:`n  espressif/esp_codec_dev: '1.5.11'"
    }
}
if($Weather){
    $mode='weather'
    foreach($file in 'weather.c','weather.h','weather_view.c','profile.h'){
        Copy-Item -LiteralPath "$PSScriptRoot/$file" -Destination $main
    }
    Copy-Item -LiteralPath "$root/firmware/main/feeds.c" -Destination $main
    $line=Get-Content "$main/weather_view.c" -Encoding utf8 | Where-Object { $_ -like '#define LETTERS *' }
    if($line -notmatch '^#define LETTERS "([^"]+)"$'){throw 'Missing weather glyphs'}
    & "$tools/glyphs.ps1" -Output "$main/weather_glyphs.h" -Characters $Matches[1]
}
Copy-Item -LiteralPath "$root/firmware/board.defaults" -Destination "$project/sdkconfig.defaults"
Add-Content "$project/sdkconfig.defaults" -Encoding ascii -Value @(
    '', 'CONFIG_COMPILER_HIDE_PATHS_MACROS=y', 'CONFIG_APP_EXCLUDE_PROJECT_VER_VAR=y',
    'CONFIG_APP_COMPILE_TIME_DATE=n')
& "$PSScriptRoot/frames.ps1" -Dir $frames
Copy-Item -LiteralPath "$frames/menu.bin" -Destination $main
& "$tools/glyphs.ps1" -Output "$project/glyphs.h"
& "$tools/word-font.ps1" -Source "$PSScriptRoot/sample.txt" -Output "$project/word-font.txt"
Invoke-ReleasePython @("$tools/words.py","$PSScriptRoot/sample.txt","$project/word-font.txt","$project/word_data.h")
Invoke-ReleasePython @("$tools/catalog.py",'--isolated',$main,$frames)
Invoke-ReleasePython @("$PSScriptRoot/verify.py",$project,"--mode=$mode")
if($AssetsOnly){Write-Output "Assets: $out"; return}
$previousManager=$env:IDF_COMPONENT_MANAGER
Push-Location $project
try {
    $env:IDF_COMPONENT_MANAGER=if($Sound -and !$CodecDir){'1'}else{'0'}
    & $python "$env:IDF_PATH/tools/idf.py" -DIDF_TARGET=esp32s3 build *> build.log
    if($LASTEXITCODE){
        Get-Content build.log -Tail 20
        throw "ESP-IDF build failed. See $project/build.log"
    }
    $bin="$project/build/note4c_terminal.bin"
    Invoke-ReleasePython @("$PSScriptRoot/verify.py",$project,$bin,"--mode=$mode")
    New-Item -ItemType Directory -Path $out | Out-Null
    if($FastMenu){Copy-Item -LiteralPath "$project/LICENSE-waveform.txt" -Destination $out}
    Copy-Item -LiteralPath "$project/preview.png" -Destination $out
    Copy-Item -LiteralPath $bin -Destination "$out/note4c-$mode.bin"
    Get-FileHash "$out/note4c-$mode.bin" | Format-List
} finally {
    $env:IDF_COMPONENT_MANAGER=$previousManager
    Pop-Location
}
