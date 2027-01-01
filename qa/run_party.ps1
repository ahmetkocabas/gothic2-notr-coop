# Playing apart and falling (saved game). Host clock: 38 s the host kills a sheep while the friend is
# about 55 m away (same XP for both, and the friend must find the body when it comes at 50 s);
# 62 s both return to the start point, 64 s the friend dies (or did so in the fall before), 72 s the
# host helps it up; meanwhile the fallen friend gets 3000 XP: a level-up must not bring it half to life; about 86 s the friend is alone 75 m from the host
# and kills goblins there: they must die on the host too. qa\analyze_party.py reads both logs.
param([Parameter(Mandatory = $true)][string]$Root, [int]$SaveSlot = 2, [int]$CoopSlot = 6, [int]$Seconds = 118,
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
$sheep = "SHEEP-NW_XARDAS_TOWER_04-1"
# host clock; the friend's world starts about 12 s later
Write-Config "$Root\G2A-1" "server" "Host" 3000 @(@(30000, 30689, 4650, -19900, 0, 1), @(67000, 30012, 5246, -15710, 0, 1)) @(@(38000, "slay", "SHEEP", 0), @(72000, "revive", "", 0))
Write-Config "$Root\G2A-2" "client" "Friend" 8000 @(@(17000, 31252, 4390, -14500, 1, 1), @(38000, 30600, 4650, -19850, 0, 1), @(50000, 29912, 5246, -15710, 0, 1), @(74000, 24922, 3368, -21047, 0, 1)) @(@(52000, "die", "", 0), @(55000, "xp", "", 3000), @(77000, "slay", "YGOBBO_GREEN", 0), @(79000, "slay", "YGOBBO_GREEN", 0), @(86000, "strong", "", 0))
foreach ($n in 1, 2) {
    $f = "$Root\G2A-$n\System\GothicCoopConfig.json"
    $c = Get-Content $f -Raw | ConvertFrom-Json
    $c.autotest | Add-Member watch @($sheep)
    [IO.File]::WriteAllText($f, ($c | ConvertTo-Json -Depth 6))
}

$procs = @()
$procs += Start-Process "$Root\G2A-1\System\Gothic2.exe" -ArgumentList "-nomenu" -WorkingDirectory "$Root\G2A-1\System" -PassThru
Start-Sleep 12
$procs += Start-Process "$Root\G2A-2\System\Gothic2.exe" -ArgumentList "-nomenu" -WorkingDirectory "$Root\G2A-2\System" -PassThru
$procs | ForEach-Object { $_.Id } | Set-Content "$Root\running_pids.txt"
$deadline = (Get-Date).AddSeconds($Seconds)
while ((Get-Date) -lt $deadline -and -not ($procs | Where-Object { $_.HasExited })) { Start-Sleep 2 }
$i = 0
foreach ($p in $procs) {
    $i++; $p.Refresh()
    if ($p.HasExited) { "copy $i exited early, code $($p.ExitCode)" }
    else { Stop-Process -Id $p.Id -Force; $p.WaitForExit(10000) | Out-Null }
}
python -I "$PSScriptRoot\analyze_party.py" "$Root\G2A-1\System" "$Root\G2A-2\System"
