# HTTP is the legacy distribution channel. Only the pinned digest authorizes use.
function Receive-ClientPatch($Row,[string]$Path,[string]$Label) {
    $prefix = switch -CaseSensitive ($Row.repository) {
        'game' {'4e9a232b'}
        'ex1'  {'ex1/6b936f08'}
        default {throw 'Unknown patch repository.'}
    }
    $size = [long]$Row.bytes
    if($Row.filename -cnotmatch '^D[0-9]{4}\.[0-9]{2}\.[0-9]{2}\.[0-9]{4}\.[0-9]{4}\.patch$' -or
       $size -le 0 -or $Row.sha256 -notmatch '^[a-f0-9]{64}$'){throw 'Invalid patch manifest.'}
    $url = "http://patch-dl.ffxiv.com/game/$prefix/$($Row.filename)"
    $part = "$Path.part"
    $buffer = [byte[]]::new(128KB)
    $out = [IO.File]::Open($part,'CreateNew','Write','None')
    try {
        $clock = [Diagnostics.Stopwatch]::StartNew()
        Status "Downloading $Label" 0
        while($out.Position -lt $size){
            $start = $out.Position
            $end = [Math]::Min([long]($start + 4MB - 1),[long]($size - 1))
            for($attempt=0; $attempt -lt 6; $attempt++){
                Assert-PatchActive
                $response = $null
                try {
                    $req = [Net.HttpWebRequest]::Create($url)
                    $req.AllowAutoRedirect = $false
                    $req.Timeout = 15000
                    $req.ReadWriteTimeout = 15000
                    $req.AddRange([long]$start,$end)
                    $response = $req.GetResponse()
                    if([int]$response.StatusCode -ne 206 -or $response.ContentLength -ne $end-$start+1 -or
                       $response.Headers['Content-Range'] -ne "bytes $start-$end/$size"){throw 'Unexpected patch range.'}
                    $stream = $response.GetResponseStream()
                    while($out.Position -le $end){
                        Assert-PatchActive
                        $n = $stream.Read($buffer,0,$buffer.Length)
                        if(!$n){throw [IO.EndOfStreamException]::new()}
                        $out.Write($buffer,0,$n)
                        if($clock.ElapsedMilliseconds -ge 500){
                            Status ("Downloading {0}  {1:N0}/{2:N0} MiB" -f $Label,($out.Position/1MB),($size/1MB)) ([Math]::Floor(100*$out.Position/$size))
                            $clock.Restart()
                        }
                    }
                    break
                } catch [Net.WebException], [IO.IOException] {
                    if($_.Exception.Response){$_.Exception.Response.Dispose()}
                    if($attempt -eq 5){throw "Download failed for $Label. Check the connection and retry."}
                    $out.SetLength($start)
                    $out.Position = $start
                    Start-Sleep -Seconds ($attempt+1)
                } finally {
                    if($response){$response.Dispose()}
                }
            }
        }
        $out.Dispose()
        Status "Checking download $Label" 100
        if((Get-FileHash -LiteralPath $part -Algorithm SHA256).Hash -ne $Row.sha256){throw "Download checksum failed for $Label"}
        [IO.File]::Move($part,$Path)
    } finally {
        $out.Dispose()
        [IO.File]::Delete($part)
    }
}
