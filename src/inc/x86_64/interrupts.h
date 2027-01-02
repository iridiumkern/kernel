#pragma once

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>

void idt_set_descriptor(uint8_t vector, void* isr, uint8_t flags);

#ifdef __cplusplus
}
#endif