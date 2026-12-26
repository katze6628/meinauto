# Mein Auto.   make test   make preview   make release     (FB: a FruitBasket checkout; PS5_PAYLOAD_SDK for the console)
APP := meinauto
APP_SRCS := spawn.c tune.c own.c rec.c
FB ?= ../FruitBasket
export FB
APP_CFLAGS := -I.
APP_DEPS := spawn.h game.h tune.h partcats.h odd.h cave/cave.h own.h cave/own.h cave/own_code.h own_in.h rec.h cave/rec.h cave/rec_code.h
APP_TEST := meinauto-test
include $(FB)/sdk/app.mk
odd.h: odd.txt odd.py vehicles.py tools/hidden.h tools/vehicles.txt
	python3 odd.py
$(B)/app_gen.h: icon.png icon.py logo.png odd.txt odd.h
WRAP := -Wl,--wrap=phone_code_alloc,--wrap=phone_code_write,--wrap=phone_code_status,--wrap=phone_sym,--wrap=phone_syms_ready,--wrap=phone_data_alloc,--wrap=usleep,--wrap=phone_now
meinauto-test: $(LAYOUT_OUTPUTS) odd.h
	$(DESKTOP_CC) -std=gnu11 -g -O1 -fsanitize=undefined -fno-sanitize-recover -Wall -Wextra -Wno-unused-parameter -I$(RT) -I$(B) -I$(DESKTOP) $(APP_CFLAGS) -o $(B)/test $(DESKTOP)/phone.c app.c $(APP_SRCS) tests/test.c $(WRAP) -lm -pthread
	./$(B)/test
	$(DESKTOP_CC) -std=gnu11 -g -O1 -fno-omit-frame-pointer -Wall -Wextra -Wno-unused-parameter -I$(RT) -I$(B) $(APP_CFLAGS) -o $(B)/own_test tests/own_test.c -pthread
	./$(B)/own_test
.PHONY: meinauto-test
