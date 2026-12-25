CC ?= gcc
CFLAGS ?= -std=c11 -O2 -Wall -Wextra -Wpedantic
CPPFLAGS ?= -Iengine/src
BUILD_DIR ?= build
ifneq ($(strip $(VM_BUILD_DIR)),)
BUILD_DIR := $(VM_BUILD_DIR)
endif

CORE_SOURCES := engine/src/core/vm.c engine/src/algorithms/fifo.c engine/src/algorithms/lru.c engine/src/algorithms/optimal.c engine/src/algorithms/clock.c
SIM_SOURCES := $(CORE_SOURCES) engine/src/main.c
GUI_ENGINE_SOURCES := $(CORE_SOURCES) engine/src/gui_bridge.c
ifeq ($(OS),Windows_NT)
LINUX_PROBE :=
else
LINUX_PROBE := $(BUILD_DIR)/mmap_probe
endif

.PHONY: all gui-engine clean
all: $(BUILD_DIR)/vm_sim $(BUILD_DIR)/vm_gui $(LINUX_PROBE)

$(BUILD_DIR):
	mkdir -p "$(BUILD_DIR)"

$(BUILD_DIR)/vm_sim: $(SIM_SOURCES) engine/src/core/vm.h | $(BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(SIM_SOURCES) -o $@

$(BUILD_DIR)/vm_gui: $(GUI_ENGINE_SOURCES) engine/src/core/vm.h | $(BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(GUI_ENGINE_SOURCES) -o $@

$(BUILD_DIR)/mmap_probe: engine/src/linux/mmap_probe.c | $(BUILD_DIR)
	$(CC) $(CFLAGS) $< -o $@

gui-engine: $(BUILD_DIR)/vm_gui

clean:
	rm -f "$(BUILD_DIR)/vm_sim" "$(BUILD_DIR)/vm_gui" "$(BUILD_DIR)/mmap_probe"
