# Vaelith Engine
#   make build    compile a Release build
#   make install  install that build for the current user
#   make update   rebuild and replace the previous installation
#   make test     run the Debug test suite
#
# System-wide install: sudo make install PREFIX=/usr/local
PREFIX ?= $(HOME)/.local
BUILD_DIR ?= build-release
LIBDIR := $(PREFIX)/lib/vaelith
BINDIR := $(PREFIX)/bin

.PHONY: build install update test debug clean

build:
	./build.sh release

debug:
	./build.sh debug

test:
	./build.sh test

install: build
	mkdir -p "$(LIBDIR)" "$(BINDIR)"
	install -m 755 "$(BUILD_DIR)/vaelith_editor" "$(LIBDIR)/vaelith_editor"
	install -m 755 "$(BUILD_DIR)/vaelith_runtime" "$(LIBDIR)/vaelith_runtime"
	rm -rf "$(LIBDIR)/shaders" "$(LIBDIR)/fonts" "$(LIBDIR)/include" "$(LIBDIR)/examples" "$(LIBDIR)/docs"
	cp -a shaders fonts include examples docs "$(LIBDIR)/"
	find "$(LIBDIR)" -name compile_commands.json -delete
	find "$(LIBDIR)" -name .vaelith-native -type d -prune -exec rm -rf {} +
	@{ \
		echo '#!/bin/sh'; \
		if [ -d .local/toolchain/usr/lib ]; then \
			echo 'export LD_LIBRARY_PATH="$(CURDIR)/.local/toolchain/usr/lib$${LD_LIBRARY_PATH:+:$$LD_LIBRARY_PATH}"'; \
			echo 'export PATH="$(CURDIR)/.local/toolchain/usr/bin:$$PATH"'; \
		fi; \
		echo 'exec "$(LIBDIR)/vaelith_editor" "$$@"'; \
	} > "$(BINDIR)/vaelith"
	@{ \
		echo '#!/bin/sh'; \
		if [ -d .local/toolchain/usr/lib ]; then \
			echo 'export LD_LIBRARY_PATH="$(CURDIR)/.local/toolchain/usr/lib$${LD_LIBRARY_PATH:+:$$LD_LIBRARY_PATH}"'; \
			echo 'export PATH="$(CURDIR)/.local/toolchain/usr/bin:$$PATH"'; \
		fi; \
		echo 'exec "$(LIBDIR)/vaelith_runtime" "$$@"'; \
	} > "$(BINDIR)/vaelith-player"
	chmod 755 "$(BINDIR)/vaelith" "$(BINDIR)/vaelith-player"
	python3 tools/install-desktop.py --editor "$(LIBDIR)/vaelith_editor" $(if $(wildcard .local/toolchain/usr/bin/clangd),--clangd "$(CURDIR)/.local/toolchain/usr/bin",)
	@echo "Installed Vaelith to $(LIBDIR)"
	@echo "Launchers: $(BINDIR)/vaelith and $(BINDIR)/vaelith-player"

update: install

clean:
	./build.sh clean
