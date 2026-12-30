import runpy
import unittest
from pathlib import Path


class TestRequest(unittest.TestCase):
    def test_scope(self):
        mod = runpy.run_path(str(Path(__file__).with_name('request_review.py')))
        eligible = mod['eligible']
        head = dict(repo=dict(full_name=mod['REPO']), sha='a'*40)
        pr = dict(user=dict(login=mod['OWNER']), state='open', draft=False,
                  head=head, base=dict(ref='main'))
        self.assertTrue(eligible(pr))
        for change in [dict(draft=True), dict(state='closed'), dict(user=dict(login='other')),
                       dict(head=head | dict(repo=None)), dict(base=dict(ref='other')),
                       dict(head=head | dict(repo=dict(full_name='other/calculus')))]:
            self.assertFalse(eligible(pr | change))

    def test_duplicate(self):
        mod = runpy.run_path(str(Path(__file__).with_name('request_review.py')))
        sent = mod['already_requested']
        msg = dict(user=dict(login=mod['OWNER']), body=mod['message']('a'*40))
        self.assertTrue(sent([msg], 'a'*40))
        self.assertFalse(sent([msg], 'b'*40))
        self.assertFalse(sent([msg | dict(user=dict(login='other'))], 'a'*40))


if __name__ == '__main__':
    unittest.main()
