import json
import os
import subprocess
import time


def verdict(comments, head):
    prefix = '<!-- codex-review-state:v1 '
    for comment in reversed(comments):
        if comment['user']['id'] != 199175422 or comment['user']['type'] != 'Bot':
            continue
        for line in comment['body'].splitlines():
            if not line.startswith(prefix):
                continue
            state = json.loads(line[len(prefix):].removesuffix(' -->'))['code_review']
            if state.get('commit_sha') != head or state.get('status') != 'completed':
                return None
            return (state.get('has_any_findings') is False and
                    state.get('has_unresolved_findings') is False)
    return None


def main():
    repo = os.environ['GITHUB_REPOSITORY']
    number = os.environ['PR_NUMBER']
    head = os.environ['HEAD_SHA']
    endpoint = f'repos/{repo}/issues/{number}/comments?per_page=100'
    for _ in range(40):
        pages = json.loads(subprocess.check_output(['gh', 'api', '--paginate', '--slurp', endpoint]))
        result = verdict([c for page in pages for c in page], head)
        if result is True:
            print(head, 'Codex: completed, no findings')
            return
        if result is False:
            raise SystemExit('Codexの指摘を確認してください')
        time.sleep(15)
    raise SystemExit('最新コミットのCodex判定がありません。レビュー後に再実行してください')


if __name__ == '__main__':
    main()
