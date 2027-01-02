ARCH ?= x86_64
PLATFORM ?= generic

CC := clang
CPP := clang++
LD := ld.lld
OBJCOPY := llvm-objcopy

OUTPUT := iridium
GIT_HASH := $(shell git rev-parse --short=7 HEAD)
GIT_BRANCH := $(shell git branch --show-current)
MAJOR = 0
MINOR = 1

IMAGE := build/$(ARCH)/$(PLATFORM)/$(OUTPUT).hdd

SRC_DIR := src
ARCH_DIR := $(SRC_DIR)/arch/$(ARCH)/$(PLATFORM)
BUILD := build/$(ARCH)/$(PLATFORM)
KERNEL := $(BUILD)/$(OUTPUT)

LINKER_SCRIPT := $(ARCH_DIR)/linker.lds

CFLAGS := -g -O2
LDFLAGS :=

CFLAGS += -DGIT_HASH=\"$(GIT_HASH)\"
CFLAGS += -DGIT_BRANCH=\"$(GIT_BRANCH)\"
CFLAGS += -DMAJORVER=\"$(MAJOR)\"
CFLAGS += -DMINORVER=\"$(MINOR)\"

ifeq ($(ARCH),x86_64)
	TARGET := x86_64-unknown-none-elf
	CFLAGS += -m64 -march=x86-64 -mabi=sysv -mno-red-zone -mcmodel=kernel -masm=intel
	LDFLAGS += -m elf_x86_64
endif

CC += -target $(TARGET)
CPP += -target $(TARGET)

override CFLAGS += \
	-Wall \
	-Wextra \
	-Werror \
	-ffreestanding \
	-ffunction-sections \
	-fdata-sections \
	-flto \
	-fvisibility=default \
	-fno-omit-frame-pointer \
	-fstack-protector-all \
	-fPIC \
	-Isrc/generic/extern/uACPI/include \
	-Isrc/generic/extern/csprng/inc \
	-DUACPI_BAREBONES_MODE

# Security related flags
override CFLAGS +=

CPFLAGS = $(CFLAGS) \
	-std=c++11 -fno-exceptions -fno-rtti

override CPPFLAGS := \
	-I$(SRC_DIR)/inc \
	$(CPPFLAGS) \
	-MMD \
	-MP

override LDFLAGS += \
	-nostdlib \
	--pie \
	-z max-page-size=0x1000 \
	--gc-sections \
	-T $(LINKER_SCRIPT)

GENERIC_DIR := $(SRC_DIR)/generic

IGNORE ?= src/generic/extern/uACPI/tests

# Normalize trailing slashes so src/generic/foo/ and src/generic/foo both match
IGNORE_NORM := $(patsubst %/,%,$(IGNORE))
IGNORE_DIRS := $(addsuffix /%,$(IGNORE_NORM))
IGNORE_PATTERNS := $(IGNORE_NORM) $(IGNORE_DIRS)

GENERIC_SRCFILES := $(shell find -L $(GENERIC_DIR) -type f \( -name '*.c' -o -name '*.cpp' \) 2>/dev/null | LC_ALL=C sort)
ARCH_SRCFILES := $(shell find -L $(ARCH_DIR) -type f \( -name '*.c' -o -name '*.cpp' -o -name '*.S' \) 2>/dev/null | LC_ALL=C sort)

SRCFILES := $(filter-out $(IGNORE_PATTERNS),$(GENERIC_SRCFILES) $(ARCH_SRCFILES))

CFILES := $(filter %.c,$(SRCFILES))
CPFILES := $(filter %.cpp,$(SRCFILES))
ASFILES := $(filter %.S,$(SRCFILES))

OBJECTS := \
	$(patsubst $(SRC_DIR)/%.c,$(BUILD)/%.c.o,$(CFILES)) \
	$(patsubst $(SRC_DIR)/%.cpp,$(BUILD)/%.cpp.o,$(CPFILES)) \
	$(patsubst $(SRC_DIR)/%.S,$(BUILD)/%.S.o,$(ASFILES))

HEADER_DEPS := \
	$(patsubst $(SRC_DIR)/%.c,$(BUILD)/%.c.d,$(CFILES)) \
	$(patsubst $(SRC_DIR)/%.cpp,$(BUILD)/%.cpp.d,$(CPFILES)) \
	$(patsubst $(SRC_DIR)/%.S,$(BUILD)/%.S.d,$(ASFILES))

.PHONY: all clean

all: $(KERNEL)

image: $(KERNEL)
	@tools/image.sh "$(IMAGE)" "$(KERNEL)"

-include $(HEADER_DEPS)

$(KERNEL): GNUmakefile $(LINKER_SCRIPT) $(OBJECTS)
	@mkdir -p "$(dir $@)"
	$(LD) $(LDFLAGS) $(OBJECTS) -o $@

$(BUILD)/%.c.o: $(SRC_DIR)/%.c GNUmakefile
	@mkdir -p "$(dir $@)"
	$(CC) $(CFLAGS) -std=c11 $(CPPFLAGS) -c $< -o $@

$(BUILD)/%.cpp.o: $(SRC_DIR)/%.cpp GNUmakefile
	@mkdir -p "$(dir $@)"
	$(CPP) $(CPFLAGS) $(CPPFLAGS) -c $< -o $@

$(BUILD)/%.S.o: $(SRC_DIR)/%.S GNUmakefile
	@mkdir -p "$(dir $@)"
	$(CC) $(CFLAGS) $(CPPFLAGS) -c $< -o $@

clean:
	rm -rf build
	make -C userland clean

qemu:
ifeq ($(ARCH),x86_64)
	qemu-system-x86_64 -hda $(IMAGE) -serial file:serial.log -bios /usr/share/edk2/x64/OVMF.4m.fd -m 512M -monitor stdio -cpu max,+smap,+smep
endif