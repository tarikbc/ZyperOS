# The board's own load and start, below, run up to three times: the slot,
# the slot again (a card that read badly once), then the other slot
# (start-refused.cmd, after the board's part, says when). A kernel that
# starts never comes back here, so a good card runs it once.
for zy_turn in first again other; do
