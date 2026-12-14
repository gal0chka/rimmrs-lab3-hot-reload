CXX ?= c++
CXXFLAGS ?= -std=c++17 -O2 -Wall -Wextra -Wpedantic
CPPFLAGS ?= -Iinclude

UNAME_S := $(shell uname -s)

ifeq ($(UNAME_S),Darwin)
PLUGIN_EXT := dylib
SHARED_FLAGS := -dynamiclib
DL_LIBS :=
else
PLUGIN_EXT := so
SHARED_FLAGS := -shared -fPIC
DL_LIBS := -ldl
endif

APP := build/shop
PLUGIN := build/plugins/libdiscount_plugin.$(PLUGIN_EXT)

.PHONY: all app plugin run test clean

all: app plugin

app: $(APP)

plugin: $(PLUGIN)

$(APP): src/main.cpp include/plugin_api.h
	@mkdir -p $(dir $@)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) src/main.cpp -o $@ $(DL_LIBS)

$(PLUGIN): plugins/discount_plugin.cpp include/plugin_api.h
	@mkdir -p $(dir $@)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $(SHARED_FLAGS) plugins/discount_plugin.cpp -o $@

run: all
	./$(APP) ./$(PLUGIN)

test: all
	python3 tests/test_hot_reload.py

clean:
	rm -rf build
