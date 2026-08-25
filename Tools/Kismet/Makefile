KIS_SRC_DIR ?= /usr/src/kismet
KIS_INC_DIR ?= $(KIS_SRC_DIR)
OUTPUT_DIR ?= ../../build/kismet

-include $(KIS_SRC_DIR)/Makefile.inc

CC ?= cc
CXX ?= c++
INSTALL ?= /usr/bin/install
DATASOURCE_LIBRARY ?= $(KIS_SRC_DIR)/libkismetdatasource.a

COMMON_INCLUDES := -I$(KIS_INC_DIR) -I.
CAPTURE_OBJECTS := \
	$(OUTPUT_DIR)/kismet_cap_alfawlan.c.o \
	$(OUTPUT_DIR)/AlfaPcapngStream.c.o
PLUGIN_OBJECTS := $(OUTPUT_DIR)/alfawlan_plugin.cc.o
CAPTURE_BINARY := $(OUTPUT_DIR)/kismet_cap_alfawlan
PLUGIN_BINARY := $(OUTPUT_DIR)/alfawlan.so

UNAME_SYSTEM := $(shell uname -s)
ifeq ($(UNAME_SYSTEM),Darwin)
PLUGIN_LINK_FLAGS := -bundle -undefined dynamic_lookup
else
PLUGIN_LINK_FLAGS := -shared -rdynamic
endif

.PHONY: all verify-kismet userinstall

all: verify-kismet $(CAPTURE_BINARY) $(PLUGIN_BINARY)

verify-kismet:
	@test -f "$(KIS_SRC_DIR)/Makefile.inc" || \
		{ echo "Configure and build Kismet, then set KIS_SRC_DIR."; exit 1; }
	@test -f "$(DATASOURCE_LIBRARY)" || \
		{ echo "Missing $(DATASOURCE_LIBRARY); build Kismet first."; exit 1; }

$(OUTPUT_DIR):
	mkdir -p $(OUTPUT_DIR)

$(OUTPUT_DIR)/kismet_cap_alfawlan.c.o: kismet_cap_alfawlan.c AlfaPcapngStream.h | $(OUTPUT_DIR)
	$(CC) $(CFLAGS) $(CPPFLAGS) $(COMMON_INCLUDES) -fPIC -c $< -o $@

$(OUTPUT_DIR)/AlfaPcapngStream.c.o: AlfaPcapngStream.c AlfaPcapngStream.h | $(OUTPUT_DIR)
	$(CC) $(CFLAGS) $(CPPFLAGS) $(COMMON_INCLUDES) -fPIC -c $< -o $@

$(OUTPUT_DIR)/alfawlan_plugin.cc.o: alfawlan_plugin.cc datasource_alfawlan.h | $(OUTPUT_DIR)
	$(CXX) $(CXXFLAGS) $(CPPFLAGS) $(COMMON_INCLUDES) -fPIC -c $< -o $@

$(CAPTURE_BINARY): $(CAPTURE_OBJECTS) | verify-kismet
	$(CCLD) $(LDFLAGS) -o $@ $(CAPTURE_OBJECTS) \
		$(DATASOURCE_LIBRARY) $(DATASOURCE_LIBS)

$(PLUGIN_BINARY): $(PLUGIN_OBJECTS)
	$(CXX) $(LDFLAGS) $(PLUGIN_LINK_FLAGS) -o $@ $(PLUGIN_OBJECTS)

userinstall: all
	mkdir -p "$(HOME)/.kismet/plugins/alfawlan" "$(HOME)/.local/bin"
	$(INSTALL) -m 444 manifest.conf \
		"$(HOME)/.kismet/plugins/alfawlan/manifest.conf"
	$(INSTALL) -m 644 $(PLUGIN_BINARY) \
		"$(HOME)/.kismet/plugins/alfawlan/alfawlan.so"
	$(INSTALL) -m 755 $(CAPTURE_BINARY) \
		"$(HOME)/.local/bin/kismet_cap_alfawlan"
