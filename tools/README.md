# Calculus のレビュー依頼

本人のPCで `calculus-review.timer` が約45秒ごとに公開中のPRを確認する。対象は本人が同じリポジトリから `main` に出した、下書きでないPRだけ。依頼は公式Codex宛てのコメントなので、公式ボットの要約では `Manual request` と表示される。自動投稿かどうかはサービスの記録にあるコミットとコメントのURLで確認する。

## 動作確認

```sh
systemctl --user status calculus-review.timer
journalctl --user -u calculus-review.service -n 15
gh pr checks --required
```

GitHub Actionsの必須チェックは、公式ボットが最新コミットを指摘なしと判定するまで合格しない。PCが停止中、または `gh` が別のアカウントを使用中の場合、新しい依頼は保留される。再開時は最新の変更だけを対象にする。チェックが先に時間切れになったら、レビューの完了後に失敗したジョブを再実行する。同じコミットの依頼コメントが残っていれば重複投稿しない。

## 導入と更新

承認済みの `main` で内容を確認してから実行する。PRのコードをPCで自動実行しないように、作業ディレクトリとは別の場所にコピーする。GitHubの認証情報はPCの `gh` が管理し、リポジトリにもGitHub Actionsにも渡さない。

```sh
install -Dm700 tools/request_review.py ~/.local/lib/calculus/request_review.py
install -Dm644 -t ~/.config/systemd/user tools/calculus-review.{service,timer}
systemctl --user daemon-reload
systemctl --user enable --now calculus-review.timer
```

停止する場合は `systemctl --user disable --now calculus-review.timer` を使う。停止してもブランチ保護は維持される。
