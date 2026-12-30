import json
import runpy
import unittest
from pathlib import Path


class GateTest(unittest.TestCase):
    def test_verdict(self):
        verdict = runpy.run_path(str(Path(__file__).with_name('codex_gate.py')))['verdict']
        state = dict(commit_sha='head', status='completed', has_any_findings=False,
                     has_unresolved_findings=False)
        bot = dict(id=199175422, type='Bot')

        def check(user=bot, **changes):
            payload = json.dumps({'code_review': state | changes})
            body = '<!-- codex-review-state:v1 ' + payload + ' -->'
            return verdict([{'user': user, 'body': body}], 'head')

        self.assertIs(check(), True)
        self.assertIsNone(check(dict(bot, id=0)))
        self.assertIsNone(check(dict(bot, type='User')))
        self.assertIsNone(check(commit_sha='old'))
        self.assertIsNone(check(status='running'))
        self.assertIsNone(verdict([], 'head'))
        self.assertIs(check(has_any_findings=True), False)
        self.assertIs(check(has_unresolved_findings=True), False)
        self.assertIs(check(has_any_findings=None), False)
        self.assertIs(check(has_unresolved_findings=0), False)


if __name__ == '__main__':
    unittest.main()
