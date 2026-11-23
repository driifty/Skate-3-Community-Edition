# -*- mode: python ; coding: utf-8 -*-
from PyInstaller.utils.hooks import collect_data_files

datas = [('assets', 'assets'), ('ui', 'ui')]
hiddenimports = []

gui = Analysis(['main.py'], pathex=[], binaries=[], datas=datas, hiddenimports=hiddenimports)
cli = Analysis(['cli.py'], pathex=[], binaries=[], datas=datas, hiddenimports=hiddenimports)
MERGE((gui, 'Skate3CommunityEdition', 'Skate3CommunityEdition'), (cli, 'Skate3CommunityEditionConsole', 'Skate3CommunityEditionConsole'))

gui_pyz = PYZ(gui.pure)
cli_pyz = PYZ(cli.pure)
gui_exe = EXE(gui_pyz, gui.scripts, [], exclude_binaries=True, name='Skate3CommunityEdition', console=False, icon='assets/branding/app.ico')
cli_exe = EXE(cli_pyz, cli.scripts, [], exclude_binaries=True, name='Skate3CommunityEditionConsole', console=True, icon='assets/branding/app.ico')
coll = COLLECT(gui_exe, cli_exe, gui.binaries, gui.datas, cli.binaries, cli.datas, strip=False, upx=True, name='Skate3CommunityEdition')

