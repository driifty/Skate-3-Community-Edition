# Regenerates the retail AI / PathController listings used by the follow-mission animation audit.
# Output goes to research/private/follow_mission_animation/ (git-ignored; proprietary disassembly, never commit).
# Run from the repository root:  powershell -File research/follow_mission_animation/tools/dump_retail_ai_listings.ps1
$ErrorActionPreference = 'Stop'
$helper = 'research/follow_mission_animation/tools/retail_lookup.py'
$ranges = @(
  @('pathctl_all',            '82468900', '82471EF8'),  # AI::PathController + OnBoard/OffBoard motion helpers
  @('rubber_follow',          '8246F300', '8246F5B0'),  # CalculateRubberBandingForFollow
  @('rubber_update',          '8246F5B0', '8246FA30'),  # UpdateRubberBanding + unstick/respawn helpers
  @('path_update',            '8246FA30', '82470718'),  # PathController::Update
  @('adjust_desired_speed',   '82470830', '824709E8'),
  @('gen_turn',               '8246ACF0', '8246AE08'),
  @('gen_speed',              '8246BAA8', '8246BCF8'),
  @('blend_to_path',          '8246DB50', '8246DD40'),
  @('gen_physics_input',      '8246DE38', '8246E2B8'),
  @('turn_on_ground',         '82471070', '82471188'),
  @('actor_generate_intents', '82594310', '82594488'),
  @('actor_update_phases',    '82592FD8', '82593500'),
  @('module_ai_lua',          '8284A248', '8284B338')
)
foreach ($r in $ranges) { python -I $helper list $r[1] $r[2] ("lst_" + $r[0]) }
