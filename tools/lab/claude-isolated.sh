#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-only
# Run from the model's work tree using only user and launcher settings.
exec "$HOME/.local/bin/claude" \
  --setting-sources user \
  --settings '{"disableAllHooks":true}' \
  --strict-mcp-config \
  "$@"
