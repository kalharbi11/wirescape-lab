# SPDX-License-Identifier: GPL-3.0-only
"""Thin GitHub REST client (stdlib only). Never logs or prints the token."""
import http.client
import json
import os
import re
import time
import urllib.error
import urllib.parse
import urllib.request
from typing import Any

API = "https://api.github.com"
RETRY_STATUSES = {502, 503, 504}
BACKOFF = (1, 3)  # seconds before retry 1 and 2
_NET_ERRORS = (urllib.error.URLError, TimeoutError, ConnectionResetError, http.client.RemoteDisconnected)
MAX_ITEMS = 1000
_NEXT = re.compile(r'<([^>]+)>;\s*rel="next"')


class GitHubError(Exception):
    def __init__(self, status: int, body: str, method: str = "", path: str = ""):
        super().__init__(f"{method} {path} -> HTTP {status}: {body[:300]}")
        self.status = status
        self.body = body


class TruncatedRead(GitHubError):
    """A list read stopped at its cap while more items exist."""

    def __init__(self, path: str, max_items: int):
        Exception.__init__(self, f"GET {path.split('?')[0]} truncated at {max_items} items "
                                 "(pass truncate=True to accept a cut list)")
        self.status = 0
        self.body = ""


class GitHub:
    def __init__(self, token: str | None = None, repo: str | None = None):
        self._token = token if token is not None else os.environ.get("GH_TOKEN", "")
        self.repo = repo or os.environ.get("GITHUB_REPOSITORY", "")

    def __repr__(self) -> str:  # keep the token out of any traceback or debug print
        return f"GitHub(repo={self.repo!r})"

    def _url(self, path: str, params: dict) -> str:
        url = path if path.startswith("https://") else API + path.replace("{repo}", self.repo)
        if params:
            url += ("&" if "?" in url else "?") + urllib.parse.urlencode(params)
        return url

    def _request(self, method: str, url: str, body: Any = None) -> tuple[Any, dict]:
        data = None if body is None else json.dumps(body).encode()
        headers = {"Accept": "application/vnd.github+json", "X-GitHub-Api-Version": "2022-11-28",
                   "User-Agent": "wirescape-lab-agent"}
        if self._token:
            headers["Authorization"] = "Bearer " + self._token
        if data is not None:
            headers["Content-Type"] = "application/json"
        shown = url.split("?")[0]
        for attempt in range(3):
            req = urllib.request.Request(url, data=data, method=method, headers=headers)
            try:
                with urllib.request.urlopen(req, timeout=60) as resp:
                    raw = resp.read()
                    return (json.loads(raw) if raw.strip() else None), dict(resp.headers)
            except urllib.error.HTTPError as e:
                text = e.read().decode("utf-8", "replace")
                wait = None
                if e.code in RETRY_STATUSES and method == "GET":  # a response arrived: only GET is safe to repeat
                    wait = BACKOFF[min(attempt, len(BACKOFF) - 1)]
                elif e.code == 403 and e.headers.get("Retry-After"):
                    try:
                        wait = min(30, int(e.headers["Retry-After"]))
                    except ValueError:
                        wait = 30
                if wait is None or attempt == 2:
                    raise GitHubError(e.code, text, method, shown) from None
                time.sleep(wait)
            except _NET_ERRORS as e:
                # GET repeats on any network error. Other methods repeat only on URLError, raised before
                # the request was sent (e.g. connection refused); a timeout, reset or disconnect may come
                # after the server acted on it.
                if attempt == 2 or (method != "GET" and not isinstance(e, urllib.error.URLError)):
                    raise GitHubError(0, f"{type(e).__name__}: {e}", method, shown) from None
                time.sleep(BACKOFF[attempt])
        raise AssertionError("unreachable")

    def get(self, path: str, **params) -> Any:
        return self._request("GET", self._url(path, params))[0]

    def get_all(self, path: str, max_items: int = MAX_ITEMS, *, truncate: bool = False, **params) -> list:
        params.setdefault("per_page", 100)
        url, items = self._url(path, params), []
        while url and len(items) < max_items:
            page, headers = self._request("GET", url)
            if isinstance(page, dict):  # e.g. {"total_count": n, "workflow_runs": [...]}
                page = next((v for v in page.values() if isinstance(v, list)), [])
            items.extend(page or [])
            m = _NEXT.search(headers.get("Link", "") or headers.get("link", ""))
            url = m.group(1) if m else None
        if (len(items) > max_items or url) and not truncate:
            raise TruncatedRead(path, max_items)
        return items[:max_items]

    def post(self, path: str, body: Any = None) -> Any:
        return self._request("POST", self._url(path, {}), body)[0]

    def patch(self, path: str, body: Any = None) -> Any:
        return self._request("PATCH", self._url(path, {}), body)[0]

    def put(self, path: str, body: Any = None) -> Any:
        return self._request("PUT", self._url(path, {}), body)[0]

    def delete(self, path: str) -> None:
        self._request("DELETE", self._url(path, {}))


def trusted_logins() -> set[str]:
    owner = os.environ.get("OWNER_LOGIN", "").strip()
    slug = os.environ.get("APP_SLUG", "").strip()
    return {x.lower() for x in (owner, slug + "[bot]" if slug else "") if x}


def is_trusted(login: str | None) -> bool:
    return bool(login) and login.lower() in trusted_logins()
