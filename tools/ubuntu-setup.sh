#!/bin/bash
# What CI's Linux jobs install (.github/workflows/check.yml, jobs check-linux
# and devices), for a fresh Ubuntu 24.04 machine: a container, a VM, a cloud
# workspace's setup step. Then make native, make check and make
# check-device-compile run there as on CI, check-portal and check-play with
# them: a Chrome on the PATH as the runner has, Playwright's when there is
# none (below). In a container, Chrome's sandbox needs the user namespaces
# Docker's default seccomp profile refuses: tools/merge-train.py runs it under
# that profile with Playwright's rule for them added. Safe to run again: it
# installs only what is missing.
set -euo pipefail

SUDO=
[ "$(id -u)" -eq 0 ] || SUDO=sudo

# check-linux's packages, the devices job's headers, and the tools the
# GitHub runner image has that a plain Ubuntu 24.04 does not. Pillow for the
# image checks is Ubuntu's, python3-pil (10.2), where CI pip-installs PyPI's
# newest: the checks in the suite hold pictures by what they show, not by one
# Pillow's bytes (those that do, check-genhudglyphs and the like, are out of
# it), and need 9.1 or newer; Ubuntu's Python takes no pip install (PEP 668)
PKGS="build-essential pkg-config git file zip unzip xz-utils curl ca-certificates
lsof sqlite3 python3 python3-pip python3-venv python3-pil
libsdl2-dev libsdl2-image-dev libsdl2-ttf-dev libsqlite3-dev liblzma-dev zlib1g-dev
libasound2-dev libcurl4-openssl-dev libssl-dev busybox
libegl-dev libgles-dev libgbm-dev libdrm-dev"

missing=
for p in $PKGS; do
  s=$(dpkg-query -W -f='${Status}' "$p" 2>/dev/null || true)
  [ "$s" = "install ok installed" ] || missing="$missing $p"
done
if [ -n "$missing" ]; then
  echo "ubuntu-setup: installing$missing"
  export DEBIAN_FRONTEND=noninteractive
  $SUDO apt-get update -qq
  # shellcheck disable=SC2086
  $SUDO apt-get install -y -qq $missing
fi

# A Chrome for check-portal and check-play, found as the runner's is:
# tools/readme-shots.py's find_chrome takes the first of these names on the
# PATH. The runner has Google's, which is x86_64 only, and Ubuntu's Chromium
# is a snap, which a container cannot run; Playwright's, pinned, is Google's
# Chrome for Testing for either architecture, with the libraries it needs,
# and goes on the PATH as google-chrome, the runner's name for its own.
# Playwright goes in a venv of its own beside the browser: Ubuntu's Python
# takes no pip install of its own (PEP 668).
PLAYWRIGHT=1.65.3
BROWSERS=/opt/ms-playwright
chrome=
for name in google-chrome google-chrome-stable chromium chromium-browser; do
  chrome=$(command -v "$name") && break
done
if [ -z "$chrome" ]; then
  echo "ubuntu-setup: installing Playwright $PLAYWRIGHT's Chrome for Testing"
  $SUDO python3 -m venv $BROWSERS/venv
  $SUDO $BROWSERS/venv/bin/pip install -q "playwright==$PLAYWRIGHT"
  $SUDO env PLAYWRIGHT_BROWSERS_PATH=$BROWSERS $BROWSERS/venv/bin/playwright install --with-deps --no-shell chromium
  $SUDO chmod -R a+rX $BROWSERS
  exe=$(PLAYWRIGHT_BROWSERS_PATH=$BROWSERS $BROWSERS/venv/bin/python -c '
from playwright.sync_api import sync_playwright
with sync_playwright() as p: print(p.chromium.executable_path)')
  $SUDO ln -sf "$exe" /usr/local/bin/google-chrome
  chrome=/usr/local/bin/google-chrome
fi

echo "ubuntu-setup: ready ($(python3 --version), Pillow $(python3 -c 'import PIL; print(PIL.__version__)'), $("$chrome" --version), $(nproc) cores)"
