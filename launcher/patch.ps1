# Windows PowerShell 5.1. Loaded by the session worker under the launcher lock.
$release = Get-Content -LiteralPath "$PSScriptRoot\patches.json" -Raw | ConvertFrom-Json
$patchLauncher = Join-Path (Split-Path $PSScriptRoot) 'XIV_OFFLINE.exe'
. "$PSScriptRoot\download.ps1"

function Assert-PatchActive {
    if($patchSignal -and $patchSignal.WaitOne(0)){throw 'Update cancelled. Original game preserved.'}
}
function Read-ClientMarker($Path) {
    $v = [IO.File]::ReadAllText($Path).Trim()
    # Ordinal comparison requires fixed-width ASCII fields and a valid date.
    $date = [datetime]::MinValue
    if($v -cnotmatch '^[0-9]{4}\.[0-9]{2}\.[0-9]{2}\.[0-9]{4}\.[0-9]{4}$' -or
        ![datetime]::TryParseExact($v.Substring(0,10),'yyyy.MM.dd',[cultureinfo]::InvariantCulture,'None',[ref]$date)){
        throw "Invalid version in $Path"
    }
    $v
}
function Test-ClientListed($Repository,$Version) {
    if($Repository -eq 'game'){return ($Version -eq $release.base -or $Version -in $release.game.version)}
    $Version -in $release.ex1.version
}
function Test-PatchFiles($Directory,$Files) {
    foreach($entry in $Files.psobject.Properties){
        $path = Join-Path $Directory $entry.Name
        if(![IO.File]::Exists($path) -or (Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash -ne $entry.Value){return $false}
    }
    return $true
}
function Get-ClientPlan($Directory) {
    if(![IO.Directory]::Exists("$Directory\sqpack\ffxiv") -or ![IO.File]::Exists("$Directory\ffxivgame.ver")){
        throw 'Select the client folder containing game, ffxivgame.ver and sqpack.'
    }
    $base = Read-ClientMarker "$Directory\ffxivgame.ver"
    $ex = ''
    if([IO.File]::Exists("$Directory\sqpack\ex1\ex1.ver")){
        $ex = Read-ClientMarker "$Directory\sqpack\ex1\ex1.ver"
    }elseif([IO.Directory]::Exists("$Directory\sqpack\ex1") -and [IO.Directory]::GetFileSystemEntries("$Directory\sqpack\ex1").Length){
        throw 'EX1 data has no version. Restore its marker before updating.'
    }
    $gameTarget = $release.game[-1].version
    $exTarget = $release.ex1[-1].version
    # The supplied June client carries a different marker for the first of two parts.
    $from = if($base -eq '2014.06.25.0000.0001'){'2014.06.25.0000.0000'}else{$base}
    # Calendar markers between the base and the target are accepted as intermediate builds.
    if([string]::CompareOrdinal($from,$release.base) -lt 0 -or
        [string]::CompareOrdinal($from,$gameTarget) -gt 0){
        throw "Unsupported game version $base. Supported range is $($release.base) to $gameTarget."
    }
    if($ex -and ([string]::CompareOrdinal($ex,$release.ex1[0].version) -lt 0 -or
        [string]::CompareOrdinal($ex,$exTarget) -gt 0)){
        throw "Unsupported EX1 version $ex."
    }
    # The reference 3.3 installation retained the July 2015 marker.
    if($ex -eq '2015.07.03.0000.0002'){
        $indexes = @{}
        foreach($step in $release.ex1){
            foreach($file in $step.files.psobject.Properties){
                if($file.Name -like '*.index*'){$indexes[$file.Name]=$file.Value}
            }
        }
        if($indexes.Count -and (Test-PatchFiles $Directory ([pscustomobject]$indexes))){$ex = $exTarget}
    }
    $steps = @(
        foreach($repo in 'game','ex1'){
            $current = if($repo -eq 'game'){$from}else{$ex}
            foreach($step in $release.$repo){
                if([string]::CompareOrdinal($step.version,$current) -gt 0){
                    [pscustomobject]@{repository=$repo;filename="D$($step.version).patch";bytes=$step.bytes
                        sha256=$step.sha256;version=$step.version;files=$step.files}
                }
            }
        }
    )
    # A marker absent from the manifest is an intermediate build with unverified files.
    $intermediate = !(Test-ClientListed 'game' $from) -or ($ex -and !(Test-ClientListed 'ex1' $ex))
    [pscustomobject]@{Game=$base;From=$from;Ex=$ex;GameTarget=$gameTarget;ExTarget=$exTarget;Steps=$steps;Intermediate=[bool]$intermediate}
}

function Assert-ClientBaseline($Directory,$Plan) {
    foreach($repo in 'game','ex1'){
        $current = if($repo -eq 'game'){$Plan.From}else{$Plan.Ex}
        if(!$current){continue}
        # An intermediate marker names no manifest state, so files replaced by a later step
        # of the same repository have no known hash and are left out of the baseline.
        $listed = Test-ClientListed $repo $current
        $expected = @{}
        if($repo -eq 'game'){
            foreach($file in $release.initial.psobject.Properties){$expected[$file.Name]=$file.Value}
        }
        foreach($step in $release.$repo){
            if([string]::CompareOrdinal($step.version,$current) -gt 0){
                if($listed){break}
                foreach($file in $step.files.psobject.Properties){$expected.Remove($file.Name)}
                continue
            }
            foreach($file in $step.files.psobject.Properties){$expected[$file.Name]=$file.Value}
        }
        if(!(Test-PatchFiles $Directory ([pscustomobject]$expected))){
            throw "Files do not match $repo $current. Check the original installation."
        }
    }
}

function Assert-ClientIdle($Directory) {
    foreach($p in Get-Process -Name ffxiv,ffxiv_dx11 -ErrorAction SilentlyContinue){
        if(!$p.Path -or $p.Path.StartsWith("$Directory\",[StringComparison]::OrdinalIgnoreCase)){
            throw 'Close this game client before updating.'
        }
    }
    if($settings.clientexe){
        $name = [WildcardPattern]::Escape([IO.Path]::GetFileNameWithoutExtension($settings.clientexe))
        if(Get-Process -Name $name -ErrorAction SilentlyContinue | Where-Object Path -eq $settings.clientexe){
            throw 'Close the custom game client before updating.'
        }
    }
}
function Get-ClientFiles($Directory) {
    foreach($item in Get-ChildItem -LiteralPath $Directory -Force){
        if($item.Attributes -band [IO.FileAttributes]::ReparsePoint){throw 'Cannot stage a linked file or directory.'}
        $item
        if($item.PSIsContainer){Get-ClientFiles $item.FullName}
    }
}
function Install-ClientPatch($Stage,$Path,$Row,$Label) {
    Status "Installing $Label" 0
    $proc = [Diagnostics.Process]::new()
    $proc.StartInfo.FileName = $patchLauncher
    $proc.StartInfo.Arguments = '--apply-zipatch "{0}" "{1}"' -f $Stage,$Path
    $proc.StartInfo.UseShellExecute = $false
    $proc.StartInfo.CreateNoWindow = $true
    $proc.StartInfo.RedirectStandardOutput = $true
    try {
        if(!$proc.Start()){throw 'Could not start the native patch worker.'}
        $failure = 'Installer stopped'
        $clock = [Diagnostics.Stopwatch]::StartNew()
        while($null -ne ($line = $proc.StandardOutput.ReadLine())){
            if($line -match '^\d{1,3}$'){
                if($clock.ElapsedMilliseconds -ge 400 -or $line -eq '100'){
                    Status "Installing $Label" ([int]$line)
                    $clock.Restart()
                }
            }else{$failure = $line}
        }
        $proc.WaitForExit()
        if($proc.ExitCode -ne 0){throw "$failure ($Label)"}
    } finally { $proc.Dispose() }
    Status "Verifying $Label" 100
    if(!(Test-PatchFiles $Stage $Row.files)){throw "Installation check failed on $Label"}
    $marker = if($Row.repository -eq 'game'){"$Stage\ffxivgame.ver"}else{"$Stage\sqpack\ex1\ex1.ver"}
    $temp = "$marker.$([guid]::NewGuid().ToString('N'))"
    [IO.File]::WriteAllText($temp,$Row.version,[Text.Encoding]::ASCII)
    if([IO.File]::Exists($marker)){[IO.File]::Replace($temp,$marker,[System.Management.Automation.Language.NullString]::Value)}else{[IO.File]::Move($temp,$marker)}
    if((Read-ClientMarker $marker) -ne $Row.version){throw "Version check failed on $Label"}
    [IO.File]::Delete($Path)
    Status "Installed $Label" 100
}

function Confirm-ClientUpdate($Message) {
    Add-Type -AssemblyName PresentationFramework
    [Windows.MessageBox]::Show($Message,'XIVHW Offline - Client update','YesNo','Question','No') -eq 'Yes'
}
function Test-ClientLocation($Directory) {
    if($Directory -notmatch '^[A-Za-z]:\\'){throw 'Choose a local client folder.'}
    for($p=[IO.DirectoryInfo]::new($Directory);$p;$p=$p.Parent){
        if($p.Exists -and ($p.Attributes -band [IO.FileAttributes]::ReparsePoint)){throw 'Choose a client without redirected folders.'}
    }
}
function Assert-ReleaseData($Stage) {
    $items = @($release.data.psobject.Properties)
    if(!$items.Count){throw 'Missing target archive checks.'}
    $n = 0
    foreach($entry in $items){
        Assert-PatchActive
        Status "Checking game data $($n+1)/$($items.Count)" ([int](100*$n/$items.Count))
        $path = Join-Path $Stage $entry.Name
        if(![IO.File]::Exists($path) -or (Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash -ne $entry.Value){
            throw "Final verification failed for $($entry.Name). Original preserved."
        }
        $n++
    }
}
function Get-UpdateSpace($Files,$Steps) {
    # Keep unrelated files, allow for the complete target plus the largest single download.
    $sizes = ($Files | Where-Object {!$_.PSIsContainer} | Measure-Object Length -Sum).Sum
    $archives = ($Files | Where-Object {$_.Name -match '\.win32\.(dat\d+|index2?)$'} | Measure-Object Length -Sum).Sum
    $largest = ($Steps | Measure-Object bytes -Maximum).Maximum
    [Math]::Max([double]$sizes,22GB + $sizes - $archives) + $largest + 1GB
}
function Lock-ClientUpdate($Parent) {
    [IO.FileStream]::new("$Parent\.xivoffline-update.lock",[IO.FileMode]::CreateNew,
        [IO.FileAccess]::Write,[IO.FileShare]::None,4096,[IO.FileOptions]::DeleteOnClose)
}
function Read-SwapId($Journal) {
    $id = [IO.File]::ReadAllText($Journal)
    if($id -cnotmatch '\A[a-f0-9]{32}\z'){throw 'Invalid update recovery record.'}
    $id
}
function Save-SwapId($Journal,$Id) {
    $handle = [IO.File]::Open($Journal,'CreateNew','Write','None')
    try {
        $handle.Write([Text.Encoding]::ASCII.GetBytes($Id),0,32)
        $handle.Flush($true)
    } finally {$handle.Dispose()}
}
function Move-ClientDirectory($From,$To) {
    for($attempt=0; ; $attempt++){
        try {[IO.Directory]::Move($From,$To);return}
        catch [UnauthorizedAccessException],[IO.IOException] {
            if($attempt -ge 4 -or [IO.Directory]::Exists($To)){throw}
            Start-Sleep -Milliseconds (200*($attempt+1))
        }
    }
}
function Assert-PatchedClient($Stage) {
    $after = Get-ClientPlan $Stage
    if($after.Steps.Count){throw 'Client update incomplete.'}
    Assert-ClientBaseline $Stage $after
    Assert-ReleaseData $Stage
}
# The release hashes cover stock files. A saved stage may also contain local files.
# Reject unexpected additions or changed extras before making that copy active.
function Assert-RetryFiles($Directory,$Stage) {
    $known = @{'ffxivgame.ver'=$true;'sqpack/ex1/ex1.ver'=$true}
    foreach($group in @($release.initial,$release.data) + $release.game.files + $release.ex1.files){
        foreach($key in $group.psobject.Properties.Name){$known[$key]=$true}
    }
    $extras = @{}
    foreach($item in Get-ClientFiles $Directory){
        if($item.PSIsContainer){continue}
        $name = $item.FullName.Substring($Directory.Length+1).Replace('\','/')
        if(!$known.ContainsKey($name)){$extras[$name]=$item.FullName}
    }
    foreach($item in Get-ClientFiles $Stage){
        if($item.PSIsContainer){continue}
        $name = $item.FullName.Substring($Stage.Length+1).Replace('\','/')
        if($known.ContainsKey($name)){continue}
        if(!$extras.ContainsKey($name) -or
            (Get-FileHash -LiteralPath $extras[$name]).Hash -ne (Get-FileHash -LiteralPath $item.FullName).Hash){
            throw "Local files changed since the update. Check $name before retrying."
        }
        $extras.Remove($name)
    }
    if($extras.Count){throw 'Local files were added since the update. Check the saved copy before retrying.'}
}
function Clear-ClientNavigation($Directory) {
    if(![IO.File]::Exists($navReceipt)){return}
    $reader = [IO.File]::OpenText($navReceipt)
    try {$owner = $reader.ReadLine()} finally {$reader.Dispose()}
    if(!$owner -or $owner.TrimEnd('\') -eq [IO.Path]::GetDirectoryName($Directory)){
        [IO.File]::Delete($navReceipt)
    }
}
# Explorer can hold the folder tree open even when no file is busy. Keep the
# directories in place and use non-overwriting same-volume file moves instead.
function Move-ClientContents($Source,$Destination,[switch]$Original) {
    Test-ClientLocation $Source
    Test-ClientLocation $Destination
    $items = @(Get-ClientFiles $Source)
    if([IO.Directory]::Exists($Destination)){$null = Get-ClientFiles $Destination}
    [void][IO.Directory]::CreateDirectory($Destination)
    $marker = "$Source\ffxivgame.ver"
    if($Original -and [IO.File]::Exists($marker)){
        [IO.File]::Move($marker,"$Destination\ffxivgame.ver")
    }
    foreach($item in $items){
        $path = $Destination + $item.FullName.Substring($Source.Length)
        if($item.PSIsContainer){[void][IO.Directory]::CreateDirectory($path)}
        elseif($item.FullName -ne $marker){[IO.File]::Move($item.FullName,$path)}
    }
    # Publish the base version last when installing or restoring a client.
    if(!$Original -and [IO.File]::Exists($marker)){
        [IO.File]::Move($marker,"$Destination\ffxivgame.ver")
    }
}
function Remove-EmptyClientTree($Directory) {
    # Never recursively delete data during recovery. Nonempty directories fail closed.
    Test-ClientLocation $Directory
    if(![IO.Directory]::Exists($Directory)){return}
    foreach($child in [IO.Directory]::GetDirectories($Directory)){Remove-EmptyClientTree $child}
    [IO.Directory]::Delete($Directory,$false)
}
function Undo-ClientFileSwap($Directory,$Work,$Backup) {
    if([IO.File]::Exists("$Work\moving-update")){
        if(![IO.Directory]::Exists($Backup)){throw 'Missing original client backup.'}
        Move-ClientContents $Directory "$Work\game" -Original
        [IO.File]::Move("$Work\moving-update","$Work\moving-original")
    }
    if([IO.File]::Exists("$Work\moving-original")){
        if([IO.Directory]::Exists($Backup)){
            Move-ClientContents $Backup $Directory
            Remove-EmptyClientTree $Backup
        }
        # A crash can also occur before the first move or after the last restore.
        # In every case the original must be readable before clearing this phase.
        $null = Get-ClientPlan $Directory
        [IO.File]::Delete("$Work\moving-original")
    }
}
function Switch-ClientFiles($Directory,$Work,$Backup) {
    $stage = "$Work\game"
    if([IO.Directory]::Exists($Backup)){throw 'Client backup already exists.'}
    # Refuse the fallback for actual file locks before touching the original.
    foreach($tree in $Directory,$stage){
        foreach($item in Get-ClientFiles $tree){
            if(!$item.PSIsContainer){[IO.File]::Open($item.FullName,'Open','Read','None').Dispose()}
        }
    }
    Assert-PatchActive
    Assert-ClientIdle $Directory
    Status 'Switching game files' 99
    [IO.File]::Open("$Work\moving-original",'CreateNew','Write','None').Dispose()
    try {
        Move-ClientContents $Directory $Backup -Original
        [IO.File]::Move("$Work\moving-original","$Work\moving-update")
        Move-ClientContents $stage $Directory
        if((Get-ClientPlan $Directory).Steps.Count){throw 'Incomplete game files.'}
        [IO.File]::Move("$Work\moving-update","$Work\installed")
    } catch {
        Write-SessionLog "File switch failed. Restoring the original. $_"
        Undo-ClientFileSwap $Directory $Work $Backup
        throw
    }
}
function Clear-ClientSwap($Directory,$Work,$Journal) {
    Clear-ClientNavigation $Directory
    [IO.File]::Delete($Journal)
    try {
        if([IO.File]::Exists("$Work\installed")){
            Remove-EmptyClientTree "$Work\game"
            [IO.File]::Delete("$Work\installed")
        }
        [IO.Directory]::Delete($Work,$false)
    } catch {Write-SessionLog "Retained update folder $Work. $_"}
}
function Complete-ClientSwap($Directory,$Id) {
    $parent = [IO.Path]::GetDirectoryName($Directory)
    $work = "$parent\.xivoffline-$Id"
    $stage = "$work\game"
    $backup = "$parent\game.before-$Id"
    $journal = "$parent\.xivoffline-recovery"
    Assert-PatchActive
    Assert-ClientIdle $Directory
    Status 'Switching game folders' 99
    try {
        $renamed = $false
        try {
            Move-ClientDirectory $Directory $backup
            $renamed = $true
        } catch [UnauthorizedAccessException],[IO.IOException] {
            Write-SessionLog "Directory rename blocked. Checking individual files. $_"
            Switch-ClientFiles $Directory $work $backup
        }
        if($renamed){
            try {Move-ClientDirectory $stage $Directory}
            catch {
                Move-ClientDirectory $backup $Directory
                throw
            }
        }
    } catch {
        Write-SessionLog "Folder swap failed. Verified update saved at $stage. $_"
        if([IO.Directory]::Exists($backup)){
            Write-SessionLog "Original game awaiting restore at $backup"
            throw 'Could not restore game. Original saved in game.before-*. Close apps using the folder and retry.'
        }
        throw 'Folder access blocked. Close apps using game and retry. The verified update is saved.'
    }
    # Confirm the target at the selected path before clearing recovery state.
    if((Get-ClientPlan $Directory).Steps.Count){throw 'Check the installed game and its backup before continuing.'}
    Clear-ClientSwap $Directory $work $journal
    Write-SessionLog "Original client retained at $backup"
    return 'Updated to 3.3. Choose Options > Build navigation.'
}
function Resume-ClientSwap($Directory,$Plan) {
    $parent = [IO.Path]::GetDirectoryName($Directory)
    $journal = "$parent\.xivoffline-recovery"
    $id = Read-SwapId $journal
    $message = "Finish the saved update for ${Directory}?`n`nThe launcher will verify the files again without downloading patches. It will keep the current game folder as a backup."
    if(!(Confirm-ClientUpdate $message)){return 'Update postponed. Verified files kept for retry.'}
    $lock = Lock-ClientUpdate $parent
    try {
        if((Read-SwapId $journal) -ne $id){throw 'Update changed. Please retry.'}
        $stage = "$parent\.xivoffline-$id\game"
        Test-ClientLocation $stage
        if(![IO.Directory]::Exists($stage) -or [IO.Directory]::Exists("$parent\game.before-$id")){
            throw 'Unexpected update folders. Check the original and backup.'
        }
        Status 'Checking saved update' 0
        Assert-RetryFiles $Directory $stage
        $current = Get-ClientPlan $Directory
        if($current.Game -ne $Plan.Game -or $current.Ex -ne $Plan.Ex){throw 'Client versions changed. Please retry.'}
        Assert-ClientBaseline $Directory $current
        Assert-PatchedClient $stage
        Complete-ClientSwap $Directory $id
    } finally {$lock.Dispose()}
}
function Invoke-ClientUpdate($Directory,$Plan) {
    Test-ClientLocation $Directory
    Assert-ClientIdle $Directory
    $parent = [IO.Path]::GetDirectoryName($Directory)
    $journal = "$parent\.xivoffline-recovery"
    if([IO.File]::Exists($journal)){return Resume-ClientSwap $Directory $Plan}
    $files = @(Get-ClientFiles $Directory)
    $bytes = ($Plan.Steps | Measure-Object bytes -Sum).Sum
    $currentSize = ($files | Where-Object {!$_.PSIsContainer} | Measure-Object Length -Sum).Sum
    $needed = Get-UpdateSpace $files $Plan.Steps
    $exLabel = if($Plan.Ex){$Plan.Ex}else{'not installed'}
    $message = "Update this installation to 3.3?`n`n$Directory`nGame  $($Plan.Game)  ->  $($Plan.GameTarget)`nEX1     $exLabel  ->  $($Plan.ExTarget)`n`n"
    $message += ("{0} patches, {1:N2} GiB download. Allow {2:N1} GiB free space." -f $Plan.Steps.Count,($bytes/1GB),($needed/1GB))
    $message += "`nThe original game folder will be kept as a backup. Rebuild navigation afterwards."
    if($Plan.Intermediate){$message += "`nThis intermediate build may be incompatible. If verification fails, the original game stays in place."}
    if(!(Confirm-ClientUpdate $message)){return 'Update declined. Game files unchanged.'}
    $work = $null
    $verified = $false
    $lock = Lock-ClientUpdate $parent
    try {
        Assert-ClientIdle $Directory
        $drive = [IO.DriveInfo]::new([IO.Path]::GetPathRoot($Directory))
        if($drive.AvailableFreeSpace -lt $needed){throw 'Not enough free space to stage the client update.'}
        if(![IO.File]::Exists($patchLauncher)){throw 'Missing XIV_OFFLINE.exe.'}
        $id = [guid]::NewGuid().ToString('N')
        $candidate = "$parent\.xivoffline-$id"
        if([IO.Directory]::Exists($candidate)){throw 'Staging path is in use.'}
        [void][IO.Directory]::CreateDirectory($candidate)
        $work = $candidate
        $stage = "$work\game"
        [void][IO.Directory]::CreateDirectory($stage)
        $copied = 0
        foreach($file in $files){
            Assert-PatchActive
            $dest = $stage + $file.FullName.Substring($Directory.Length)
            if($file.PSIsContainer){[void][IO.Directory]::CreateDirectory($dest);continue}
            Status 'Copying game files' ([int](100*$copied/$currentSize))
            [IO.File]::Copy($file.FullName,$dest)
            $copied += $file.Length
        }
        $before = Get-ClientPlan $stage
        if($before.Game -ne $Plan.Game -or $before.Ex -ne $Plan.Ex){throw 'Client versions changed. Please retry.'}
        Assert-ClientBaseline $stage $Plan
        $index = 0
        foreach($row in $Plan.Steps){
            Assert-PatchActive
            $index++
            $label = "$($row.repository) $index/$($Plan.Steps.Count)"
            $path = "$work\$($row.filename)"
            Receive-ClientPatch $row $path $label
            Assert-PatchActive
            Install-ClientPatch $stage $path $row $label
        }
        Assert-PatchedClient $stage
        # A verified copy belongs to recovery until the swap has succeeded.
        $verified = $true
        Save-SwapId $journal $id
        Complete-ClientSwap $Directory $id
    } finally {
        if(!$verified -and $work -and [IO.Directory]::Exists($work)){
            # Only this invocation's private copy, never the original or its backup.
            if([IO.Path]::GetFullPath($work) -eq "$parent\.xivoffline-$id" -and $id -match '^[a-f0-9]{32}$'){
                Remove-Item -LiteralPath $work -Recurse -Force -ErrorAction SilentlyContinue
            }
        }
        $lock.Dispose()
    }
}
function Restore-ClientSwap($Directory){
    $parent = [IO.Path]::GetDirectoryName($Directory)
    $journal = "$parent\.xivoffline-recovery"
    if(![IO.File]::Exists($journal)){return}
    Test-ClientLocation $Directory
    $lock = Lock-ClientUpdate $parent
    try {
        if(![IO.File]::Exists($journal)){return}
        $id = Read-SwapId $journal
        $work = "$parent\.xivoffline-$id"
        $stage = "$work\game"
        $backup = "$parent\game.before-$id"
        Test-ClientLocation $work
        if([IO.File]::Exists("$work\moving-original") -or [IO.File]::Exists("$work\moving-update")){
            Assert-ClientIdle $Directory
            Undo-ClientFileSwap $Directory $work $backup
        }
        if([IO.File]::Exists("$work\installed")){
            if((Get-ClientPlan $Directory).Steps.Count){throw 'Incomplete installed client.'}
            Clear-ClientSwap $Directory $work $journal
            return
        }
        if(![IO.Directory]::Exists($Directory)){
            Test-ClientLocation $backup
            Move-ClientDirectory $backup $Directory
        }
        if([IO.Directory]::Exists($stage)){
            # First rename failed, or the second was rolled back. Ask before retrying.
            return
        }
        if([IO.Directory]::Exists($backup)){
            if((Get-ClientPlan $Directory).Steps.Count){throw 'Check the installed game and its backup before continuing.'}
            Clear-ClientNavigation $Directory
        }
        [IO.File]::Delete($journal)
    } finally {$lock.Dispose()}
}
