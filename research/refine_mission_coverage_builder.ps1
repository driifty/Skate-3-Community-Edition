$ErrorActionPreference='Stop'
$path=Join-Path $PSScriptRoot 'build_mission_implementation_coverage_index.py'
$text=[IO.File]::ReadAllText($path)
$changes=@(
@{old='"signup_and_start_locator_names",';new='"signup_locator_names", "authored_start_locator_names",'},
@{old='"spawn_record_count"';new='"spawn_index_row_count"'},
@{old='"hud_handler_count"';new='"template_joined_hud_handler_count"'},
@{old='"hud_handler_names"';new='"template_joined_hud_handler_names"'},
@{old='"result_handler_count"';new='"template_joined_result_handler_count"'},
@{old='"result_handler_names"';new='"template_joined_result_handler_names"'},
@{old='"signup_and_start_locator_names": "|".join(filter(None, [';new='"signup_locator_names": mission.get("map_location_locator", ""),'},
@{old='                mission.get("map_location_locator", ""),';new='                # signup/map locator is intentionally separate from local StartLocation.'},
@{old='                mission.get("local_start_location_names", ""),';new='            "authored_start_locator_names": mission.get("local_start_location_names", ""),'},
@{old='            "coverage_note": "STATIC_JOIN_ONLY; inspect linked source indexes for raw rows; runtime status is not inferred",';new='            "coverage_note": "STATIC_TEMPLATE_JOIN_ONLY; handler/API call traces are shared-template evidence, not per-mission reachability or runtime behavior",'}
)
foreach($change in $changes){
 if(-not $text.Contains($change.old)){throw "Expected builder text not found: $($change.old)"}
 $text=$text.Replace($change.old,$change.new)
}
[IO.File]::WriteAllText($path,$text,[Text.UTF8Encoding]::new($false))
Write-Output 'Refined coverage builder labels to keep template, signup, and local-start evidence distinct.'
