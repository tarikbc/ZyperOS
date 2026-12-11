CHECKS += check-pathat
#| Files under a root with no link followed (src/pathat.c), for the second card, which can be ext4
#| and hold links that point off it: a new file, a resumed or fresh upload's .part and a made
#| folder through a folder link or a file link refused (ELOOP), "..", anywhere in the path,
#| refused; a delete of a link deletes the link and never its target, a delete or a rename through a
#| folder link refused; and a folder swapped for a link after it was opened keeps every write on
#| the card; a FIFO, a device node (a socket where the check is not root) under a game's or a part's
#| name refused at once (EINVAL), never waited on, and a plain file opened blocking as asked
