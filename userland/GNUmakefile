CC := clang
LD := ld.lld

ARCH := x86_64
CFLAGS := -Wall -Wextra -Werror -ffreestanding -fno-builtin -Iinc -fPIE -fno-stack-protector
LDFLAGS := -T linker.ld -pie

OBJ_DIR := obj
BIN_DIR := build

LIBC_SRC := $(shell find libc/arch/$(ARCH) libc/generic -type f -name '*.c' 2>/dev/null)
LIBC_OBJ := $(patsubst %.c,$(OBJ_DIR)/%.o,$(LIBC_SRC))

PROJECTS := $(patsubst projects/%/,%,$(wildcard projects/*/))
TARGETS  := $(foreach p,$(PROJECTS),$(BIN_DIR)/$(p).elf)

define PROJECT_RULES
$(1)_SRC := $$(shell find projects/$(1) -type f -name '*.c' 2>/dev/null)
$(1)_OBJ := $$(patsubst %.c,$$(OBJ_DIR)/%.o,$$($(1)_SRC))

$$(BIN_DIR)/$(1).elf: $$($(1)_OBJ) $(LIBC_OBJ) linker.ld | $$(BIN_DIR)
	$$(LD) $$(LDFLAGS) $$($(1)_OBJ) $(LIBC_OBJ) -o $$@
endef

$(foreach p,$(PROJECTS),$(eval $(call PROJECT_RULES,$(p))))

all: $(TARGETS)

$(OBJ_DIR) $(BIN_DIR):
	mkdir -p $@

$(OBJ_DIR)/%.o: %.c | $(OBJ_DIR)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

clean:
	rm -rf $(OBJ_DIR) $(BIN_DIR) pid0.bin

.PHONY: all clean