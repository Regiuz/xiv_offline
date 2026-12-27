# Loaded by session.ps1 while it holds the same exclusive lock as Play.
$navRoot = "$bin\navi"
$navReceipt = "$save\navigation.tsv"
$navExtensions = 'nav','ground','navmesh_cache'

# Cache a successful --verify, not just a count of folders. Checking the metadata
# avoids loading every map and sampling all its polygons on every login.
function Get-MapStamp([string]$map, [string]$directory = $navRoot) {
    if($map -notmatch '^[A-Za-z0-9_]+$'){throw 'Invalid navigation map name.'}
    $fields = @($map)
    foreach($ext in $navExtensions){
        $file = [IO.FileInfo]::new("$directory\$map\$map.$ext")
        if(!$file.Exists -or !$file.Length){throw "Missing $map.$ext"}
        $fields += $file.Length, $file.LastWriteTimeUtc.ToFileTimeUtc()
    }
    $fields -join "`t"
}
function Test-NavigationReady {
    if(![IO.File]::Exists($navReceipt)){return $false}
    try {
        $lines = [IO.File]::ReadAllLines($navReceipt)
        if($lines.Length -lt 3 -or $lines[0] -cne $settings.client -or [int]$lines[1] -ne $lines.Length-2){return $false}
        $seen = @{}
        foreach($row in $lines[2..($lines.Length-1)]){
            $map = $row.Split("`t")[0]
            if($seen.ContainsKey($map) -or $row -cne (Get-MapStamp $map)){return $false}
            $seen[$map] = $true
        }
        return $true
    } catch {return $false}
}

function Invoke-NavExport($directory, $action) {
    $opts = @{FilePath="$bin\tools\nav_export.exe";WorkingDirectory=$directory;WindowStyle='Hidden'
              ArgumentList="`"$game\sqpack`" 4 $action";Wait=$true;PassThru=$true
              RedirectStandardOutput="$save\navigation.out";RedirectStandardError="$save\navigation.err"}
    $process = Start-Process @opts
    try {
        # --verify exits 1 for a partial set. Only accept that with a complete summary below.
        if($process.ExitCode -ne 0 -and !($action -eq '--verify' -and $process.ExitCode -eq 1)){
            throw "Navigation $action failed ($($process.ExitCode)). See local/navigation.out and .err."
        }
        $process.ExitCode
    } finally { $process.Dispose() }
}
function Get-VerifiedMaps($total) {
    $result = Invoke-NavExport $bin '--verify'
    $valid = @{}
    $summary = $false
    foreach($line in [IO.File]::ReadLines("$save\navigation.out")){
        if($line -match '^([A-Za-z0-9_]+)\t[1-9]\d*\t[1-9]\d*$'){$valid[$Matches[1]] = $true}
        if($line -match "^Verified (\d+) of $total maps for "){$summary = [int]$Matches[1] -eq $valid.Count}
    }
    if(!$summary -or (($result -eq 0) -ne ($valid.Count -eq $total))){throw 'Navigation verification failed. See local/navigation.out and .err.'}
    return $valid
}
function Build-Navigation {
    # The session lock excludes Play. Also guard a world left running after its
    # worker exited. The exporter only reads the client, even if another game uses it.
    $worldPaths = @([IO.Path]::GetFullPath("$bin\server.exe"))
    if([IO.File]::Exists("$root\build.cmd")){
        # Both development outputs share this checkout's navigation receipt.
        $worldPaths += "$root\server\Sapphire\bin\server.exe", "$root\build\release-server\bin\server.exe"
    }
    foreach($process in Get-Process -Name server -ErrorAction SilentlyContinue){
        $path = $process.Path
        if(!$path){
            if($process.HasExited){continue}
            throw "Cannot identify server.exe (PID $($process.Id)). Check its location in Task Manager before retrying."
        }
        if([IO.Path]::GetFullPath($path) -in $worldPaths){
            throw "This installation's server is running (PID $($process.Id)). Close its session and retry Build navigation."
        }
    }
    if(![IO.File]::Exists("$bin\tools\nav_export.exe")){throw 'Missing nav_export.exe. Run build.cmd with the launcher closed.'}
    Status 'Reading client maps' 1
    [IO.Directory]::CreateDirectory($navRoot) | Out-Null
    $null = Invoke-NavExport $bin '--list'
    # The exporter takes a territory name, not a map code. Several territories
    # can share a level and some maps have no territory of the same name.
    $zones = @{}
    foreach($line in [IO.File]::ReadLines("$save\navigation.out")){
        if(!$line.EndsWith("`tavailable")){continue}
        if($line -notmatch '^\d+\t([A-Za-z0-9_]+)\t[^\t]+/level/([A-Za-z0-9_]+)\tavailable$'){throw 'Unexpected client map list.'}
        $zone,$map = $Matches[1],$Matches[2]
        if(!$zones.ContainsKey($map) -or $zone -eq $map){$zones[$map]=$zone}
    }
    if(!$zones.Count){throw 'No available maps found in the selected client.'}
    $maps = @($zones.Keys | Sort-Object)
    $total = $maps.Count
    [IO.File]::Delete($navReceipt)
    Status "Checking $total maps" 2
    $valid = Get-VerifiedMaps $total
    # Keep old navigation receipts playable. Upgrade sight data on an explicit build.
    $pending = @($maps | Where-Object {!$valid.ContainsKey($_) -or ![IO.File]::Exists("$navRoot\$_\$_.visibility")})
    if($pending.Count){
        # Bound temporary disk usage to one OBJ. Keep completed maps across retries.
        $work = "$root\build\navigation-$(Get-Secret)"
        [IO.Directory]::CreateDirectory($work) | Out-Null
        try {
            $done = $total - $pending.Count
            foreach($map in $pending){
                Status "Building $map ($($done+1)/$total)" (3 + [int](92*$done/$total))
                $extensions = @('visibility')
                if($valid.ContainsKey($map)){
                    $null = Invoke-NavExport $work "--visibility $($zones[$map])"
                } else {
                    $null = Invoke-NavExport $work $zones[$map]
                    $null = Get-MapStamp $map "$work\navi"
                    $extensions += $navExtensions
                }
                if(![IO.FileInfo]::new("$work\navi\$map\$map.visibility").Length){throw "Missing $map.visibility"}
                [IO.Directory]::CreateDirectory("$navRoot\$map") | Out-Null
                foreach($ext in $extensions){
                    $source = "$work\navi\$map\$map.$ext"
                    $dest = "$navRoot\$map\$map.$ext"
                    if([IO.File]::Exists($dest)){[IO.File]::Replace($source,$dest,[System.Management.Automation.Language.NullString]::Value)}
                    else{[IO.File]::Move($source,$dest)}
                }
                [IO.File]::Delete("$work\navi\$map\$map.obj")
                $done++
            }
        } finally { Remove-Item -LiteralPath $work -Recurse -Force }
        Status "Verifying $total maps" 96
        $valid = Get-VerifiedMaps $total
    }
    $receipt = @($settings.client,$total)
    foreach($map in $maps){
        if(!$valid.ContainsKey($map)){throw "Map $map failed verification. See local/navigation.err and retry."}
        $receipt += Get-MapStamp $map
    }
    Write-Text "$navReceipt.new" ($receipt -join "`n")
    [IO.File]::Move("$navReceipt.new",$navReceipt)
    Status "Navigation ready: $total maps verified." 100
}
