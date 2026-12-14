# Project file (not synced): the public source has no owner save fixtures, so the host tests build and run only the
# framework tests. In the private repo tests/fixtures/saves/*.zip exists (the owner's JKSV export) and this file does
# nothing. See framework/docs/PUBLIC_SOURCE.md section 3 and docs/ROADMAP.md.
ifeq ($(wildcard tests/fixtures/saves/*.zip),)
LITE := 1
LITE_DEFS :=
LITE_NOTICE := NOTICE: no save fixtures in this checkout: only the framework tests were built and run. The game tests need the owner's own JKSV export in tests/fixtures/saves/.
endif
