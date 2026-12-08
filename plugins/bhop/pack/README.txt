First Person Bhop (a Skate 3 Community Edition plugin mod)

Install Bhop.sce in the launcher (Mods > Import SCE) and keep it enabled. In the game: Pause > Game Settings > Mods >
First Person Bhop > Enabled On. You leave your board and play on foot in first person. Switch it Off to get your skater back,
standing where you are.

Movement
  Half-Life 2 / Portal  Source's single-player movement. Jumping while going backwards faster than your run speed adds the
                        excess again (Accelerated Back Hopping): run backwards, jump, then keep jumping as you land facing
                        away from where you are going, holding nothing.
  CS:GO                 Air strafing: in the air hold A or D and turn the view the same way, smoothly; every hop gains speed.
                        Jumping on the tick you land keeps your speed (no ground friction).

Page (Game Settings > Mods > First Person Bhop)
  Movement, Auto Hop (hold jump to hop on every landing), Air Accelerate (the movement's own, 10, 12, 100, 150, 1000),
  Mouse Sensitivity (0.5 to 15, Source's: 0.022 degrees a count), Stick Sensitivity, Field of View (Source's: horizontal at 4:3),
  Speedometer (units a second), Crosshair, Player Height (40 to 100 % of a Source player; 50 % to start).

Keys / controller
  W A S D / left stick      move               Space, mouse wheel / A, RB   jump
  mouse / right stick       look               Ctrl, C / B, right stick     duck
  Shift / LB                Half-Life 2: sprint, CS:GO: walk    Alt   Half-Life 2: walk

mod/styles/hl2.cfg and csgo.cfg hold each movement's numbers (Source cvar names); edit them to try your own.
The movement is a port of Valve's public Source SDK 2013 (game/shared/gamemovement.cpp).
mod/plugin.dll is the mod's code, signed by the Community Edition (mod/plugin.dll.sig); the launcher installs only signed plugins.
