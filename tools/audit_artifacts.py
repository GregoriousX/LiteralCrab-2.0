"""Read-only checks for the source distribution and user documentation."""
from pathlib import Path
import configparser
import re
import sys
from zipfile import ZipFile

root = Path(__file__).resolve().parents[1]
documents = [root / 'README.md'] + [root / 'docs' / name for name in (
    'graphics-settings.md', 'character-freedom.md', 'modding.md', 'custom-characters.md',
    'custom-characters-reference.md', 'character-sources.md',
    'toybox-limits.md', 'toyboxes.md', 'configuration.md', 'draw-distance.md',
    'di1-compatibility.md', 'faq.md', 'performance.md', 'troubleshooting.md')]
release_files = {'LiteralCrab.asi', 'LiteralCrab.ini', 'README.md', 'LICENSE', 'NOTICE.txt'}
for path in documents:
    release_files.add(path.relative_to(root).as_posix())
    text = path.read_text(encoding='utf-8')
    assert text.startswith('# '), path
    assert not re.search(r'(?<![A-Za-z])[A-Za-z]:[\\/]|AppData|ava-games|WII_U', text), path
    for target in re.findall(r'\]\(([^)]+)\)', text):
        if '://' in target:
            continue
        name, _, anchor = target.partition('#')
        destination = path.parent / name if name else path
        assert destination.is_file(), (path, target)
        release_files.add(destination.resolve().relative_to(root).as_posix())
        if anchor:
            headings = re.findall(r'^#+ (.+)$', destination.read_text(encoding='utf-8'), re.M)
            ids = {re.sub(r'[^\w -]', '', h.lower()).replace(' ', '-') for h in headings}
            assert anchor in ids, (path, target)

ini = configparser.ConfigParser()
ini.optionxform = str
ini.read(root / 'LiteralCrab.ini', encoding='utf-8')
guide = (root / 'docs/configuration.md').read_text(encoding='utf-8')
for section in ini.sections():
    table = guide.split(f'## {section}\n', 1)[1].split('\n## ', 1)[0]
    for key, value in ini[section].items():
        default = f'`{value}`' if value else 'empty / puste'
        assert f'| `{key}` | {default} |' in table, (section, key, value)
assert ini['Camera']['ReturnDelay'] == 'default'
assert ini['Controller']['SwapXY'] == '0'
assert ini['Gameplay']['CharactersInAnyPlayset'] == '0'
assert ini['Gameplay']['UnlockSkillsKey'] == 'off'
assert ini['Startup']['SkipEmptyControllerSearch'] == '1'
assert ini['ToyBoxes']['Enabled'] == '0' and ini['ToyBoxes']['Servers'] == ''
assert ini['ToyBox']['LimitScale'] == '1'
readme = documents[0].read_text(encoding='utf-8')
assert 'github.com/LucasLhomme/CrabeLoader' in readme and '(NOTICE.txt)' in readme
assert 'CrabeLoader' in (root / 'NOTICE.txt').read_text(encoding='utf-8')
for name in ('CMakeLists.txt', 'tests/signatures.cpp', 'tests/character_particles.cpp'):
    assert not re.search(r'(?<![A-Za-z])[A-Za-z]:[\\/]', (root / name).read_text(encoding='utf-8')), name
for name in ('mod_index', 'asset_mods', 'lua_mods', 'toyboxes', 'toybox_share'):
    text = (root / f'tests/{name}.cpp').read_text(encoding='utf-8')
    assert 'GetTempPath' not in text and 'remove_all' not in text
    assert 'LITERALCRAB_TEST_ROOT' in text
print('PASS: documentation links, privacy, default settings, attribution and portable test paths')

if len(sys.argv) > 1:
    with ZipFile(sys.argv[1]) as archive:
        files = [entry.filename for entry in archive.infolist() if not entry.is_dir()]
        assert sorted(files) == sorted(release_files), release_files.symmetric_difference(files)
        assert archive.testzip() is None
        for name in release_files - {'LiteralCrab.asi'}:
            assert archive.read(name) == (root / name).read_bytes(), name
        print('PASS: release ZIP matches public files and includes every local link target')
