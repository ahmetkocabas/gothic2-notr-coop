# World change run (saved game, chapter 1). Default: travelling together. The host starts chapter 2
# (25 s) and the friend chapter 3 (its 28 s); the host goes to the Valley of Mines (55 s) and the
# friend must follow; the friend goes back to Khorinis (its 70 s) and the host must follow.
# Both carry the "in a dialog" mark (untouchable) when they leave: it must be gone afterwards.
# -Separate turns "travelTogether" off and lets them go one after the other: shows the ghosts.
# -WithSave: both go to the Valley, the host saves there, both return, the host loads that save:
# both must be back in the Valley.
# qa\analyze_level.py reads both logs.
param([Parameter(Mandatory = $true)][string]$Root, [int]$SaveSlot = 2, [int]$CoopSlot = 6, [int]$Seconds = 105, [switch]$Separate, [switch]$WithSave,
      [string]$Dll = (Join-Path $PSScriptRoot "..\Bin\GothicCoop.dll"))
$ErrorActionPreference = "Stop"

function Write-Config($dir, $role, $nick, $startAfter, $teleports, $pokes) {
    $cfg = [ordered]@{
        server = "127.0.0.1"; port = 1234; nickname = $nick; upnp = $false; storySync = $true; sharedSaves = $true; timeShare = $true; travelTogether = (-not $Separate)
        playersDamageMultipler = 100; npcsDamageMultipler = 100
        toggleGameLogKey = "KEY_P"; toggleGameStatsKey = "KEY_O"
        startServerKey = "KEY_F1"; startConnectionKey = "KEY_F2"
        reinitPlayersKey = "KEY_F3"; revivePlayerKey = "KEY_F4"
        autotest = [ordered]@{ role = $role; allowMultiInstance = $true; startAfterMs = $startAfter; reportEveryMs = 1000
            loadSave = $SaveSlot; storyEveryMs = 3000; teleports = $teleports; pokes = $pokes }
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
$valley = "OLDWORLD\OLDWORLD.ZEN|START_OW_ORETRAIL"
$khorinis = "NEWWORLD\NEWWORLD.ZEN|START_NW_ORETRAIL_OW"
if ($Separate) {
    $Seconds = 140
    Write-Config "$Root\G2A-1" "server" "Host" 3000 @(@(60000, 29912, 5246, -15710, 1, 1), @(75000, 0, 0, 0)) @(@(25000, "chapter", "", 2), @(45000, "changelevel", $valley, 0), @(105000, "changelevel", $khorinis, 0))
    Write-Config "$Root\G2A-2" "client" "Friend" 8000 @() @(@(68000, "changelevel", $valley, 0), @(90000, "changelevel", $khorinis, 0))
}
elseif ($WithSave) {
    Write-Config "$Root\G2A-1" "server" "Host" 3000 @() @(@(25000, "changelevel", $valley, 0), @(45000, "save", "", $CoopSlot), @(55000, "changelevel", $khorinis, 0), @(75000, "load", "", $CoopSlot))
    Write-Config "$Root\G2A-2" "client" "Friend" 8000 @() @()
}
else {
    Write-Config "$Root\G2A-1" "server" "Host" 3000 @() @(@(25000, "chapter", "", 2), @(54000, "untouchable", "", 1), @(55000, "changelevel", $valley, 0))
    Write-Config "$Root\G2A-2" "client" "Friend" 8000 @() @(@(28000, "chapter", "", 3), @(41000, "untouchable", "", 1), @(70000, "changelevel", $khorinis, 0))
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
python -I "$PSScriptRoot\analyze_level.py" "$Root\G2A-1\System" "$Root\G2A-2\System"
