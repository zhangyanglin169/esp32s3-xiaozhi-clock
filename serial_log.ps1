$sp = New-Object System.IO.Ports.SerialPort 'COM3',115200,'None',8,'One'
$sp.DtrEnable = $false; $sp.RtsEnable = $false
$sp.ReadTimeout = 500
$sp.Open()
$end = (Get-Date).AddMinutes(90)
try {
  while ((Get-Date) -lt $end) {
    $s = $sp.ReadExisting()
    if ($s) { Add-Content -LiteralPath 'D:\Dev\PlatformIO\projects\esp32s3-tft\serial_scan.log' -Value $s -NoNewline }
    Start-Sleep -Milliseconds 150
  }
} finally { $sp.Close() }

