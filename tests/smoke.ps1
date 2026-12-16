# Loaded only by launcher/session.ps1 -Smoke while it owns the local database.
function Invoke-ServerTests {
    $runner = "$bin\xiv_offline_tests.exe"
    if(!(Test-Path -LiteralPath $runner)){throw 'Missing Sapphire test runner. Run test.cmd to build and run the tests.'}
    Status 'Running Sapphire tests' 22
    # Distinct rates catch swapped settings. The session restores the saved rates before starting services.
    $fixture = @{questxp='175';killxp='250';mapxp='125';logxp='300';craftxp='200';gatherxp='50';party_xp='75';questgil='225';killgil='23';lootrolls='2'}
    foreach($key in $fixture.Keys){
        [Environment]::SetEnvironmentVariable("XIV_OFFLINE_$($key.ToUpperInvariant())",$fixture[$key])
    }
    $suite = Start-Local $runner
    try {
        # Windows PowerShell needs an open process handle to retrieve ExitCode after exit.
        $null = $suite.Handle
        if(!$suite.WaitForExit(120000)){throw 'Sapphire tests timed out. See local/xiv_offline_tests.out.'}
        $suite.WaitForExit()
        if($suite.ExitCode -ne 0){throw "Sapphire tests failed ($($suite.ExitCode)). See local/xiv_offline_tests.out and local/xiv_offline_tests.err."}
        Add-Content "$save\session.log" 'Sapphire tests passed'
    } finally {
        if(!$suite.HasExited){$suite.Kill();$suite.WaitForExit()}
        $suite.Dispose()
    }
}

function Test-LocalSession {
    $refreshRequest.Set() | Out-Null
    Update-CharacterList
    if(!$refreshDone.WaitOne(0)){throw 'Live character refresh failed'}
    Add-Content "$save\session.log" 'Live character refresh passed'
    if($active.WaitOne(1000)){throw 'Unexpected active world without player'}
    $uri = "http://127.0.0.1:$apiPort/sapphire-api/lobby/getNextCharaId"
    $body = @{secret=$keys.secret} | ConvertTo-Json -Compress
    $next = [uint64](Invoke-RestMethod -Uri $uri -Method Post -Body $body -ContentType 'application/json' -TimeoutSec 4).result
    if(!$next.ToString('X16').StartsWith('0040FF14') -or $next -le [uint64]$env:XIV_OFFLINE_LAST_PROFILE){
        throw 'Sapphire returned a conflicting offline character ID'
    }
    Status 'Smoke test passed. World initialized and sleeping.'
}
