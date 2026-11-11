"""Synthetic bundle checks: paths, byte preservation, corruption and conflicts."""
import argparse
from pathlib import Path
import tempfile
import types
import unittest
from unittest.mock import patch
import zipfile
import private_build_bundle as bundle


class BundleTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.base = Path(self.temp.name)
        self.source = self.base/'source'
        self.target = self.base/'target'
        for name in bundle.GENERATED:
            self.put(self.source/'src/generated'/name, b'generated fixture\n')
        for name in bundle.RUNTIME:
            self.put(self.source/'private'/name, b'runtime fixture\x00')
        self.put(self.source/'work/retail-ui/core_menu.apt', b'menu')
        self.put(self.source/'private/University.skate', b'converted map: not exported')
        self.put(self.source/bundle.LUA/'src/lua.h', b'/* lua */')
        self.put(self.base/'image', b'image')
        self.put(self.base/'joystick/skater.pat', b'joystick')
        for name in bundle.GAME_DATA:
            self.put(self.base/'data'/name, b'owned fixture')
        for name in ['content/worldDIST_University.big', 'content/proxyUniversity_100_Proxy.big',
                     'content/global_locators/BAM/x.rx2', 'content/world/AssetList_AdInventory.bin']:
            self.put(self.base/'data'/name, b'owned world')
        self.put(self.base/'dlc/ABC123/play_00000000.big', b'owned dlc')
        self.put(self.base/'dlc/ABC123/spa.bin', b'not a pack')
        self.archive = self.base/'private/inputs.zip'
        args = argparse.Namespace(repo=self.source,zip=self.archive,dlc=self.base/'dlc',
            exe_image=self.base/'image',joystick=self.base/'joystick',game_data=self.base/'data')
        with patch.object(bundle.subprocess,'run',return_value=types.SimpleNamespace(stdout='fixture-commit\n')):
            bundle.export(args)

    def tearDown(self): self.temp.cleanup()
    @staticmethod
    def put(path,data):
        path.parent.mkdir(parents=True,exist_ok=True);path.write_bytes(data)
    def install(self, archive=None):
        bundle.import_bundle(argparse.Namespace(repo=self.target,zip=archive or self.archive,replace=False))

    def test_roundtrip_and_idempotent_import(self):
        self.install();self.install()
        self.assertFalse((self.target/'private/University.skate').exists())  # converted maps are no longer inputs
        self.assertEqual((self.target/'private/game-data/content/worldDIST_University.big').read_bytes(),b'owned world')
        self.assertEqual((self.target/'private/game-data/big/fedynamic.big').read_bytes(),b'owned fixture')
        self.assertEqual((self.target/'private/game-data/dlc/ABC123/play_00000000.big').read_bytes(),b'owned dlc')
        self.assertFalse((self.target/'private/game-data/dlc/ABC123/spa.bin').exists())
        self.assertEqual((self.target/'src/generated/world_native.glsl').read_bytes(),b'generated fixture\n')

    def test_path_validation(self):
        for name in ['../private/x','/private/x','C:/private/x','private/../README.md',
                     '.git/config','src/main.cpp','private//x','private\\x','']:
            with self.subTest(name=name),self.assertRaises(ValueError):bundle.safe_name(name)

    def test_conflict_checked_before_any_writes(self):
        existing=self.target/'private/board-v4.s3deck';self.put(existing,b'my work')
        with self.assertRaisesRegex(ValueError,'Existing different'):self.install()
        self.assertEqual(existing.read_bytes(),b'my work')
        self.assertFalse((self.target/'src/generated').exists())

    def test_corruption_checked_before_any_writes(self):
        bad=self.base/'bad.zip'
        with zipfile.ZipFile(self.archive) as source,zipfile.ZipFile(bad,'w') as target:
            for name in source.namelist():
                data=source.read(name)
                target.writestr(name,b'bad' if name=='private/game-data/content/worldDIST_University.big' else data)
        with self.assertRaisesRegex(ValueError,'mismatch'):self.install(bad)
        self.assertFalse(self.target.exists())

    def test_undocumented_zip_member_rejected(self):
        with zipfile.ZipFile(self.archive,'a') as z:z.writestr('README.md',b'overwrite')
        with self.assertRaisesRegex(ValueError,'manifest'):self.install()
        self.assertFalse(self.target.exists())

if __name__=='__main__':unittest.main()
