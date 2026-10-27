@echo off
cd /d %~dp0
build-vulkan-debug\tools\deck_viewer\Release\skate3_deck_viewer.exe private\board-v4.s3deck private\University.skate --physical-skater --camera-trace 1 > private\user-run.log 2>&1
echo Log written to private\user-run.log
