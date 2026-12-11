# Repo checks. The game builds elsewhere: the SDL3 game via CMake in game/
# (see game/README-quickstart.md), the archived mod via mod/build-mod.sh.

.PHONY: check-catalog

check-catalog:
	python3 mod/tests/verify_catalog.py
