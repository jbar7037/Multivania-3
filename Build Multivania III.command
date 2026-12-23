#!/bin/bash
# Multivania III. Copyright (C) 2026 the Multivania contributors.
# SPDX-License-Identifier: GPL-3.0-or-later (see LICENSE). This program comes with ABSOLUTELY NO WARRANTY.
# Double-click in Finder to build Multivania III.app from rom/cv3.nes and open it.
cd "$(dirname "$0")"
./build.sh 2>&1 | tee build.log
if [ -d "Multivania III.app" ]; then open "Multivania III.app"; fi
