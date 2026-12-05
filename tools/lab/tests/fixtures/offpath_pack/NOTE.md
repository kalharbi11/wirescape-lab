# offpath_pack fixture

Output of the **pre-change** `tools/lab/architect_pack.py` (`git show 833a291:tools/lab/architect_pack.py`,
the base of #1235; `git diff 833a291 origin/main -- tools/lab/architect_pack.py` was empty), run through
`tools/lab/tests/offpath_harness.py` `run()` for the roles `architect` and `lead`: fake GitHub data (a
labelled issue, a labelled PR with its task issue, the board with state, the codex and ledger issues),
fixed clock 2026-12-02T12:00Z, `--work /fixture/work`, `lead.enabled` and `surfaces.enabled` off. The
temp output directory in `prompt.md` is written as `<OUT>`. `FILES.json` is the file list.

Never regenerate from the changed code. To regenerate: load the old file with `importlib` from a path
outside the repo and call `offpath_harness.dump(offpath_harness.run(module, role), dest)`.
Exception (A242, 2026-12-03): the close_issue op line in both READMEs was updated by hand to the #1368 text; every other byte is still the pre-change output.
Exception (A245, 2026-12-04): the `report_attention`, `dispatch` and `ack_urgent` op lines (architect) and the `report_attention` line (lead) were added by hand after the `set_flag` line, byte for byte as #1384 (WH3) writes them; every other byte is unchanged.
Exception (A245 amended, 2026-12-04): the comment-prefix rule line ("Bodies are capped ... Comments must not start with ...") in both READMEs was updated by hand to the `PREFIX_RULE` text of #1400, which adds the 0037 control prefixes; every other byte is unchanged.
Exception (A263, 2026-12-05; same procedure as A245): the create_issue op line in both READMEs was updated by hand to the #1481 text; every other byte is unchanged.
Exception (A266, 2026-12-05; same procedure as A245): the comment headers in architect items/11.md and items/12.md gained `, comment 501` and `, comment 502` by hand, as #1485 renders them; every other byte is unchanged.
