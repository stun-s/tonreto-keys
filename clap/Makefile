# The usual ways to build the plugin, round CMake. `make` builds every format into build/plugins, `make install` puts
# the CLAP, the VST3 and the Audio Unit where this user's hosts look, and `make check` has the system check the Audio Unit.
# `make installer` makes the Mac's installer, a .pkg of the three to hand to others.
BUILD = build
PLUGINS = $(BUILD)/plugins
HOME_PLUGINS = $(HOME)/Library/Audio/Plug-Ins

.PHONY: all install check installer clean
all: deps
	cmake -S . -B $(BUILD) -G Ninja -DCMAKE_BUILD_TYPE=Release
	cmake --build $(BUILD)
deps:
	./fetch-deps.sh
install: all
	mkdir -p "$(HOME_PLUGINS)/CLAP" "$(HOME_PLUGINS)/VST3" "$(HOME_PLUGINS)/Components"
	for f in "$(PLUGINS)"/*.clap; do rm -rf "$(HOME_PLUGINS)/CLAP/$$(basename "$$f")"; cp -R "$$f" "$(HOME_PLUGINS)/CLAP/"; done
	for f in "$(PLUGINS)"/*.vst3; do rm -rf "$(HOME_PLUGINS)/VST3/$$(basename "$$f")"; cp -R "$$f" "$(HOME_PLUGINS)/VST3/"; done
	for f in "$(PLUGINS)"/*.component; do rm -rf "$(HOME_PLUGINS)/Components/$$(basename "$$f")"; cp -R "$$f" "$(HOME_PLUGINS)/Components/"; done
check: install
	auval -v aumu PiaC Tnrt
installer: all
	./installer/mac/build.sh
clean:
	rm -rf $(BUILD)
