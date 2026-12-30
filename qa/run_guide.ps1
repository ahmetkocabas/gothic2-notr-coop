# A guide and the player it guides: Lares shows the friend the way to the farm; the friend stops, later
# falls far from the host; the host comes to help and meets a goblin; the friend gets up and goes on.
# Run it with -Dll <older build> to see the checks fail. qa\analyze_guide.py reads both logs.
param([Parameter(Mandatory = $true)][string]$Root, [int]$SaveSlot = 2, [int]$Seconds = 116,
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
# he looks back at the friend, so the goblin (3 m beside the host) must come from there: a companion
# fights only what it sees
# the friend's clock starts about 12 s after the host's
$h = @(@(30000, "strong", "", 0), @(80000, "goto", "VLK_449_LARES", -700), @(84000, "spawn", "GOBBO_GREEN", 0))
Write-Config "$Root\G2A-1" "server" "Host" 3000 @(, @(20000, 100, 0, 0)) $h
$f = @(@(14000, "goto", "VLK_449_LARES", 150), @(17000, "info", "DIA_LARES_GONOW_ONAR|VLK_449_LARES", 0))
foreach ($t in 20, 23, 26) { $f += , @(($t * 1000), "goto", "VLK_449_LARES", 150) }
$f += @(@(62000, "die", "", 0), @(86000, "strong", "", 0))
foreach ($t in 88, 91, 94) { $f += , @(($t * 1000), "goto", "VLK_449_LARES", 150) }
Write-Config "$Root\G2A-2" "client" "Friend" 8000 @(, @(12000, 100, 0, 0)) $f
foreach ($n in 1, 2) {
    $file = "$Root\G2A-$n\System\GothicCoopConfig.json"
    $c = Get-Content $file -Raw | ConvertFrom-Json
    $c.autotest | Add-Member watch @("VLK_449_LARES-1")
    [IO.File]::WriteAllText($file, ($c | ConvertTo-Json -Depth 6))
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
python -I "$PSScriptRoot\analyze_guide.py" "$Root\G2A-1\System" "$Root\G2A-2\System"
