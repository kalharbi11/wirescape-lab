# SPDX-License-Identifier: GPL-3.0-only
import io
import os
import sys
import urllib.error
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


class _Resp:
    headers = {}

    def __init__(self, raw=b'{"ok": 1}'):
        self.raw = raw

    def read(self):
        return self.raw

    def __enter__(self):
        return self

    def __exit__(self, *a):
        return False


def http_error(code):
    return urllib.error.HTTPError("https://api.github.com/x", code, "m", {}, io.BytesIO(b"body"))


class RetryTest(unittest.TestCase):
    def run_with(self, effects, call):
        with mock.patch.object(ghmod.urllib.request, "urlopen", side_effect=effects) as uo, \
                mock.patch.object(ghmod.time, "sleep") as sl:
            try:
                result = call(client())
            except ghmod.GitHubError as e:
                result = e
        return result, uo.call_count, [c.args[0] for c in sl.call_args_list]

    def test_get_fails_twice_then_succeeds(self):
        fx = [urllib.error.URLError("dropped"), ConnectionResetError(), _Resp()]
        r, calls, sleeps = self.run_with(fx, lambda c: c.get("/x"))
        self.assertEqual(r, {"ok": 1})
        self.assertEqual((calls, sleeps), (3, [1, 3]))

    def test_get_retries_502(self):
        r, calls, _ = self.run_with([http_error(502), _Resp()], lambda c: c.get("/x"))
        self.assertEqual((r, calls), ({"ok": 1}, 2))

    def test_post_500_is_not_retried(self):
        r, calls, _ = self.run_with([http_error(500), _Resp()], lambda c: c.post("/x", {}))
        self.assertIsInstance(r, ghmod.GitHubError)
        self.assertEqual((r.status, calls), (500, 1))

    def test_post_503_is_not_retried(self):
        r, calls, _ = self.run_with([http_error(503), _Resp()], lambda c: c.post("/x", {}))
        self.assertEqual((r.status, calls), (503, 1))

    def test_post_retried_on_connection_refused(self):
        fx = [urllib.error.URLError(ConnectionRefusedError()), _Resp()]
        r, calls, _ = self.run_with(fx, lambda c: c.post("/x", {}))
        self.assertEqual((r, calls), ({"ok": 1}, 2))

    def test_post_timeout_is_not_retried(self):
        r, calls, sleeps = self.run_with([TimeoutError("t"), _Resp()], lambda c: c.post("/x", {}))
        self.assertIsInstance(r, ghmod.GitHubError)
        self.assertEqual((r.status, calls, sleeps), (0, 1, []))

    def test_post_remote_disconnected_is_not_retried(self):
        fx = [ghmod.http.client.RemoteDisconnected("gone"), _Resp()]
        r, calls, sleeps = self.run_with(fx, lambda c: c.post("/x", {}))
        self.assertIsInstance(r, ghmod.GitHubError)
        self.assertEqual((r.status, calls, sleeps), (0, 1, []))

    def test_404_raises_at_once(self):
        r, calls, sleeps = self.run_with([http_error(404), _Resp()], lambda c: c.get("/x"))
        self.assertEqual((r.status, calls, sleeps), (404, 1, []))

    def test_timeout_three_times_raises_naming_path(self):
        r, calls, _ = self.run_with([TimeoutError("t")] * 3, lambda c: c.get("/x/y?q=1"))
        self.assertIsInstance(r, ghmod.GitHubError)
        self.assertIn("/x/y", str(r))
        self.assertNotIn("q=1", str(r))
        self.assertEqual(calls, 3)

    def test_remote_disconnected_is_retried(self):
        fx = [ghmod.http.client.RemoteDisconnected("gone"), _Resp()]
        r, calls, _ = self.run_with(fx, lambda c: c.get("/x"))
        self.assertEqual((r, calls), ({"ok": 1}, 2))


if __name__ == "__main__":
    unittest.main()
