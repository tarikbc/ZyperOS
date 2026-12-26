CHECKS += check-update
#| System Update end to end (the handheld's `sync` stood in, each call written down with what the
#| card's folders hold, so apply.sh's syncs are held to their places: before the switch's renames
#| and after them, after a step back and after a version that did not start): two fake releases packed and signed with a throwaway key, check,
#| download, a cut download resumed, refused lists and packs, the boot switch and its step back,
#| Roll Back to the other system slot with the folder: back with it when it is that system's own,
#| kept when it runs there (its MIN-SYSTEM), refused with the reason otherwise; the logs Report a Bug saved
#| at the card's top before the folder goes back; a start on the other
#| slot for one time (`zyperos.once=1`), as this one's files were not read, loses no step back,
#| switches no folder, counts no trial and is in the log, and the third without a confirm of its
#| own gives the slot up; a folder's step back names its system, so it goes in with that system
#| alone (the power cut on both sides of bootstate.txt, the slot given up by confirm and by
#| U-Boot); a staged folder that needs a newer system than the one that runs is removed;
#| a folder on trial goes back when another system than the one it came with starts, and one off
#| trial when it needs a newer system than the one that starts from now on (kept beside it, its logs with it); the power cut before
#| each step of both switches, one at a time, and the next start finishes them; and a system's
#| closed files fetched and checked before the switch, a wrong or missing one
#| stopping it with nothing switched, or taken from the source folder's closed/; the folder
#| ZyperOS Installer puts on the card over Flash Drive (update/drive/) as the source of a check
#| and a download that name none, removed once installed, up to date or refused, kept when cut
#| short; the update channel from a GitHub-shaped tree and release
#| list: Test takes the newest release candidate over an older stable release and passes by test
#| cards, drafts, kits and a candidate without the device's list, a newer stable release or no
#| list leaves it on the stable one, back on Stable nothing steps back and a staged candidate
#| (folder or system slot) goes, and a look over the cable changes no channel (skips without
#| OpenSSL 3, libcurl or zlib)
