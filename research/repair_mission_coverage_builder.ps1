$ErrorActionPreference='Stop'
$path=Join-Path $PSScriptRoot 'build_mission_implementation_coverage_index.py'
$lines=[IO.File]::ReadAllLines($path)
$start=-1;$end=-1
for($i=0;$i -lt $lines.Length;$i++){if($lines[$i].Contains('"signup_locator_names": mission.get')){$start=$i;break}}
if($start -lt 0){throw 'Signup locator block not found.'}
for($i=$start;$i -lt $lines.Length;$i++){if($lines[$i].Trim() -eq '])),' ){$end=$i;break}}
if($end -lt $start){throw 'Malformed old locator block: closing line not found.'}
$replacement=@(
'            "signup_locator_names": mission.get("map_location_locator", ""),',
'            "authored_start_locator_names": mission.get("local_start_location_names", ""),'
)
$new=@()
if($start -gt 0){$new+=$lines[0..($start-1)]}
$new+=$replacement
if($end+1 -lt $lines.Length){$new+=$lines[($end+1)..($lines.Length-1)]}
[IO.File]::WriteAllLines($path,$new,[Text.UTF8Encoding]::new($false))
Write-Output 'Repaired the distinct signup/start locator mapping block.'
