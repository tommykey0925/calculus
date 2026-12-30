"""本人のPCからCalculusの本人作成PRだけにレビューを依頼する。"""
import json
import re
import subprocess

OWNER = 'tommykey0925'
REPO = OWNER + '/calculus'
ROOT = 'repos/' + REPO


def api(endpoint, *args):
    return json.loads(subprocess.check_output(
        ['gh', 'api', '--hostname', 'github.com', endpoint, *args], timeout=25))


def pages(endpoint):
    return [item for page in api(endpoint, '--paginate', '--slurp') for item in page]


def eligible(pr):
    return (pr['state'] == 'open' and pr['draft'] is False and pr['base']['ref'] == 'main'
            and pr['user']['login'] == OWNER
            and (pr['head']['repo'] or {}).get('full_name') == REPO
            and bool(re.fullmatch('[0-9a-f]{40}', pr['head']['sha'])))


def message(sha):
    return '@codex review\n\n<!-- calculus-review:' + sha + ' -->'


def already_requested(comments, sha):
    for comment in comments:
        if comment['user']['login'] == OWNER and comment['body'] == message(sha):
            return True
        if comment['user'].get('id') != 199175422:
            continue
        for line in comment['body'].splitlines():
            prefix = '<!-- codex-review-state:v1 '
            if line.startswith(prefix):
                state = json.loads(line[len(prefix):].removesuffix(' -->'))['code_review']
                if state.get('commit_sha') == sha and state.get('status') in ('running', 'completed'):
                    return True
    return False


def main():
    for pr in pages(ROOT + '/pulls?state=open&base=main&per_page=100'):
        if not eligible(pr):
            continue
        number = int(pr['number'])
        sha = pr['head']['sha']
        path = f'{ROOT}/issues/{number}/comments'
        if already_requested(pages(path + '?per_page=100'), sha):
            continue
        current = api(f'{ROOT}/pulls/{number}')
        if not eligible(current) or current['head']['sha'] != sha:
            continue
        if api('user')['login'] != OWNER:
            raise SystemExit('個人アカウント以外では依頼しません')
        result = api(path, '-f', 'body=' + message(sha))
        saved = api(f"{ROOT}/issues/comments/{int(result['id'])}")
        if saved['body'] != message(sha) or saved['user']['login'] != OWNER:
            raise SystemExit('投稿の確認に失敗しました')
        print(sha, saved['html_url'])


if __name__ == '__main__':
    main()
