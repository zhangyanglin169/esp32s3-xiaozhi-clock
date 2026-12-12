param([string]$Log = 'D:\Dev\PlatformIO\projects\esp32s3-tft\build_dbg.log', [int]$ReadSec = 22)
$env:PLATFORMIO_CORE_DIR = 'D:\Dev\PlatformIO\core'
$env:Path = 'D:\Dev\Git\cmd;' + $env:Path
Remove-Item -LiteralPath $Log, "$Log.err" -ErrorAction SilentlyContinue
Start-Process -FilePath 'D:\Dev\PlatformIO\core\penv\Scripts\pio.exe' -ArgumentList 'run', '-d', 'D:\Dev\PlatformIO\projects\esp32s3-tft', '-t', 'upload', '--upload-port', 'COM3' -RedirectStandardOutput $Log -RedirectStandardError "$Log.err" -WindowStyle Hidden
$end = (Get-Date).AddSeconds(280)
while ((Get-Date) -lt $end) {
    $last = Get-Content $Log -Tail 1 -ErrorAction SilentlyContinue
    if ($last -match 'SUCCESS|FAILED') { break }
    Start-Sleep -Seconds 4
}
Get-Content $Log -Tail 1
Select-String -Path $Log, "$Log.err" -Pattern 'error:' | Select-Object -First 8 | ForEach-Object { $_.Line.Trim() }
if (-not ((Get-Content $Log -Tail 1) -match 'SUCCESS')) { exit 1 }
Start-Sleep -Seconds 3
# reset board, then capture serial
$sp = New-Object System.IO.Ports.SerialPort 'COM3', 115200, 'None', 8, 'One'
$sp.DtrEnable = $false; $sp.RtsEnable = $false
$sp.Open()
$sp.RtsEnable = $true; Start-Sleep -Milliseconds 250
$sp.RtsEnable = $false; Start-Sleep -Milliseconds 150
$sp.RtsEnable = $true
Start-Sleep -Milliseconds 200
$sp.Close()
Start-Sleep -Milliseconds 300
$sp2 = New-Object System.IO.Ports.SerialPort 'COM3', 115200, 'None', 8, 'One'
$sp2.DtrEnable = $false; $sp2.RtsEnable = $false
$sp2.ReadTimeout = 500
$sp2.Open()
$sb = New-Object System.Text.StringBuilder
$end2 = (Get-Date).AddSeconds($ReadSec)
while ((Get-Date) -lt $end2) {
    try { $null = $sb.Append($sp2.ReadExisting()) } catch {}
    Start-Sleep -Milliseconds 200
}
$sp2.Close()
$txt = $sb.ToString()
Set-Content -LiteralPath 'D:\Dev\PlatformIO\projects\esp32s3-tft\serial_last.log' -Value $txt -Encoding UTF8
$lines = $txt -split "`n"
$lines | Where-Object { $_ -match '^\[|Guru|abort|Backtrace|assert|E \(' } | Select-Object -First 40
"---- dbg count: " + ($lines | Where-Object { $_ -match '\[dbg\]' }).Count
$lines | Where-Object { $_ -match '\[dbg\]' } | Select-Object -Last 8

