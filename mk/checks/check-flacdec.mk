#@ skips: linux
CHECKS += check-flacdec
#| the FLAC decoder under a CHD's FLAC hunks matches libFLAC's encoder at every setting (needs
#| Homebrew's `flac`)
