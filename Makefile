.DEFAULT_GOAL := host
HOST_CXX ?= g++
PS4_CXX ?= clang++
PS4_CC ?= clang
PS4_LD ?= ld.lld

BUILD := build
COMMON_FLAGS := -std=c++17 -O2 -Wall -Wextra -Wpedantic -I$(BUILD)
COMMON_HEADERS := src/gallery.hpp $(BUILD)/web_assets.hpp
HOST := $(BUILD)/ps4gallery-host

.PHONY: host clean
host: $(HOST)

$(BUILD)/web_assets.hpp: web/index.html web/gallery.css web/gallery.js tools/embed-web.sh
	mkdir -p $(dir $@)
	bash tools/embed-web.sh > $@.tmp
	mv $@.tmp $@

$(HOST): src/host.cpp src/gallery.cpp $(COMMON_HEADERS)
	$(HOST_CXX) $(COMMON_FLAGS) -pthread src/host.cpp src/gallery.cpp -o $@

clean:
	rm -rf $(BUILD)

PS4_BUILD := $(BUILD)/ps4
PS4_STAGE := $(PS4_BUILD)/stage
SDK := $(abspath $(OO_PS4_TOOLCHAIN))
PS4_BIN := $(SDK)/bin/linux
SDK_COMMON := $(SDK)/samples/_common
SDK_FONT := $(SDK)/samples/font
JBC_DIR := third_party/libjbc
PS4_FLAGS := $(COMMON_FLAGS) --target=x86_64-pc-freebsd12-elf -fPIC -funwind-tables \
	-DPS4 -D_GNU_SOURCE -DGRAPHICS_USES_FONT -isysroot "$(SDK)" -isystem "$(SDK)/include" \
	-isystem "$(SDK)/include/c++/v1" -I"$(SDK_COMMON)" -I"$(JBC_DIR)"
# libjbc runs on our stack in kernel context and uses raw syscalls, so it needs
# a freestanding, no-red-zone build separate from the C++ app flags.
JBC_FLAGS := --target=x86_64-pc-freebsd12-elf -fPIC -funwind-tables -nostdlib \
	-ffreestanding -mno-red-zone -isysroot "$(SDK)" -isystem "$(SDK)/include" -I"$(JBC_DIR)"
CONTENT_ID := IV0000-BREW04504_00-PS4GALLERY000000
PKG := $(BUILD)/$(CONTENT_ID).pkg
PKG_TOOL = DOTNET_SYSTEM_GLOBALIZATION_INVARIANT=1 \
	DOTNET_BUNDLE_EXTRACT_BASE_DIR="$(abspath $(PS4_BUILD)/dotnet)" "$(PS4_BIN)/PkgTool.Core"

.PHONY: ps4 check-sdk verify-pkg
ps4: check-sdk $(PKG)

check-sdk:
	@test -n "$(OO_PS4_TOOLCHAIN)" && test -x "$(PS4_BIN)/create-fself" || \
		{ echo 'Defina OO_PS4_TOOLCHAIN com o caminho do SDK OpenOrbis.' >&2; exit 1; }

$(PS4_BUILD)/gallery.o: src/gallery.cpp $(COMMON_HEADERS) Makefile | check-sdk
	mkdir -p $(dir $@)
	$(PS4_CXX) $(PS4_FLAGS) -c $< -o $@

$(PS4_BUILD)/ps4.o: src/ps4.cpp src/gallery.hpp Makefile | check-sdk
	mkdir -p $(dir $@)
	$(PS4_CXX) $(PS4_FLAGS) -c $< -o $@

$(PS4_BUILD)/graphics.o: Makefile | check-sdk
	mkdir -p $(dir $@)
	$(PS4_CXX) $(PS4_FLAGS) -c "$(SDK_COMMON)/graphics.cpp" -o $@

