# The usual ways to build the plugin, round CMake. `make` builds every format into build/plugins, `make install` puts
# the CLAP, the VST3 and the Audio Unit where this user's hosts look, and `make check` has the system check the Audio Unit.
# `make installer-mac`, `make installer-linux` and `make installer-windows` each make what's handed to others for one system,
# the first on a Mac and the other two on Ubuntu 22.04. `make cli` builds the command-line version, build/tonreto, which
# needs only a C and C++ compiler and git, `make test` checks its sound, and `make cli-mac` and `make cli-linux` make the ones to
# download, for both kinds of Mac and for any Linux with the processor they're made on.
BUILD = build
PLUGINS = $(BUILD)/plugins
HOME_PLUGINS = $(HOME)/Library/Audio/Plug-Ins
# There once fetch-deps.sh has got everything
DEPS = deps/.fetched

.PHONY: all deps install check cli test cli-mac cli-linux installer-mac installer-linux installer-windows clean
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
VERSION := $(shell sed -n 's/^project.* VERSION \([0-9.]*\) .*/\1/p' CMakeLists.txt)
cli: $(BUILD)/tonreto
CLI_FLAGS = -O2 -DENGINE_INSIDE -DPLUGIN_NAME='"Tonreto Keys"' -DPLUGIN_VERSION='"$(VERSION)"' -I$(CURDIR) -I$(CURDIR)/deps/clap/include
$(BUILD)/tonreto: cli.cpp maker.cpp plugin.c CMakeLists.txt $(wildcard *.h ../engine/*.c ../engine/*.h) | deps/clap
	mkdir -p $(BUILD)/cli
	cd $(BUILD)/cli && $(CC) $(CLI_FLAGS) -c $(abspath plugin.c ../engine/piano.c ../engine/lite.c ../engine/native.c)
	$(CXX) -std=c++17 $(CLI_FLAGS) cli.cpp maker.cpp $(BUILD)/cli/*.o -o $@ -pthread -lm $(LDFLAGS)
test: cli
	python3 test/check.py $(BUILD)/tonreto
cli-mac: on-Darwin
	$(MAKE) test BUILD=$(BUILD)/cli-mac CC="cc $(BOTH)" CXX="c++ $(BOTH)"
	cp $(BUILD)/cli-mac/tonreto $(BUILD)/tonreto-cli-$(VERSION)-macos
BOTH = -arch arm64 -arch x86_64 -mmacosx-version-min=11.0
cli-linux: on-Linux
	$(MAKE) test BUILD=$(BUILD)/cli-linux LDFLAGS="-static -s"
	cp $(BUILD)/cli-linux/tonreto $(BUILD)/tonreto-cli-$(VERSION)-linux-$(subst aarch64,arm64,$(shell uname -m))
deps/clap:
	./fetch-deps.sh clap
installer-mac: OPTIONS = -DSTANDALONE_APP=OFF
installer-mac: on-Darwin all
	./installer/mac/build.sh
installer-linux installer-windows: installer-%: on-Linux $(DEPS)
	./installer/$*/build.sh
on-%:
	@[ "$$(uname)" = $* ] || { echo "This one is made on $(if $(filter Darwin,$*),a Mac,Linux)" >&2; exit 1; }
clean:
	rm -rf $(BUILD)
