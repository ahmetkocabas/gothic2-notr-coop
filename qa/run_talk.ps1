# Watching a dialog from far away, its sound, and talking to someone who sits. The host
# "speaks" lines (say pokes, no real dialog) and the friend joins; with -Far they are 75 m apart and
# the friend must land next to the host. audio_meter.ps1 measures what each game really plays,
# with the friend's window in front and behind. Then the friend talks to Wolf on his bench.
# qa\analyze_talk.py reads both logs.
param([Parameter(Mandatory = $true)][string]$Root, [int]$SaveSlot = 2, [int]$CoopSlot = 6, [int]$Seconds = 105, [switch]$Far, [switch]$SitOnly, [switch]$Behind,
      [string]$Dll = (Join-Path $PSScriptRoot "..\Bin\GothicCoop.dll"))
$ErrorActionPreference = "Stop"

function Write-Config($dir, $role, $nick, $startAfter, $teleports, $pokes) {
    $cfg = [ordered]@{
        server = "127.0.0.1"; port = 1234; nickname = $nick; upnp = $false; storySync = $true; sharedSaves = $true; timeShare = $true
        playersDamageMultipler = 100; npcsDamageMultipler = 100
        toggleGameLogKey = "KEY_P"; toggleGameStatsKey = "KEY_O"
        startServerKey = "KEY_F1"; startConnectionKey = "KEY_F2"
        reinitPlayersKey = "KEY_F3"; revivePlayerKey = "KEY_F4"
        autotest = [ordered]@{ role = $role; allowMultiInstance = $true; startAfterMs = $startAfter; reportEveryMs = 1000
            loadSave = $SaveSlot; nearRadius = 3000; storyEveryMs = 3000; teleports = $teleports; pokes = $pokes }
    }
    [IO.File]::WriteAllText("$dir\System\GothicCoopConfig.json", ($cfg | ConvertTo-Json -Depth 6))
}

if (Test-Path "$Root\running_pids.txt") {
    foreach ($id in Get-Content "$Root\running_pids.txt") {
        $old = Get-Process -Id ([int]$id) -ErrorAction SilentlyContinue
        if ($old -and $old.Path -like "$Root\*") { Stop-Process -Id $old.Id -Force; $old.WaitForExit(10000) | Out-Null }
    }
}
foreach ($n in 1, 2) {
    $sys = "$Root\G2A-$n\System"
    Copy-Item $Dll "$sys\Autorun\GothicCoop.dll" -Force
    Remove-Item "$sys\GothicCoopTest.log", "$sys\GothicCoopStory.json" -ErrorAction SilentlyContinue
}
# default: the quiet tower, for the sound; -Far: 75 m apart in the city, for where F6 leads
$hostAt = @(, @(20000, 100, 0, 0))
$friendAt = @(12000, 200, 0, 0)
if ($Far) {
    $hostAt = @(, @(20000, 8986, 400, 4596, 0, 1))
    $friendAt = @(12000, 9084, 400, -2922, 0, 1)
}
if ($SitOnly) { $Seconds = 62; $talkAt = 34000; $goAt = 20000 } else { $talkAt = 72000; $goAt = 62000 }   # -SitOnly: just the bench; -Behind: where he does not see us
$wolf = @(72254, 3303, -11535)
$ou = @("DIA_Zuris_GREET_14_01", "DIA_Zuris_POTIONS_14_01", "DIA_Zuris_POTIONS_14_03", "DIA_Zuris_Add_14_00", "DIA_Pablo_Add_12_00")   # exact case
$say = @(@(34000, "say", "START", 0), @(40000, "say", $ou[0], 0), @(46000, "say", $ou[1], 0), @(52000, "say", $ou[2], 0), @(58000, "say", $ou[3], 0), @(64000, "say", $ou[4], 0), @(70000, "say", "END", 0))
if ($SitOnly) { $say = @() }   # joining the host would take the friend away from the bench
Write-Config "$Root\G2A-1" "server" "Host" 3000 $hostAt $say
Write-Config "$Root\G2A-2" "client" "Friend" 8000 @($friendAt, @($goAt, $wolf[0], $wolf[1], $wolf[2], 0, 1)) @()
$f = "$Root\G2A-2\System\GothicCoopConfig.json"
$c = Get-Content $f -Raw | ConvertFrom-Json
$c.autotest | Add-Member joinDialogs $true
$c.autotest.pokes = @(, @($talkAt, "talk", "SLD_811_WOLF", [int][bool]$Behind))
[IO.File]::WriteAllText($f, ($c | ConvertTo-Json -Depth 6))

$procs = @()
$procs += Start-Process "$Root\G2A-1\System\Gothic2.exe" -ArgumentList "-nomenu" -WorkingDirectory "$Root\G2A-1\System" -PassThru
Start-Sleep 12
$procs += Start-Process "$Root\G2A-2\System\Gothic2.exe" -ArgumentList "-nomenu" -WorkingDirectory "$Root\G2A-2\System" -PassThru
$procs | ForEach-Object { $_.Id } | Set-Content "$Root\running_pids.txt"
$deadline = (Get-Date).AddSeconds($Seconds)
$meter = Start-Job -FilePath "$PSScriptRoot\audio_meter.ps1" -ArgumentList $procs[0].Id, $procs[1].Id, ($Seconds - 8), "$Root\audio_meter.csv"
while ((Get-Date) -lt $deadline -and -not ($procs | Where-Object { $_.HasExited })) { Start-Sleep 2 }
$i = 0
foreach ($p in $procs) {
    $i++; $p.Refresh()
    if ($p.HasExited) { "copy $i exited early, code $($p.ExitCode)" }
    else { Stop-Process -Id $p.Id -Force; $p.WaitForExit(10000) | Out-Null }
}
python -I "$PSScriptRoot\analyze_talk.py" "$Root\G2A-1\System" "$Root\G2A-2\System"
