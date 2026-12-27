param(
    [Parameter(Mandatory)][string]$Root,
    [switch]$Restore,
    [version]$Incoming
)
$ErrorActionPreference='Stop'
$Root=[IO.Path]::GetFullPath($Root).TrimEnd('\')
$store="$Root\backups"
$mutex=$null
$lock=$null

function Copy-Save($from,$to){
    [IO.Directory]::CreateDirectory($to) | Out-Null
    if([IO.Directory]::Exists($from)){
        & "$env:SystemRoot\System32\robocopy.exe" $from $to /E /XJ /R:1 /W:1 /XF lock /NFL /NDL /NJH /NJS | Out-Null
        if($LASTEXITCODE -ge 8){throw 'Could not copy the save. Check free space and close the game.'}
    }
}
function Copy-Program($from,$to){
    foreach($path in [IO.File]::ReadAllLines("$from\package.txt")){
        if(!$path -or $path.Contains('..') -or $path -match '[:\\]' -or
           $path -notmatch '^(XIV_OFFLINE\.exe|VERSION|Restore\.cmd|package\.txt|navigation\.version|(?:msvcp140\w*|vcruntime140\w*|concrt140)\.dll|(?:launcher|licenses|runtime/mariadb|server/Sapphire/bin)/[^:]+)$' -or
           $path -match '/navi/'){throw "Invalid package path $path"}
        $destination=Join-Path $to $path
        [IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($destination)) | Out-Null
        [IO.File]::Copy((Join-Path $from $path),$destination,$true)
    }
}
function Get-Snapshots {
    if([IO.Directory]::Exists($store)){
        Get-ChildItem -LiteralPath $store -Directory | Where-Object {
            $_.Name -match '^\d{8}-\d{6}-\d{7}$' -and !($_.Attributes -band [IO.FileAttributes]::ReparsePoint) -and
            [IO.File]::Exists("$($_.FullName)\complete")
        } | Sort-Object Name -Descending
    }
}
try {
    if($Restore){
        $created=$false
        $mutex=[Threading.Mutex]::new($true,'Local\XIV_Offline_Maintenance',[ref]$created)
        if(!$created){throw 'Another install or restore is running.'}
        $previous=Get-Snapshots | Select-Object -First 1
        if(!$previous){throw 'No completed upgrade backup available.'}
    }
    foreach($process in (Get-Process -Name XIV_OFFLINE,mariadbd,server,api,lobby,nav_export -ErrorAction SilentlyContinue)){
        if($process.Path -and $process.Path.StartsWith("$Root\",[StringComparison]::OrdinalIgnoreCase)){
            throw 'Close this installation and its services before installing or restoring.'
        }
    }
    if(![IO.File]::Exists("$Root\package.txt")){
        if($Restore -or ([IO.Directory]::Exists($Root) -and (Get-ChildItem -LiteralPath $Root -Force | Select-Object -First 1))){
            throw 'Choose a clean folder or an existing packaged installation.'
        }
        return
    }
    $installed=[version]([IO.File]::ReadAllText("$Root\VERSION").Trim())
    if(!$Restore -and $Incoming -lt $installed){throw 'Use Restore.cmd to go back to an earlier release.'}
    [IO.Directory]::CreateDirectory("$Root\local") | Out-Null
    $lock=[IO.File]::Open("$Root\local\lock",'OpenOrCreate','ReadWrite','None')
    $stamp=Get-Date -Format 'yyyyMMdd-HHmmss-fffffff'
    $snapshot="$store\$stamp"
    Copy-Program $Root $snapshot
    Copy-Save "$Root\local" "$snapshot\local"
    [IO.File]::WriteAllText("$snapshot\complete",$installed.ToString())
    if($Restore){
        $source=$previous.FullName
        # Prepare a complete replacement before moving the current save aside.
        Copy-Save "$source\local" "$snapshot\restoring"
        Copy-Program $source $Root
        $lock.Dispose()
        [IO.Directory]::Move("$Root\local","$snapshot\original")
        try { [IO.Directory]::Move("$snapshot\restoring","$Root\local") }
        catch { [IO.Directory]::Move("$snapshot\original","$Root\local"); throw }
        # The navigation cache lives outside the restored save.
        [IO.File]::Delete("$Root\local\navigation.tsv")
    }
    foreach($old in (Get-Snapshots | Select-Object -Skip 3)){
        if($old.Parent.FullName -eq $store -and $old.FullName.StartsWith("$store\")){
            Remove-Item -LiteralPath $old.FullName -Recurse -Force
        }
    }
} finally {
    if($lock){$lock.Dispose()}
    if($mutex){$mutex.Dispose()}
}
