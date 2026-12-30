"""文書のみの初期段階で、分野の欠落と未対応の実装追加を検出する。"""
from pathlib import Path
import subprocess

files = subprocess.check_output(['git', 'ls-files', '-z']).decode().split('\0')
for name in filter(None, files):
    if name not in {'.github/validate.py', '.github/workflows/ci.yml',
                    '.github/codex_gate.py', '.github/test_codex_gate.py',
                    'tools/request_review.py', 'tools/test_request_review.py',
                    'tools/calculus-review.service', 'tools/calculus-review.timer'} and not name.endswith('.md'):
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
