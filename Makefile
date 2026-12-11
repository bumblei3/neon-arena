# Repo checks. The game builds elsewhere: the mod via build-mod.sh, the
# SDL3 prototype via CMake in prototypes/sdl2-gl3 (see its README-quickstart.md).

.PHONY: check-catalog

check-catalog:
	python3 tests/verify_catalog.py

