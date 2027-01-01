"""分野の欠落と検査対象外の実装追加を検出する。"""
from pathlib import Path
import subprocess

files = subprocess.check_output(['git', 'ls-files', '-z']).decode().split('\0')
for name in filter(None, files):
    if name not in {'.github/validate.py', '.github/workflows/ci.yml',
                    '.github/codex_gate.py', '.github/test_codex_gate.py',
                    'nexus/nexus.h', 'nexus/test_nexus.c',
                    'nexus/byte.h', 'nexus/test_byte.c',
                    'nexus/mens.h', 'nexus/flash.h', 'nexus/test_mens.c', 'nexus/anima.c',
                    'imago/imago.h', 'imago/imago.c', 'imago/demo.c',
                    'imago/test_imago.c', 'interpres/interpres.h',
                    'interpres/interpres.c', 'interpres/test_interpres.c',
                    'interpres/test_compile.c', 'interpres/test_io.c',
                    'nucleus/nucleus.h', 'nucleus/test_boot.c',
                    'testa/testa.h', 'testa/test_testa.c', 'anima/main.c'} and not name.endswith('.md'):
        raise SystemExit(f'追加するファイルに対応した検査が必要です: {name}')
    if Path(name).is_symlink() or not Path(name).read_text().strip():
        raise SystemExit(f'無効なファイル: {name}')
text = Path('README.md').read_text()
for area in "Silex Officina Scintilla Nexus Mens Memoria Corpus Sensus Imago Lingua Interpres Anima Nucleus Testa".split():
    if text.count(f'|{area}|') != 1:
        raise SystemExit(f'分野の欠落または重複: {area}')
if 'independent-review' not in Path('AGENTS.md').read_text():
    raise SystemExit('独立レビューの規約が必要です')
print('分野一覧、開発規約、検査対象を確認しました')
