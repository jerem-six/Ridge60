import os
from pathlib import Path
import runpy
import tempfile
import unittest

menu = runpy.run_path(str(Path(__file__).with_name("ridge-console")))

class ConsoleTest(unittest.TestCase):
    def test_bluetooth_playback_only(self):
        paths='/org/bluealsa/hci0/dev_00_11_22_33_44_55/'
        devices=menu['bluetooth'](paths+'a2dpsrc/sink\n'+paths+'a2dpsnk/source')
        self.assertEqual(list(devices.values()),['bluealsa:DEV=00:11:22:33:44:55,PROFILE=a2dp'])

    def test_library(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            games = root / 'games'
            games.mkdir()
            for f in ['Disk One.CHD','game.cue','game.bin','test.elf','art.png']:
                (games/f).touch()
            (root/'ridgeline.elf').symlink_to(games/'test.elf')
            self.assertEqual([p.name for p in menu['games'](root)],
                             ['test.elf','Disk One.CHD','game.cue'])

    def test_events(self):
        rd,wr=os.pipe2(os.O_NONBLOCK)
        try:
            for key in [(3,17,-1),(3,16,1),(1,304,1),(1,304,0),(1,305,1)]:
                os.write(wr,menu['EVENT'].pack(0,0,*key))
            self.assertEqual(menu['events'](rd),['up','right','play',None,'quit'])
            self.assertEqual(menu['events'](rd),[])
        finally:
            os.close(wr)
            os.close(rd)

if __name__=='__main__':
    unittest.main()
