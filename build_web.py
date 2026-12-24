"""Builds the React app in web/ into data/ before PlatformIO packs the LittleFS image."""

import os
import subprocess

from SCons.Script import COMMAND_LINE_TARGETS

Import("env")  # noqa: F821 (provided by PlatformIO)

FILESYSTEM_TARGETS = {"buildfs", "uploadfs", "uploadfsota"}

# This runs while the script loads, not as a pre-action, because SCons lists the
# files in data/ before any action runs.
if FILESYSTEM_TARGETS & set(COMMAND_LINE_TARGETS):
    web_dir = os.path.join(env.subst("$PROJECT_DIR"), "web")  # noqa: F821
    if not os.path.isdir(os.path.join(web_dir, "node_modules")):
        subprocess.run("npm ci", cwd=web_dir, shell=True, check=True)
    subprocess.run("npm run build", cwd=web_dir, shell=True, check=True)
