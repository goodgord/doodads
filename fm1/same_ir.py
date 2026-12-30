#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""fm1.toml ir_pass: changes nothing. fm1-base's stack check needs a build that goes by way of one."""
import shutil, sys
shutil.copyfile(sys.argv[1], sys.argv[2])
