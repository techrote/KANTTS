# SPDX-License-Identifier: Apache-2.0
CC ?= cc
E = ../engine
SRC = voicebus.c test.c $(E)/kt.c $(E)/g2p.c
CPPFLAGS += -I$(E) '-DKT_WEIGHTS="kt_weights.h"'
CFLAGS += -O2 -std=c99 -ffp-contract=off
.PHONY: test test-dual clean
test: voicebus-test
	./voicebus-test
voicebus-test: $(SRC) voicebus.h $(wildcard $(E)/*.h $(E)/*.inc)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(SRC) -o $@ $(LDFLAGS) -lm
test-dual: voicebus-test-dual
	./voicebus-test-dual
voicebus-test-dual: $(SRC) voicebus.h $(wildcard $(E)/*.h $(E)/*.inc)
	$(CC) $(CPPFLAGS) $(CFLAGS) -DKT_DUAL -pthread $(SRC) -o $@ $(LDFLAGS) -lm
clean:
	rm -f voicebus-test voicebus-test-dual
