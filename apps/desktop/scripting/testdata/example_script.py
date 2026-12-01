# SPDX-License-Identifier: GPL-3.0-only
"""Tiny example script for test_vendored.py: declares one trigger and one knob."""
import os
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), os.pardir))
import ws  # noqa: E402

ws.trig("Kick")
ws.knob("Density", 0, 1, 0.5)
ws.start()
