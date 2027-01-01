$Host.UI.RawUI.WindowTitle = 'XIVHW Offline | Sapphire world console'
$log = Join-Path $PSScriptRoot '..\local\server.out'
Write-Host 'Sapphire world log   /   Close this window to stop watching.' -ForegroundColor Cyan
if (!(Test-Path -LiteralPath $log)) {
    Write-Host 'Waiting for Sapphire to start...'
    while (!(Test-Path -LiteralPath $log)) { Start-Sleep -Seconds 1 }
}
Get-Content -LiteralPath $log -Encoding UTF8 -Tail 60 -Wait
