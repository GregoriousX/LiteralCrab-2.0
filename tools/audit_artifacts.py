"""Read-only checks for the source distribution and user documentation."""
from pathlib import Path
import configparser
import re

root = Path(__file__).resolve().parents[1]
documents = [root / 'README.md'] + [root / 'docs' / name for name in (
    'graphics-settings.md', 'character-freedom.md', 'modding.md', 'custom-characters.md',
    'toybox-limits.md', 'toyboxes.md')]
for path in documents:
    text = path.read_text(encoding='utf-8')
    assert text.startswith('# '), path
    assert not re.search(r'(?<![A-Za-z])[A-Za-z]:[\\/]|AppData|ava-games|WII_U', text), path
    for target in re.findall(r'\]\(([^)]+)\)', text):
        if '://' in target or target.startswith('#'):
            continue
        target = target.split('#', 1)[0]
        assert (path.parent / target).is_file(), (path, target)

ini = configparser.ConfigParser()
ini.read(root / 'LiteralCrab.ini', encoding='utf-8')
assert ini['Camera']['ReturnDelay'] == 'default'
assert ini['Controller']['SwapXY'] == '0'
assert ini['Gameplay']['CharactersInAnyPlayset'] == '0'
assert ini['Gameplay']['UnlockSkillsKey'] == 'off'
assert ini['Startup']['SkipEmptyControllerSearch'] == '1'
assert ini['ToyBoxes']['Enabled'] == '0' and ini['ToyBoxes']['Servers'] == ''
assert ini['ToyBox']['LimitScale'] == '1'
assert 'Lucas Lhomme' in documents[0].read_text(encoding='utf-8')
for name in ('CMakeLists.txt', 'tests/signatures.cpp', 'tests/character_particles.cpp'):
    assert not re.search(r'(?<![A-Za-z])[A-Za-z]:[\\/]', (root / name).read_text(encoding='utf-8')), name
for name in ('mod_index', 'asset_mods', 'lua_mods', 'toyboxes', 'toybox_share'):
    text = (root / f'tests/{name}.cpp').read_text(encoding='utf-8')
    assert 'GetTempPath' not in text and 'remove_all' not in text
    assert 'LITERALCRAB_TEST_ROOT' in text
print('PASS: documentation links, privacy, default settings, attribution and portable test paths')
