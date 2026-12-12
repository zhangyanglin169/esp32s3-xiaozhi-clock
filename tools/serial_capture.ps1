param(
    [string]$Port = 'COM3',
    [int]$Seconds = 360,
    [string]$Out = 'D:\Dev\PlatformIO\projects\esp32s3-tft\tools\voice_debug.log'
)
$sp = New-Object System.IO.Ports.SerialPort $Port,115200,'None',8,'One'
$sp.Encoding = [System.Text.Encoding]::UTF8
$sp.DtrEnable = $true
$sp.RtsEnable = $true
$sp.Open()
Start-Sleep -Milliseconds 300
$sp.DtrEnable = $false
$sp.RtsEnable = $false
$sw = New-Object System.IO.StreamWriter($Out, $false, (New-Object System.Text.UTF8Encoding($false)))
$sw.AutoFlush = $true
$end = (Get-Date).AddSeconds($Seconds)
while ((Get-Date) -lt $end) {
    if ($sp.BytesToRead -gt 0) { $sw.Write($sp.ReadExisting()) }
    Start-Sleep -Milliseconds 40
}
$sp.Close()
$sw.Write("`r`n[capture] done")
$sw.Close()