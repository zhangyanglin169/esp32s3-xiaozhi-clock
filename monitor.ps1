# ESP32-S3 编译进度监控（Arduino 3.x 迁移）
param(
    [string]$Log  = 'D:\Dev\PlatformIO\projects\esp32s3-tft\build3.log',
    [string]$Core = 'D:\Dev\PlatformIO\core'
)

$ErrorActionPreference = 'SilentlyContinue'
[Console]::OutputEncoding = [System.Text.Encoding]::UTF8
$Host.UI.RawUI.WindowTitle = 'ESP32-S3 编译监控'
Clear-Host

$start   = Get-Date
$lastPct = -1
$lastPctTime = Get-Date
$prevSize = (Get-ChildItem $Core -Recurse -File | Measure-Object Length -Sum).Sum
$prevTime = Get-Date
$spin = 0

function Bar([double]$pct, [int]$w = 34) {
    if ($pct -lt 0) { return ('[' + ('.' * $w) + ']') }
    $fill = [int][math]::Round($pct / 100 * $w)
    if ($fill -gt $w) { $fill = $w }
    if ($fill -lt 0) { $fill = 0 }
    return ('[' + ('#' * $fill) + ('.' * ($w - $fill)) + ']')
}

while ($true) {
    $lines = Get-Content $Log -Tail 60
    $exitLine = $lines | Where-Object { $_ -match '^EXIT=' } | Select-Object -Last 1
    $doneLine = $lines | Where-Object { $_ -match '\[(SUCCESS|FAILED)\]|Took .* seconds|Error' } | Select-Object -Last 1

    # 当前阶段
    $phase = '等待中'
    $detail = ''
    for ($i = $lines.Count - 1; $i -ge 0; $i--) {
        $l = $lines[$i]
        if ($l -match 'Installing (\S+)')          { $phase = '下载工具/平台'; $detail = ($l -replace '.*Installing ','' ) | ForEach-Object { $_.Substring([math]::Max(0,$_.Length-52)) }; break }
        if ($l -match 'has been installed')        { $phase = '已安装完成，准备下一步'; $detail = $l.Trim(); break }
        if ($l -match 'Downloading')               { $phase = '下载中'; $detail = ($l -replace '.*Downloading','').Trim(); break }
        if ($l -match 'Unpacking')                 { $phase = '解压中'; $detail = ($l -replace '.*Unpacking','').Trim(); break }
        if ($l -match 'Compiling (\S+)')           { $phase = '编译源码'; $detail = (Split-Path $Matches[1] -Leaf); break }
        if ($l -match 'Archiving|Linking|Building'){ $phase = '链接/打包'; $detail = $l.Trim(); break }
        if ($l -match 'Processing esp32s3')        { $phase = '初始化工程'; $detail = $l.Trim(); break }
    }

    # 百分比：取当前阶段那一行里最后一个 n%
    $pct = -1
    $ms = [regex]::Matches($detail, '(\d+)%')
    if ($ms.Count -gt 0) { $pct = [double]$ms[$ms.Count - 1].Groups[1].Value }
    if ($pct -ne $lastPct) { $lastPct = $pct; $lastPctTime = Get-Date }

    # 磁盘增速（每 2 秒）
    $size = (Get-ChildItem $Core -Recurse -File | Measure-Object Length -Sum).Sum
    $now = Get-Date
    $dt = ($now - $prevTime).TotalSeconds
    $speed = if ($dt -gt 0) { ($size - $prevSize) / $dt } else { 0 }
    $prevSize = $size; $prevTime = $now

    # 已编译对象数
    $objDir = 'D:\Dev\PlatformIO\projects\esp32s3-tft\.pio\build\esp32s3'
    $objs = (Get-ChildItem $objDir -Recurse -Filter '*.o' | Measure-Object).Count

    # ETA
    $eta = '--'
    if ($pct -gt 3 -and $pct -lt 100) {
        $el = ($now - $lastPctTime).TotalSeconds
        if ($el -gt 2) {
            $sec = $el / ($pct / 100) - $el
            if ($sec -gt 0 -and $sec -lt 86400) { $eta = '{0:N0} 分 {1:N0} 秒' -f [math]::Floor($sec/60), ($sec % 60) }
        }
    }
    $spin++

    $clear = "`r" + (' ' * 110)
    $out  = @()
    $out += ("{0}  {1}  {2}%  ETA {3}  已用 {4:N0}分" -f $phase, (Bar $pct), $(if($pct -ge 0){$pct}else{0}), $eta, ($now - $start).TotalMinutes)
    $out += ("  core 目录 {0:N2} GB   写入 {1:N1} MB/s   已生成 .o 文件 {2}" -f ($size/1GB), ($speed/1MB), $objs)
    if ($detail) { $out += ("  > " + $detail) }

    Write-Host $clear -NoNewline
    Write-Host ($out -join "`n") -NoNewline
    [Console]::Out.Flush()

    if ($exitLine) {
        Write-Host "`n`n==== 结束：$exitLine ===="
        Get-Content $Log -Tail 25
        break
    }
    if ($pct -ge 100 -and $phase -eq '链接/打包') { }
    Start-Sleep -Seconds 2
}
Write-Host "`n按任意键关闭窗口。"
$null = $Host.UI.RawUI.ReadKey('NoEcho,IncludeKeyDown')
