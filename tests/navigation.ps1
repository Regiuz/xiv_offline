# No game or database required. Substitute only the exporter and the process check.
$ErrorActionPreference = 'Stop'
$root = Join-Path ([IO.Path]::GetTempPath()) ("xiv-nav-" + [guid]::NewGuid())
$save = "$root\local"
$bin = "$root\server\Sapphire\bin"
$settings = @{client='E:\Example Client'}
$exports = [Collections.Generic.List[string]]::new()
$broken = $true
function Status($message,$percent) {}
function Get-Secret { [guid]::NewGuid().ToString('N') }
$localWorld = $false
function Get-Process($Name) {
    if($Name -contains 'ffxiv_dx11'){return @{Path='E:\Example Client\game\ffxiv_dx11.exe';Id=99}}
    if($Name -contains 'server'){
        @{Path='C:\Other\server.exe';Id=100}
        if($localWorld){@{Path="$bin\tools\..\SERVER.exe";Id=101}}
        if($releaseWorld){@{Path="$root\build\release-server\bin\server.exe";Id=103}}
        if($unknownWorld){@{Path=$null;Id=102;HasExited=$false}}
    }
}
function Write-Text($path,$value) { [IO.File]::WriteAllText($path,$value) }
. "$PSScriptRoot\..\launcher\navigation.ps1"
function Invoke-NavExport($directory,$action) {
    $log = "$save\navigation.out"
    if($action -eq '--list'){
        Write-Text $log ( @("1`tf1f1`tex/level/f1f1`tavailable", "2`talias`tex/level/f1f1`tavailable",
                            "3`tother_1`tex/level/z2`tavailable", "4`tskip`tex/level/skip`tmissing") -join "`n" )
        return 0
    }
    if($action -eq '--verify'){
        $rows = @(foreach($map in 'f1f1','z2'){
            if($broken -and $map -eq 'z2'){continue}
            try { $null = Get-MapStamp $map; "$map`t100`t99" } catch {}
        })
        Write-Text $log (($rows + "Verified $($rows.Count) of 2 maps for 3 available territories.") -join "`n")
        return [int]($rows.Count -ne 2)
    }
    $exports.Add($action)
    $zone = $action -replace '^--visibility ', ''
    $map = if($zone -eq 'other_1'){'z2'}else{$zone}
    $dir = "$directory\navi\$map"
    [IO.Directory]::CreateDirectory($dir) | Out-Null
    $exts = @('visibility','obj')
    if($action -eq $zone){$exts += 'nav','ground','navmesh_cache'}
    foreach($ext in $exts){Write-Text "$dir\$map.$ext" 'test'}
    return 0
}
try {
    [IO.Directory]::CreateDirectory($save) | Out-Null
    [IO.Directory]::CreateDirectory("$bin\tools") | Out-Null
    Write-Text "$bin\tools\nav_export.exe" 'stub'
    if(Test-NavigationReady){throw 'Empty setup passed'}
    try {Build-Navigation; throw 'Failed verification was accepted'}
    catch {if($_.Exception.Message -notlike 'Map z2 failed verification*'){throw}}
    if((Test-NavigationReady) -or ($exports -join ',') -ne 'f1f1,other_1'){throw 'Incorrect coverage or verification'}
    Remove-Item "$navRoot\z2\z2.ground"
    $broken = $false
    Build-Navigation
    Build-Navigation
    if(!(Test-NavigationReady) -or ($exports -join ',') -ne 'f1f1,other_1,other_1'){throw 'Did not reuse verified maps'}
    $localWorld = $true
    try {Build-Navigation; throw 'Active local world accepted'}
    catch {if($_.Exception.Message -notlike '*server is running (PID 101)*'){throw}}
    if(!(Test-NavigationReady)){throw 'Busy server invalidated the receipt'}
    $localWorld = $false
    Write-Text "$root\build.cmd" 'stub'
    $releaseWorld = $true
    try {Build-Navigation; throw 'Active release world accepted'}
    catch {if($_.Exception.Message -notlike '*server is running (PID 103)*'){throw}}
    if(!(Test-NavigationReady)){throw 'Build switch invalidated the shared receipt'}
    $releaseWorld = $false
    $unknownWorld = $true
    try {Build-Navigation; throw 'Unknown server accepted'}
    catch {if($_.Exception.Message -notlike '*Cannot identify server.exe (PID 102)*'){throw}}
    $unknownWorld = $false
    $stamp = Get-MapStamp 'z2'
    Remove-Item -LiteralPath "$navRoot\z2\z2.visibility"
    if(!(Test-NavigationReady)){throw 'Legacy navigation receipt was invalidated'}
    Build-Navigation
    if($exports[-1] -ne '--visibility other_1' -or (Get-MapStamp 'z2') -ne $stamp -or
       ![IO.File]::Exists("$navRoot\z2\z2.visibility")){throw 'Visibility-only upgrade failed'}
    $settings.client = 'C:\Other'
    if(Test-NavigationReady){throw 'Client change passed'}
    $settings.client = 'E:\Example Client'
    Write-Text "$navRoot\z2\z2.nav" 'changed'
    if(Test-NavigationReady){throw 'Modified map passed'}
    Remove-Item "$navRoot\f1f1\f1f1.ground"
    if(Test-NavigationReady){throw 'Missing file passed'}
    if(Get-ChildItem "$root\build" -Force){throw 'Leftover working files'}
    Write-Output 'Navigation tests passed.'
} finally { Remove-Item -LiteralPath $root -Recurse -Force }
