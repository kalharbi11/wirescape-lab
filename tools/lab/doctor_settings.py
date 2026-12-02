# SPDX-License-Identifier: GPL-3.0-only
"""Read-only GitHub workflow-settings checks for Tick Doctor (WR-11a; wiring is #1065).

Expectations are passed in. Nothing happens at import and nothing is written to the repository.
A read the token may not make (HTTP 401/403) prints `UNKNOWN: needs an admin read` and does not fail.
A value that was read and differs from the expectation, or is missing or malformed, is a FAIL.
"""
import gh as ghmod

UNKNOWN_TEXT = "UNKNOWN: needs an admin read"
DENIED = (401, 403)

DEFAULT_EXPECT = {
    "agents_branches": ["main"],  # protected branches only; these are the only permitted branches
    "can_approve_pull_request_reviews": False,
    "fork_pr_approval": "all_external_contributors",
    "required_checks_strict": False,
    "required_lab_verdict": False,
}
KEYS = tuple(DEFAULT_EXPECT)
VERDICT_CONTEXT = "lab/verdict"
_MISSING = object()


def _read(fn):
    """Return (value, None) or (None, ("unknown"|"fail", text))."""
    try:
        return fn(), None
    except ghmod.GitHubError as e:
        if e.status in DENIED:
            return None, ("unknown", UNKNOWN_TEXT)
        return None, ("fail", f"read error HTTP {e.status}")


def _bool(d, key):
    v = d.get(key, _MISSING) if isinstance(d, dict) else _MISSING
    return v if isinstance(v, bool) else _MISSING


def _line(label, ok, actual, expected):
    return ("pass" if ok else "fail", f"{'PASS' if ok else 'FAIL'}: {label}: actual {actual!r}, expected {expected!r}")


def _bad(label, err):
    state, text = err
    if state == "unknown":
        return (state, f"{label}: {text}")
    return (state, f"FAIL: {label}: {text}")


def _agents(gh, want):
    label = "agents environment deployment branches"
    env, err = _read(lambda: gh.get("/repos/{repo}/environments/agents"))
    if err:
        return _bad(label, err)
    pol = env.get("deployment_branch_policy", _MISSING) if isinstance(env, dict) else _MISSING
    protected = _bool(pol, "protected_branches")
    if protected is _MISSING:
        return ("fail", f"FAIL: {label}: actual missing or no protected-branches policy, expected protected branches only {sorted(want)!r}")
    names, err = _read(lambda: gh.get_all("/repos/{repo}/branches", protected="true"))
    if err:
        return _bad(label, err)
    try:
        got = sorted(b["name"] for b in names)
    except (TypeError, KeyError):
        return ("fail", f"FAIL: {label}: actual malformed branch list, expected {sorted(want)!r}")
    ok = protected is True and got == sorted(want)
    return _line(label, ok, {"protected_branches_only": protected, "branches": got},
                 {"protected_branches_only": True, "branches": sorted(want)})


def _simple(gh, path, field, label, want, kind):
    data, err = _read(lambda: gh.get(path))
    if err:
        return _bad(label, err)
    if kind == "bool":
        v = _bool(data, field)
    else:
        v = data.get(field, _MISSING) if isinstance(data, dict) else _MISSING
        if not isinstance(v, str):
            v = _MISSING
    if v is _MISSING:
        return ("fail", f"FAIL: {label}: actual missing or malformed {field!r}, expected {want!r}")
    return _line(label, v == want, v, want)


def _required(gh, expect):
    """Two lines from one response: strict, and lab/verdict among the required contexts."""
    ls, lv = "required status checks strict", "required lab/verdict"
    data, err = _read(lambda: gh.get("/repos/{repo}/branches/main/protection/required_status_checks"))
    if err:
        return _bad(ls, err), _bad(lv, err)
    if not isinstance(data, dict):
        return (("fail", f"FAIL: {ls}: malformed response, expected {expect['required_checks_strict']!r}"),
                ("fail", f"FAIL: {lv}: malformed response, expected {expect['required_lab_verdict']!r}"))
    strict = _bool(data, "strict")
    out = [("fail", f"FAIL: {ls}: actual missing or malformed 'strict', expected {expect['required_checks_strict']!r}")
           if strict is _MISSING else _line(ls, strict == expect["required_checks_strict"], strict, expect["required_checks_strict"])]
    contexts, checks = data.get("contexts", _MISSING), data.get("checks", _MISSING)
    if (not isinstance(contexts, list) or not all(isinstance(c, str) for c in contexts)
            or not isinstance(checks, list)
            or not all(isinstance(c, dict) and isinstance(c.get("context"), str) for c in checks)):
        out.append(("fail", f"FAIL: {lv}: actual missing or malformed 'contexts'/'checks', expected {expect['required_lab_verdict']!r}"))
    else:
        present = VERDICT_CONTEXT in contexts or any(c.get("context") == VERDICT_CONTEXT for c in checks)
        out.append(_line(lv, present == expect["required_lab_verdict"], present, expect["required_lab_verdict"]))
    return tuple(out)


def check_settings(gh, expect):
    """Return a list of (state, line) with state pass|fail|unknown, in a fixed order of five lines."""
    missing = [k for k in KEYS if k not in expect]
    if missing:
        raise KeyError(f"doctor_expect lacks {missing}")
    res = [
        _agents(gh, expect["agents_branches"]),
        _simple(gh, "/repos/{repo}/actions/permissions/workflow", "can_approve_pull_request_reviews",
                "Actions can approve pull request reviews", expect["can_approve_pull_request_reviews"], "bool"),
        _simple(gh, "/repos/{repo}/actions/permissions/fork-pr-contributor-approval", "approval_policy",
                "fork PR approval", expect["fork_pr_approval"], "str"),
    ]
    res.extend(_required(gh, expect))
    return res


def run_checks(gh, expect, out=print):
    """Print one line per expectation; return the number of FAILs (UNKNOWN does not count)."""
    results = check_settings(gh, expect)
    for _, line in results:
        out(line)
    return sum(1 for s, _ in results if s == "fail")
