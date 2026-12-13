# Shared saves run: both copies load a save; the host saves into a slot, the client then moves
# away and changes a quest variable, the host loads that slot: the client must load it too (back
# where it was when the host saved) and both story states must match afterwards.
# qa\analyze_save.py reads both logs and story files.
param([Parameter(Mandatory = $true)][string]$Root, [int]$SaveSlot = 2, [int]$CoopSlot = 6, [int]$Seconds = 110,
      [string]$Dll = (Join-Path $PSScriptRoot "..\Bin\GothicCoop.dll"))
$ErrorActionPreference = "Stop"

function Write-Config($dir, $role, $nick, $startAfter, $teleports, $pokes) {
    $cfg = [ordered]@{
        server = "127.0.0.1"; port = 1234; nickname = $nick; upnp = $false; storySync = $true; sharedSaves = $true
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
    Remove-Item "$Root\G2A-$n\Saves\savegame$CoopSlot" -Recurse -Force -ErrorAction SilentlyContinue
}
Write-Config "$Root\G2A-1" "server" "Host" 3000 @() @(@(40000, "save", "", $CoopSlot), @(75000, "load", "", $CoopSlot))
Write-Config "$Root\G2A-2" "client" "Friend" 8000 @(, @(45000, 2000, 0, 0, 0, 0)) @(, @(50000, "int", "MIS_ADDON_CAVALORN_THEHUT", 1))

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
"client save folder: " + (Test-Path "$Root\G2A-2\Saves\savegame$CoopSlot\SAVEDAT.SAV")
python -I "$PSScriptRoot\analyze_save.py" "$Root\G2A-1\System" "$Root\G2A-2\System"
