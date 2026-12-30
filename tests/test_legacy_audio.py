"""Check SA1 effect keys, original cue assignments and locally decoded stereo files."""
from pathlib import Path
import sys
import unittest
import wave

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
import legacy_audio as legacy
from loadout_audio import tagged


CONTENT = legacy.level.DEFAULT_MAP.parents[2]
STYLES = CONTENT / 'SA-RE/SA2_Snd/Snd_Styleset'
ARCHETYPES = CONTENT / 'SA-RE/Archetypes/AT_Original'
OUT = ROOT / 'build/assets/audio'


class LegacyAudioTests(unittest.TestCase):
    def test_mixer_keys(self):
        keys = [key for _, _, group in legacy.cues() for key in group]
        expected = {'shot', 'near', 'mp5-shot', 'mp5-near', 'usp-shot', 'usp-near', 'knife-slash', 'knife-stab'}
        expected.update(('cm901-shot', 'cm901-near'))
        expected.update(f'{event}{variant}' for event in ('hurt', 'hit', 'kill', 'knife-hit')
                        for variant in (1, 2))
        expected.update(f'step{surface}{variant}' for variant in (0, 1)
                        for surface in ('Clay', 'Glass', 'Metal', 'Snow', 'Stone', 'Water', 'Wood'))
        for prefix in ('', 'female-'):
            expected.update(f'{prefix}{count}Kill' for count in range(2, 9))
            expected.update(prefix + key for key in ('6Kill-alt', '7Kill-alt', 'Headshot', 'Knifeshot'))
        self.assertCountEqual(keys, expected)

    @unittest.skipUnless(ARCHETYPES.is_dir(), 'Extract the supplied archetypes first')
    def test_archetype_cues(self):
        actual = {key: f'SA2_Styleset_{bank}_{cue}_Cue'
                  for bank, cue, group in legacy.cues() for key in group}
        for name, weapon, remote, first, third in (
                ('M4A1', 127, 129, 'shot', 'near'), ('USP45', 25, 27, 'usp-shot', 'usp-near'),
                ('MP5', 119, 121, 'mp5-shot', 'mp5-near'),
                ('CM901', 94, 97, 'cm901-shot', 'cm901-near'),
                ('Gurkha', 23, 25, 'knife-slash', 'knife-slash')):
            p = legacy.level.Package(ARCHETYPES / 'Weapons' / f'SA2Weapon_{name}.upk')
            fire = tagged(p, weapon, 'FireAnimData', array=True)
            attachment = p.properties(remote)[0]
            self.assertEqual(actual[first], p.imports[fire[0]['SoundSA1Style']].name)
            self.assertEqual(actual[third], p.imports[attachment['FireSound3PSA1Style']].name)
            if name == 'Gurkha':
                self.assertEqual(actual['knife-stab'], p.imports[fire[1]['SoundSA1Style']].name)
                self.assertEqual(actual['knife-stab'], p.imports[attachment['FireSound3PSA1Style[1]']].name)

        for sex, index in [('Male', 2), ('Female', 1)]:
            p = legacy.level.Package(ARCHETYPES / 'Sound' / f'SA2PawnSoundGroup_Basic_{sex}.upk')
            for item in tagged(p, index, 'FootstepSounds', array=True):
                material = item['MaterialType']
                if material in ('Ice', 'Flesh'):
                    self.assertFalse(item['SoundSA1Style'])
                    continue
                surface = {'Fabric': 'Stone', 'Plastic': 'Stone', 'Rubber': 'Stone',
                           'StagnantWater': 'Water'}.get(material, material)
                self.assertEqual(actual[f'step{surface}0'], p.imports[item['SoundSA1Style']].name)

        voice = legacy.level.Package(ARCHETYPES / 'Sound/SA2PawnKillVoice.upk')
        for index, prefix in [(1, 'female-'), (2, 'female-'), (3, ''), (4, '')]:
            props = voice.properties(index)[0]
            cues = {voice.imports[val].name for key, val in props.items() if key.endswith('_SA1Style')
                    and val and voice.imports[val].name.startswith('SA2_Styleset_')}
            self.assertEqual(cues, {name for key, name in actual.items()
                                    if name.startswith('SA2_Styleset_UI_')
                                    and key.startswith('female-') == bool(prefix)})

    @unittest.skipUnless((OUT / 'legacy.txt').exists() and STYLES.is_dir(),
                         'Build from local packages with python3 tools/legacy_audio.py first')
    def test_manifest_and_pcm(self):
        rows = [row.split() for row in (OUT / 'legacy.txt').read_text(encoding='ascii').splitlines()]
        sources = list(legacy.sources(CONTENT))
        self.assertEqual(rows, [[key, bank.stem, name] for key, bank, name in sources])
        self.assertEqual(len({(bank, name) for _, bank, name in rows}), 54)
        for key, bank, name in sources:
            with self.subTest(key=key), wave.open(str(OUT / (key + '.wav')), 'rb') as clip:
                self.assertEqual((clip.getnchannels(), clip.getsampwidth(), clip.getframerate()),
                                 (2, 2, 44100))
                index, = [i for i, e in bank.exports.items() if e.name == name and e.kind == 'SoundNodeWave']
                expected = bank.properties(index)[0]['Duration']
                self.assertAlmostEqual(clip.getnframes() / 44100, expected, delta=.03)
                pcm = np.frombuffer(clip.readframes(clip.getnframes()), '<i2').reshape(-1, 2)
                self.assertEqual(len(pcm), clip.getnframes())
                self.assertTrue(pcm.any(axis=0).all())


if __name__ == '__main__':
    unittest.main()
