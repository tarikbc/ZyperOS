#!/bin/bash
# SPDX-License-Identifier: MIT
#
# A port's patch script, run by ZyperOS: bash is about to read it ($0), from
# PortMaster's patch window (utils/patcher), and read port-env.sh first,
# which sends it here. The window shows each line the script says and waits
# for one, "Patching process failed!"; when the script ends without it, the
# window says the patch is complete. So two things are done around it:
#
#   - the runtimes the script names (NAME.squashfs, as every patch script in
#     PortMaster's repository spells them) that are not in PortMaster/libs are
#     downloaded first, with lines in the window. When one does not come, the
#     script does not run, so the game's files stay as they are, and the
#     window says what is missing;
#   - a script that failed says so. 63 ports say "Patching process failed."
#     with a period, which the window takes for nothing, and told the player
#     the patch was complete. Those words with any ending, or an end code
#     that is not 0, become the window's own line. A script with no exit code
#     of its own (18 ports) ends with whatever its last command said, an "rm"
#     that found nothing: there only the words count, or being killed.
#
# The script runs as it always did: its own process, its arguments, its
# input and its errors. BASH_ENV is gone from here on, so nothing it starts
# comes back here.
unset BASH_ENV
if grep -q '\.squashfs' "$0"; then
  python3 -I /mnt/SDCARD/ZyperOS/portmaster/port-runtimes.py patch /roms/ports/PortMaster "$0"
  if [ $? -eq 10 ]; then
    echo "port: said why" >&2
    exit 1
  fi
fi

own=0
grep -v '^[[:space:]]*#' "$0" |
  grep -qE '(^|[^[:alnum:]_])exit[[:space:]]+"?([1-9]|\$)|(^|[;[:space:]])set[[:space:]]+-[a-z]*e' && own=1
end=$'\001zyperos-end '
{
  if [ -x "$0" ]; then "$0" "$@"; else "$BASH" "$0" "$@"; fi
  printf '%s%s\n' "$end" "$?"
} | {
  # Read here, not by awk: some (mawk) wait for a whole block, and the window
  # would show nothing until the script ends
  LC_ALL=C rc=0 said= failed=
  fail() {
    [ -z "$failed" ] || return 0
    failed=1
    [ -n "$said" ] ||
      echo "PATCH_FAIL_MSG:The setup did not finish. Check that all of the game's files are there, then start the port again."
    echo "Patching process failed!"
  }
  while IFS= read -r line || [ -n "$line" ]; do
    if [[ $line == *"$end"* ]]; then
      rc=${line#*"$end"}
      line=${line%%"$end"*}
      [ -n "$line" ] || continue
    fi
    case $line in PATCH_FAIL_MSG:*) said=1 ;; esac
    case $line in
    *"Patching process failed"*) fail ;;
    *) printf '%s\n' "$line" ;;
    esac
  done
  if [ "$rc" -ge 126 ] || { [ "$rc" -ne 0 ] && [ "$own" = 1 ]; }; then fail; fi
  # The player has read why in the window: the log says so, last
  [ -z "$failed" ] || printf 'port: the patch script failed, its end code %s\nport: said why\n' "$rc" >&2
  exit "$rc"
}
exit