$(PS4_BUILD)/jbc_jailbreak.o: $(JBC_DIR)/jailbreak.c $(JBC_DIR)/jailbreak.h $(JBC_DIR)/kernelrw.h $(JBC_DIR)/defs.h Makefile | check-sdk
	mkdir -p $(dir $@)
	$(PS4_CC) $(JBC_FLAGS) -c $< -o $@

$(PS4_BUILD)/jbc_kernelrw.o: $(JBC_DIR)/kernelrw.c $(JBC_DIR)/kernelrw.h $(JBC_DIR)/defs.h Makefile | check-sdk
	mkdir -p $(dir $@)
	$(PS4_CC) $(JBC_FLAGS) -c $< -o $@

$(PS4_BUILD)/gallery.elf: $(PS4_BUILD)/gallery.o $(PS4_BUILD)/ps4.o $(PS4_BUILD)/graphics.o $(PS4_BUILD)/jbc_jailbreak.o $(PS4_BUILD)/jbc_kernelrw.o
	$(PS4_LD) -m elf_x86_64 -pie --script "$(SDK)/link.x" --eh-frame-hdr -L"$(SDK)/lib" \
		-o $@ $^ -lc -lkernel -lc++ -lSceVideoOut -lSceSysmodule -lSceFreeType -lSceNetCtl "$(SDK)/lib/crt1.o"

$(PS4_STAGE)/eboot.bin: $(PS4_BUILD)/gallery.elf
	mkdir -p $(dir $@)
	"$(PS4_BIN)/create-fself" -in="$<" -out="$(PS4_BUILD)/gallery.oelf" --eboot "$@" --paid 0x3800000000000011

$(PKG): $(PS4_STAGE)/eboot.bin assets/icon0.png tools/package-ps4.sh Makefile
	bash tools/package-ps4.sh "$(SDK)" "$(abspath $(PS4_STAGE))" "$(abspath $(BUILD))" "$(CONTENT_ID)"
	sha256sum "$@" > "$@.sha256"

verify-pkg: ps4
	$(PKG_TOOL) pkg_validate "$(PKG)"
	$(PKG_TOOL) pkg_extract "$(PKG)" "$(PS4_BUILD)/verified"
	cmp "$(PS4_STAGE)/eboot.bin" "$(PS4_BUILD)/verified/uroot/eboot.bin"
	cmp "$(PS4_STAGE)/assets/fonts/Gontserrat-Regular.ttf" "$(PS4_BUILD)/verified/uroot/assets/fonts/Gontserrat-Regular.ttf"
	$(PKG_TOOL) pkg_listentries "$(PKG)" > "$(PS4_BUILD)/verified/entries.txt"
	$(PKG_TOOL) pkg_extractentry "$(PKG)" "$$(awk '$$NF == "PARAM_SFO" {print $$4}' "$(PS4_BUILD)/verified/entries.txt")" "$(PS4_BUILD)/verified/param.sfo"
	$(PKG_TOOL) pkg_extractentry "$(PKG)" "$$(awk '$$NF == "ICON0_PNG" {print $$4}' "$(PS4_BUILD)/verified/entries.txt")" "$(PS4_BUILD)/verified/icon0.png"
	cmp assets/icon0.png "$(PS4_BUILD)/verified/icon0.png"
	$(PKG_TOOL) sfo_listentries "$(PS4_BUILD)/verified/param.sfo" > "$(PS4_BUILD)/verified/sfo.txt"
	grep -E '^TITLE +: .+ = PS4 Gallery$$' "$(PS4_BUILD)/verified/sfo.txt"
	grep -E '^TITLE_ID +: .+ = BREW04504$$' "$(PS4_BUILD)/verified/sfo.txt"
	grep -E '^CATEGORY +: .+ = gde$$' "$(PS4_BUILD)/verified/sfo.txt"
	grep -F "$(CONTENT_ID)" "$(PS4_BUILD)/verified/sfo.txt"
	sha256sum -c "$(PKG).sha256"

.PHONY: test
test: host
	node tests/gallery.mjs "$(HOST)" "$(JPEG_FIXTURE)" "$(MP4_FIXTURE)"
