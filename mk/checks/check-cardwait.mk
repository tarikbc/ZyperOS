CHECKS += check-cardwait
#| an upload to a card that stops taking bytes: the launcher's loop, which File Transfer's server
#| is a slice of, never waits for it - not while the file comes, not at its end, and not at Cancel
#| Now, the page's Stop sending, a broken connection or the close, which all come back at once; the
#| page still answers, how much of a file is here too, at once and with what has arrived, so on a
#| slow card it does not take the handheld for gone; and once the card takes bytes again the stopped
#| file's part is gone, a file sent again or gone on with is whole, and one it would replace is as
#| it was. The card's calls go through the check's own gate
check-cardwait: build-native/cardwait-check
	@./build-native/cardwait-check

CARDWAIT_SRC = src/hare.c src/gamern.c src/gamern_ask.c src/collect.c src/search.c src/sheet.c $(CARD2IO_SRC) src/clients.c \
               src/httpd.c src/cardwork.c src/xfer.c src/card2.c src/mp4lib.c src/vidname.c src/captive.c src/atomic.c \
               src/syncconfl.c src/syncolder.c src/synchold.c src/syncfile.c src/resumesave.c \
               $(HARE_GAME_MEDIA) $(HARE_CARD2_LIB) $(I18N_SRC)

build-native/cardwait-check: tools/cardwait-check.c $(CARDWAIT_SRC) src/hare.h src/httpd.h FORCE
	@mkdir -p build-native
	$(CC) -std=gnu11 -Wall -Wextra -Wno-unused-parameter -D_GNU_SOURCE -O1 -g -DHARE_PORTS=0 \
	      $(foreach f,fsync ftruncate unlinkat write pwrite fwrite fclose,-D$(f)=gate_$(f)) \
	      -DPICK_TMP='"$(CURDIR)/build-native/cardwait-check-albumpick"' \
	      -DART_NAMES_TMP='"$(CURDIR)/build-native/cardwait-check-artnames"' \
	      -o $@ tools/cardwait-check.c $(CARDWAIT_SRC) -lz -lsqlite3 -lpthread
