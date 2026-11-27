# -*- mode: python ; coding: utf-8 -*-
# The Community Edition game folder's launcher: ONE file, launcher.exe, beside skate 3.exe (build.bat onefile;
# tools/make_test_folder.py). Everything it needs is inside the exe; its settings, profiles, logs and installed mods live in the
# folder's gamedata\launcher (backend/paths.py). The console twin is not built here (launcher.spec still makes the portable
# onedir launcher with both exes).
import os

datas = [('assets', 'assets'), ('ui', 'ui')]
# The game folder's own skate 3.exe stamp and default config.ini (tools/make_test_folder.py writes dist-game\ before this build;
# backend/bundled_game.py puts them back into a folder whose gamedata\ is gone).
if os.path.isdir(os.path.join(SPECPATH, 'dist-game')):
    datas.append(('dist-game', 'bundled_game'))

gui = Analysis(['main.py'], pathex=[], binaries=[], datas=datas, hiddenimports=[])
gui_pyz = PYZ(gui.pure)
launcher = EXE(gui_pyz, gui.scripts, gui.binaries, gui.datas, [], name='launcher', console=False, strip=False, upx=True,
               runtime_tmpdir=None, icon='assets/branding/app.ico')
