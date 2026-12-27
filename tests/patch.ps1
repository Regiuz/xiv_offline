# Windows PowerShell, synthetic client only. No network, server or game launch.
$ErrorActionPreference = 'Stop'
. "$PSScriptRoot\..\launcher\patch.ps1"
function Status($Message,$Percent){ }
function Write-SessionLog($Message){ }
function Check($Condition,$Message){if(!$Condition){throw $Message}}
function Put($Path,$Value){[IO.File]::WriteAllText($Path,$Value)}
function Expect-Failure($Block,$Text){
    try {& $Block | Out-Null} catch {
        if($_.Exception.Message -like "*$Text*"){return}
        throw
    }
    throw "Expected error containing $Text"
}
function Confirm-ClientUpdate($Message){
    Check ($Message.Contains($game)) 'update prompt must identify the selected game folder'
    $script:lastPrompt = $Message
    $script:consent
}
function Assert-ClientIdle($Directory){}
$settings = @{clientexe=''}
$root = Join-Path ([IO.Path]::GetTempPath()) (".xivoffline-"+[guid]::NewGuid().ToString('N'))
$game = "$root\game"
$navReceipt = "$root\navigation.tsv"
$version = "$game\ffxivgame.ver"
$exVersion = "$game\sqpack\ex1\ex1.ver"
$patchSignal = [Threading.ManualResetEvent]::new($false)
try {
    [void][IO.Directory]::CreateDirectory("$game\sqpack\ffxiv")
    Put $version $release.base
    $plan = Get-ClientPlan $game
    Check ($plan.Steps.Count -eq 27 -and $plan.Steps[19].repository -eq 'ex1') '2.28 route'
    # Baseline digest over repository|filename|bytes|sha256 per step in plan order (no devdocs needed).
    $rows = foreach($step in $plan.Steps){
        @($step.repository,$step.filename,"$($step.bytes)",$step.sha256) -join '|'
    }
    $snapshot = $rows -join "`n"
    $sha = [Security.Cryptography.SHA256]::Create()
    try {
        $digest = ([BitConverter]::ToString($sha.ComputeHash([Text.Encoding]::UTF8.GetBytes($snapshot))) -replace '-','').ToLowerInvariant()
    } finally {
        $sha.Dispose()
    }
    Check ($digest -eq 'ce5f0466ae01985ee1819ec054f0f36455f3245f1d1f53c6d663737d7940a5c0') 'manifest snapshot'
    $bad = "$root\bad.patch"
    Put $bad 'invalid'
    Expect-Failure {Install-ClientPatch $game $bad $plan.Steps[0] 'bad input'} 'ZiPatch error'
    Check ((Read-ClientMarker $version) -eq $release.base) 'false installer success'
    Put $version '2014.06.25.0000.0001'
    $plan = Get-ClientPlan $game
    Check ($plan.Steps.Count -eq 26 -and $plan.Steps[0].version -eq '2014.06.25.0001.0000') 'June alias'
    $consent = $false
    Invoke-ClientUpdate $game $plan | Out-Null
    function Get-UpdateSpace($Files,$Steps){1MB}
    Check ((Read-ClientMarker $version) -eq $plan.Game) 'decline changed marker'
    Check (!$plan.Intermediate) 'June alias must keep strict checks'
    Put $version '2015.03.17.0000.0000'
    $plan = Get-ClientPlan $game
    Check ($plan.Intermediate -and $plan.Steps.Count -eq 21 -and
        $plan.Steps[0].filename -eq 'D2015.05.20.0000.0002.patch' -and
        $plan.Steps[12].version -eq $plan.GameTarget -and $plan.Steps[13].repository -eq 'ex1') 'March route'
    Invoke-ClientUpdate $game $plan | Out-Null
    Check ($lastPrompt -like '*intermediate*' -and (Read-ClientMarker $version) -eq $plan.Game) 'intermediate warning'
    Put $version '2015.05.26.0000.0001'
    Check ((Get-ClientPlan $game).Steps[0].version -eq '2015.05.26.0001.0000') 'same-day split'
    foreach($invalid in '2015.02.29.0000.0000','2015.03.17.000.0000',('2015.03.17.0000.000'+[char]0x0661)){
        Put $version $invalid
        Expect-Failure {Get-ClientPlan $game} 'Invalid version'
    }
    Put $version '2014.06.21.0000.0000'
    Expect-Failure {Get-ClientPlan $game} 'Unsupported game'
    Put $version '2099.01.01.0000.0000'
    Expect-Failure {Get-ClientPlan $game} 'Unsupported game'
    Put $version $release.game[-1].version
    Check ((Get-ClientPlan $game).Steps.Count -eq 8) 'EX1 from scratch'
    [void][IO.Directory]::CreateDirectory("$game\sqpack\ex1")
    foreach($outside in '2015.03.15.0000.0000','2016.05.21.0000.0002'){
        Put $exVersion $outside
        Expect-Failure {Get-ClientPlan $game} 'Unsupported EX1'
    }
    Put $exVersion '2015.04.01.0000.0000'
    $plan = Get-ClientPlan $game
    Check ($plan.Intermediate -and $plan.Steps.Count -eq 7 -and
        $plan.Steps[0].version -eq '2015.05.26.0000.0000') 'intermediate EX1 only'
    Put $exVersion $release.ex1[-1].version
    Check ((Get-ClientPlan $game).Steps.Count -eq 0) 'current'
    Put $exVersion '2015.07.03.0000.0002'
    Check ((Get-ClientPlan $game).Steps.Count -eq 4) 'genuinely old EX1'
    # EX1 data without its marker must not be mistaken for a clean installation.
    Put "$game\sqpack\ex1\stray" 'data'
    [IO.File]::Delete($exVersion)
    Expect-Failure {Get-ClientPlan $game} 'EX1 data has no version'
    [IO.File]::Delete("$game\sqpack\ex1\stray")
    Put $exVersion $release.ex1[-1].version
    # The real receiver must reject a malformed digest before touching files or network.
    $badRow = [pscustomobject]@{repository='game';filename='D2014.06.25.0000.0001.patch';bytes=1;sha256='abc'}
    $rejected = "$root\rejected.patch"
    Expect-Failure {Receive-ClientPatch $badRow $rejected 'bad digest'} 'Invalid patch manifest'
    Check (![IO.File]::Exists($rejected) -and ![IO.File]::Exists("$rejected.part")) 'rejected digest touched files'
    $release.initial = [pscustomobject]@{}
    $release.game = @($release.game[0])
    $release.game[0].files = [pscustomobject]@{}
    $release.ex1 = @($release.ex1[-1])
    $release.ex1[0].files = [pscustomobject]@{}
    Put $version $release.base
    Put "$game\sample" 'original'
    Put $navReceipt $root
    $release | Add-Member -Force NoteProperty data ([pscustomobject]@{sample=(Get-FileHash "$game\sample").Hash})
    $consent = $true
    $plan = Get-ClientPlan $game
    $script:receives = 0
    function Receive-ClientPatch($Row,$Path,$Label){$script:receives++;Put $Path 'fixture'}
    function Install-ClientPatch($Stage,$Path,$Row,$Label){
        if($script:damage){Put "$Stage\sample" 'bad'}
        Put "$Stage\ffxivgame.ver" $Row.version
        [IO.File]::Delete($Path)
    }
    [void]$patchSignal.Set()
    Expect-Failure {Invoke-ClientUpdate $game $plan} 'cancelled'
    [void]$patchSignal.Reset()
    # Only later replacements can differ from the last known baseline.
    $knownHash = (Get-FileHash "$game\sample").Hash
    $release.initial = [pscustomobject]@{sample=$knownHash;replacement=$knownHash}
    $release.game[0].files = [pscustomobject]@{replacement=$knownHash}
    Put "$game\replacement" 'intermediate'
    Expect-Failure {Assert-ClientBaseline $game $plan} 'Files do not match game'
    Put $version '2014.06.23.0000.0000'
    $between = Get-ClientPlan $game
    Assert-ClientBaseline $game $between
    Put "$game\sample" 'bad'
    Expect-Failure {Assert-ClientBaseline $game $between} 'Files do not match game'
    Put "$game\sample" 'original'
    # The fixture installer leaves the replacement untouched. Final checks must reject it.
    Expect-Failure {Invoke-ClientUpdate $game $between} 'Files do not match game'
    Check ((Read-ClientMarker $version) -eq $between.Game -and
        [IO.File]::ReadAllText("$game\replacement") -eq 'intermediate') 'failed intermediate swap'
    [IO.File]::Delete("$game\replacement")
    $release.initial = [pscustomobject]@{}
    $release.game[0].files = [pscustomobject]@{}
    Put $version $release.base
    $damage = $true
    Expect-Failure {Invoke-ClientUpdate $game $plan} 'Final verification'
    Check ((Read-ClientMarker $version) -eq $release.base -and [IO.File]::Exists($navReceipt)) 'failure affected original'
    $damage = $false
    $consent = $true
    $handle = [IO.File]::Open("$game\sample",[IO.FileMode]::Open,[IO.FileAccess]::Read,[IO.FileShare]::Read)
    try {
        Expect-Failure {Invoke-ClientUpdate $game $plan} 'access'
    } finally {
        $handle.Dispose()
    }
    Check ((Read-ClientMarker $version) -eq $release.base -and [IO.File]::Exists($navReceipt)) 'locked failure affected original'
    $journal = "$root\.xivoffline-recovery"
    Check ([IO.File]::Exists($journal)) 'recovery journal'
    $recoveryId = [IO.File]::ReadAllText($journal)
    Check ($recoveryId -match '^[a-f0-9]{32}$') 'recovery id'
    $staged = "$root\.xivoffline-$recoveryId\game"
    Check ([IO.File]::Exists("$staged\ffxivgame.ver") -and (Read-ClientMarker "$staged\ffxivgame.ver") -eq $release.game[0].version) 'verified stage retained'
    $received = $script:receives
    Restore-ClientSwap $game
    Check ([IO.File]::Exists($journal)) 'restore retained journal'
    $consent = $false
    Invoke-ClientUpdate $game $plan | Out-Null
    Check ([IO.File]::Exists($journal) -and [IO.Directory]::Exists($staged) -and (Read-ClientMarker $version) -eq $release.base) 'decline kept pending'
    Check ($script:receives -eq $received) 'decline reused stage'
    $consent = $true
    Put "$staged\extra" 'unexpected'
    Expect-Failure {Invoke-ClientUpdate $game $plan} 'Local files changed'
    [IO.File]::Delete("$staged\extra")
    Put "$staged\sample" 'changed'
    Expect-Failure {Invoke-ClientUpdate $game $plan} 'Final verification'
    Check ((Read-ClientMarker $version) -eq $release.base -and [IO.File]::Exists($journal)) 'changed stage promoted'
    Put "$staged\sample" 'original'
    $handle = [IO.File]::Open("$staged\sample",'Open','Read','Read')
    try {
        Expect-Failure {Invoke-ClientUpdate $game $plan} 'Folder access blocked'
    } finally {$handle.Dispose()}
    Check ((Read-ClientMarker $version) -eq $release.base -and [IO.File]::Exists($navReceipt)) 'second rename rollback'
    Check ([IO.Directory]::Exists($staged) -and [IO.File]::Exists($journal)) 'second rename lost verified files'
    # An interruption after the first rename must restore the original and retain the retry.
    [IO.Directory]::Move($game,"$root\game.before-$recoveryId")
    Restore-ClientSwap $game
    Check ((Read-ClientMarker $version) -eq $release.base -and [IO.File]::Exists($journal)) 'interrupted retry'
    Invoke-ClientUpdate $game $plan | Out-Null
    Check ((Read-ClientMarker $version) -eq $release.game[0].version -and ![IO.File]::Exists($navReceipt)) 'promotion'
    Check ($script:receives -eq $received) 'success reused stage'
    Check (![IO.File]::Exists($journal) -and ![IO.Directory]::Exists($staged)) 'completed swap cleanup'
    $backup = Get-ChildItem -LiteralPath $root -Directory -Filter 'game.before-*'
    Check ((Read-ClientMarker "$($backup.FullName)\ffxivgame.ver") -eq $release.base) 'backup'
    $id = [guid]::NewGuid().ToString('N')
    Put "$root\.xivoffline-recovery" $id
    [IO.Directory]::Move($game,"$root\game.before-$id")
    Restore-ClientSwap $game
    Check ([IO.File]::Exists($version)) 'interrupted swap'
    Put $navReceipt "$root\other-client"
    Put $journal $recoveryId
    Restore-ClientSwap $game
    Check ([IO.File]::Exists($navReceipt) -and ![IO.File]::Exists($journal)) 'unrelated navigation lost'
    # Explorer may keep only the directory open. Exercise recovery during each file move phase.
    $swap = [guid]::NewGuid().ToString('N')
    $work = "$root\.xivoffline-$swap"
    $old = "$root\game.before-$swap"
    Copy-Item -LiteralPath $game -Destination "$work\game" -Recurse
    Put $version $release.base
    Put "$game\untouched" 'old'
    Put "$work\game\untouched" 'old'
    Put "$work\game\new" 'new'
    Save-SwapId $journal $swap
    Put "$work\moving-original" ''
    [void][IO.Directory]::CreateDirectory($old)
    [IO.File]::Move($version,"$old\ffxivgame.ver")
    Restore-ClientSwap $game
    Check ((Read-ClientMarker $version) -eq $release.base -and ![IO.Directory]::Exists($old)) 'partial backup recovery'
    Move-ClientContents $game $old -Original
    Put "$work\moving-update" ''
    [IO.File]::Move("$work\game\new","$game\new")
    Restore-ClientSwap $game
    Check ((Read-ClientMarker $version) -eq $release.base -and [IO.File]::Exists("$work\game\new")) 'partial install recovery'
    function Move-ClientDirectory($From,$To){throw [UnauthorizedAccessException]::new('directory held open')}
    Complete-ClientSwap $game $swap | Out-Null
    Check ((Read-ClientMarker $version) -eq $release.game[0].version -and [IO.File]::Exists("$game\new")) 'file promotion'
    Check ((Read-ClientMarker "$old\ffxivgame.ver") -eq $release.base -and [IO.File]::Exists("$old\untouched")) 'file backup'
    Check (![IO.File]::Exists($journal) -and ![IO.Directory]::Exists($work)) 'file swap cleanup'
    Write-Output 'Client patch tests passed.'
} finally {
    $patchSignal.Dispose()
    if([IO.Path]::GetDirectoryName($root) -eq [IO.Path]::GetTempPath().TrimEnd('\') -and
       [IO.Path]::GetFileName($root) -match '^\.xivoffline-[a-f0-9]{32}$'){
        Remove-Item -LiteralPath $root -Recurse -Force
    }
}
