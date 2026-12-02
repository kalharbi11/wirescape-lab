# SPDX-License-Identifier: GPL-3.0-only
import os
import sys
import unittest
from unittest import mock

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import gh as ghmod  # noqa: E402

TOKEN = "s3cr3t-token"


def fake(total, per=100, key=None, seen=None):
    """A _request fake serving `total` items in pages of `per`, with Link headers."""
    def request(self, method, url):
        if seen is not None:
            seen.append(url)
        import re
        m = re.search(r"[?&]page=(\d+)", url)
        k = int(m.group(1)) if m else 1
        lo, hi = (k - 1) * per, min(k * per, total)
        body = list(range(lo, hi))
        link = f'<https://api.github.com/x?page={k + 1}>; rel="next"' if hi < total else ""
        return ({key: body} if key else body), {"Link": link}
    return request


def client():
    return ghmod.GitHub(token=TOKEN, repo="o/r")


class GetAllCapTest(unittest.TestCase):
    def test_exact_cap_without_next_returns_all(self):
        with mock.patch.object(ghmod.GitHub, "_request", fake(1000)):
            self.assertEqual(len(client().get_all("/x")), 1000)

    def test_over_cap_raises_truncated_read(self):
        with mock.patch.object(ghmod.GitHub, "_request", fake(1500)):
            with self.assertRaises(ghmod.TruncatedRead) as cm:
                client().get_all("/x?a=b")
        msg = str(cm.exception)
        self.assertIn("/x", msg)
        self.assertIn("1000", msg)
        self.assertNotIn(TOKEN, msg)
        self.assertNotIn("a=b", msg)
        self.assertEqual(cm.exception.status, 0)

    def test_exact_cap_with_next_pending_raises(self):
        with mock.patch.object(ghmod.GitHub, "_request", fake(1001)):
            with self.assertRaises(ghmod.TruncatedRead):
                client().get_all("/x")

    def test_truncate_true_keeps_todays_cut(self):
        with mock.patch.object(ghmod.GitHub, "_request", fake(1500)):
            self.assertEqual(client().get_all("/x", truncate=True), list(range(1000)))

    def test_explicit_max_items_is_honoured(self):
        with mock.patch.object(ghmod.GitHub, "_request", fake(2500)):
            self.assertEqual(len(client().get_all("/x", max_items=3000)), 2500)
        with mock.patch.object(ghmod.GitHub, "_request", fake(3500)):
            with self.assertRaises(ghmod.TruncatedRead):
                client().get_all("/x", max_items=3000)

    def test_truncated_read_is_a_github_error(self):
        self.assertTrue(issubclass(ghmod.TruncatedRead, ghmod.GitHubError))
        with mock.patch.object(ghmod.GitHub, "_request", fake(1500)):
            with self.assertRaises(ghmod.GitHubError):
                client().get_all("/x")

    def test_dict_pages_are_unwrapped(self):
        with mock.patch.object(ghmod.GitHub, "_request", fake(250, key="workflow_runs")):
            self.assertEqual(len(client().get_all("/x")), 250)

    def test_truncate_is_not_sent_as_a_query_parameter(self):
        seen = []
        with mock.patch.object(ghmod.GitHub, "_request", fake(1500, seen=seen)):
            client().get_all("/x", truncate=True)
        self.assertTrue(seen)
        self.assertFalse(any("truncate" in u for u in seen))

    def test_short_list_unchanged(self):
        with mock.patch.object(ghmod.GitHub, "_request", fake(42)):
            self.assertEqual(client().get_all("/x"), list(range(42)))


if __name__ == "__main__":
    unittest.main()
