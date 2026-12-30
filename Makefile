# Modified in the KANTTS fork: adds native expression regression target.
# make say TEXT="..."   build, write kanti.wav and play it
# make test             speak 50 sentences and check every sample
# make tables           write engine/kt_tables.h, the weights already unpacked, for an ESP32-S3 without PSRAM
# make test-tables      the same 50 sentences with those tables
CC ?= cc
TEXT ?= Hello, I am Kanti, a tiny voice that lives on a chip.
SRC = kanti.c engine/kt.c engine/g2p.c
CFLAGS_KANTI = -O3 -std=c99 -ffp-contract=off -Iengine '-DKT_WEIGHTS="kt_weights.h"'

.PHONY: say test tables test-tables clean
kanti: $(SRC) $(wildcard engine/*.h engine/*.inc)
	$(CC) $(CFLAGS_KANTI) $(SRC) -o $@ -lm

say: kanti
	@./kanti "$(TEXT)" kanti.wav
	@if command -v afplay >/dev/null 2>&1; then afplay kanti.wav; \
	elif command -v aplay >/dev/null 2>&1; then aplay -q kanti.wav; else echo "Open kanti.wav to hear it."; fi || echo "Open kanti.wav to hear it."

test: kanti
	@./kanti --lines test/sentences.txt > test/got.txt
	@cmp test/got.txt test/expected.txt && echo "50 of 50 sentences match, sample for sample"

tables: engine/kt_tables.h
engine/kt_tables.h: engine/kt_tables.c engine/kt.c engine/kt_weights.h engine/kt_math.inc
	$(CC) $(CFLAGS_KANTI) engine/kt_tables.c engine/g2p.c -o kt_tables -lm
	@./kt_tables > $@.part && mv $@.part $@ && rm -f kt_tables

test-tables: engine/kt_tables.h
	$(CC) $(CFLAGS_KANTI) '-DKT_TABLES="kt_tables.h"' $(SRC) -o kanti-tables -lm
	@./kanti-tables --lines test/sentences.txt > test/got.txt
	@cmp test/got.txt test/expected.txt && echo "50 of 50 sentences match, sample for sample (tables in flash)"

clean:
	rm -f kanti kanti.wav test/got.txt kanti-tables kt_tables engine/kt_tables.h

.PHONY: test-expression
test-expression:
	$(CC) $(CFLAGS_KANTI) test/expression.c engine/kt.c engine/g2p.c -o kanti-expression -lm
	./kanti-expression
	rm -f kanti-expression
