import runpy
import unittest
from pathlib import Path


class ReviewTest(unittest.TestCase):
    def test_binary_marker(self):
        check = runpy.run_path(str(Path(__file__).with_name('review.py')))['reviewable']
        self.assertTrue(check("+if 'GIT binary patch' in diff:"))
        self.assertFalse(check('diff --git a/a b/a\nGIT binary patch\nliteral 7'))
        self.assertFalse(check(''))

    def test_evidence(self):
        check = runpy.run_path(str(Path(__file__).with_name('review.py')))['grounded']
        diff = '+++ b/main.py\n@@ -1 +1 @@\n-old()\n+    new_value = 3\n'
        self.assertTrue(check(diff, 'new_value = 3'))
        self.assertFalse(check(diff, 'new_value = 4'))
        self.assertFalse(check(diff, '++ b/main.py'))
        self.assertFalse(check(diff, ''))

    def test_gate(self):
        script = Path(__file__).with_name('review.py')
        self.assertTrue(script.exists(), 'レビューの判定処理がない')
        gate = runpy.run_path(str(script))['passed']
        for verdict, reason, end, ok in [
            ('pass', '具体的な根拠', 'stop', True),
            ('block', '不整合あり', 'stop', False),
            ('unknown', '不明', 'stop', False),
            ('pass', ' ', 'stop', False),
            ('pass', '途中', 'length', False),
        ]:
            with self.subTest(verdict=verdict, reason=reason):
                self.assertEqual(gate(verdict, reason, end), ok)


if __name__ == '__main__':
    unittest.main()
