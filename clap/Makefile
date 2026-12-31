# The usual ways to build the plugin, round CMake. `make` builds every format into build/plugins, `make install` puts
# the CLAP, the VST3 and the Audio Unit where this user's hosts look, and `make check` has the system check the Audio Unit.
# `make installer-mac`, `make installer-linux` and `make installer-windows` each make what's handed to others for one system,
# the first on a Mac and the other two on Ubuntu 22.04.
BUILD = build
PLUGINS = $(BUILD)/plugins
HOME_PLUGINS = $(HOME)/Library/Audio/Plug-Ins
# There once fetch-deps.sh has got everything
DEPS = deps/.fetched

.PHONY: all deps install check installer-mac installer-linux installer-windows clean
all: $(DEPS)
	cmake -S . -B $(BUILD) -G Ninja -DCMAKE_BUILD_TYPE=Release $(OPTIONS)
	cmake --build $(BUILD)
deps: $(DEPS)
$(DEPS): fetch-deps.sh
	./fetch-deps.sh
	touch $@
install: all
	mkdir -p "$(HOME_PLUGINS)/CLAP" "$(HOME_PLUGINS)/VST3" "$(HOME_PLUGINS)/Components"
	for f in "$(PLUGINS)"/*.clap; do rm -rf "$(HOME_PLUGINS)/CLAP/$$(basename "$$f")"; cp -R "$$f" "$(HOME_PLUGINS)/CLAP/"; done
	for f in "$(PLUGINS)"/*.vst3; do rm -rf "$(HOME_PLUGINS)/VST3/$$(basename "$$f")"; cp -R "$$f" "$(HOME_PLUGINS)/VST3/"; done
	for f in "$(PLUGINS)"/*.component; do rm -rf "$(HOME_PLUGINS)/Components/$$(basename "$$f")"; cp -R "$$f" "$(HOME_PLUGINS)/Components/"; done
check: install
	auval -v aumu PiaC Tnrt
installer-mac: OPTIONS = -DSTANDALONE_APP=OFF
installer-mac: on-Darwin all
	./installer/mac/build.sh
installer-linux installer-windows: installer-%: on-Linux $(DEPS)
	./installer/$*/build.sh
on-%:
	@[ "$$(uname)" = $* ] || { echo "This one is made on $(if $(filter Darwin,$*),a Mac,Linux)" >&2; exit 1; }
clean:
	rm -rf $(BUILD)
