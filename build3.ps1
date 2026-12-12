$ErrorActionPreference = 'Continue'
$env:PLATFORMIO_CORE_DIR = 'D:\Dev\PlatformIO\core'
$env:HTTP_PROXY  = 'http://127.0.0.1:7897'
$env:HTTPS_PROXY = 'http://127.0.0.1:7897'
$env:Path = "$env:Path;D:\Dev\Git\cmd"

$proj = 'D:\Dev\PlatformIO\projects\esp32s3-tft'
$log  = "$proj\build3.log"

"==== $(Get-Date -Format 'HH:mm:ss') build start ====" | Out-File $log -Encoding utf8
& 'D:\Dev\PlatformIO\core\penv\Scripts\pio.exe' run -d $proj *>> $log
"EXIT=$LASTEXITCODE" | Add-Content $log
