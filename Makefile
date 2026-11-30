# Nightreign Spectacles - build everything into dist/nightreign-spectacles-<version>.zip
#
#   make          build the zip
#   make test     run all tests
#   make icons    redraw the icons (needs python3 + Pillow); the results are committed
#   make configurator  build the CSV editor page (needs node 22 + pnpm)
#   make clean
#
# Needs: x86_64-w64-mingw32-g++ (mingw-w64), go >= 1.24, zip, node >= 22 + pnpm (configurator).
# On Debian/Ubuntu: apt install g++-mingw-w64-x86-64-posix golang zip

VERSION ?= 1.3.0
NAME    := nightreign-spectacles
BUILD   := build
STAGE   := $(BUILD)/$(NAME)
ZIP     := dist/$(NAME)-$(VERSION).zip

CXX_WIN ?= x86_64-w64-mingw32-g++
CXXFLAGS_WIN := -std=c++17 -O2 -Wall -Wextra -DSPECTACLES_VERSION='"$(VERSION)"' -static -static-libgcc -static-libstdc++ -s
CXX ?= g++

DLL_SRC := dll/src/main_win.cpp dll/src/core.cpp
DLL_HDR := dll/src/core.hpp
GO_SRC  := $(wildcard builder/*.go) builder/assets/atlas.png builder/assets/atlas.txt
CONFIG_HTML := configurator/dist/nightreign-spectacles-configurator.html
CONFIG_SRC  := $(shell find configurator/src -type f) configurator/nightreign-spectacles-configurator.html \
	configurator/package.json configurator/vite.config.ts $(wildcard icons/png/*.png) icons/extra_icons.txt

.PHONY: all zip test icons clean configurator

all: zip

$(BUILD)/spectacles.dll: $(DLL_SRC) $(DLL_HDR)
	@mkdir -p $(BUILD)
	$(CXX_WIN) $(CXXFLAGS_WIN) -shared -o $@ $(DLL_SRC)

$(BUILD)/spectacles-selftest.exe: dll/tests/host_win.cpp dll/tests/fmg_test_util.hpp dll/src/core.cpp $(DLL_HDR)
	@mkdir -p $(BUILD)
	$(CXX_WIN) $(CXXFLAGS_WIN) -o $@ dll/tests/host_win.cpp dll/src/core.cpp

$(BUILD)/spectacles-builder.exe: $(GO_SRC)
	@mkdir -p $(BUILD)
	cd builder && GOOS=windows GOARCH=amd64 CGO_ENABLED=0 go build -trimpath \
		-ldflags "-s -w -X main.version=$(VERSION)" -o ../$@ .

$(CONFIG_HTML): $(CONFIG_SRC)
	cd configurator && pnpm install --frozen-lockfile && pnpm build

configurator: $(CONFIG_HTML)

zip: $(BUILD)/spectacles.dll $(BUILD)/spectacles-builder.exe $(BUILD)/spectacles-selftest.exe $(CONFIG_HTML)
	rm -rf $(STAGE) && mkdir -p $(STAGE)/extras $(STAGE)/files $(STAGE)/my-icons dist
	cp $(BUILD)/spectacles.dll $(BUILD)/spectacles-builder.exe $(STAGE)/
	cp $(BUILD)/spectacles-selftest.exe $(STAGE)/extras/
	cp mod/spectacles.me3 mod/spectacles.ini mod/selftest.bat mod/uninstall.bat $(STAGE)/
	cp mod/files/README.txt $(STAGE)/files/
	cp mod/my-icons/README.txt $(STAGE)/my-icons/
	cp icons/png/*.png mod/my-icons/*.png $(STAGE)/my-icons/
	cp mod/README.txt $(STAGE)/README.txt
	cp data/effects.csv $(STAGE)/effects.csv
	cp data/powers.csv $(STAGE)/powers.csv
	cp icons/legend.png $(STAGE)/what-the-pictures-mean.png
	cp $(CONFIG_HTML) $(STAGE)/
	cd $(STAGE) && sed -i 's/$$/\r/' README.txt spectacles.ini spectacles.me3 selftest.bat uninstall.bat files/README.txt my-icons/README.txt
	rm -f $(ZIP)
	cd $(BUILD) && zip -r -9 -q ../$(ZIP) $(NAME)
	@echo "built $(ZIP)"

test:
	@mkdir -p $(BUILD)
	$(CXX) -std=c++17 -Wall -Wextra -O1 -g -fsanitize=address,undefined -o $(BUILD)/test_core \
		dll/tests/test_core.cpp dll/src/core.cpp
	$(BUILD)/test_core data/effects.csv data/powers.csv
	cd builder && go vet ./... && go test ./...
	python3 -I -m py_compile tools/gen_effects.py tools/gen_powers.py icons/make_icons.py icons/make_extra_icons.py

icons:
	python3 -I icons/make_extra_icons.py
	python3 -I icons/make_icons.py

clean:
	rm -rf $(BUILD) dist configurator/dist
