#include <x86_64/interrupts.h>
#include <x86_64/io.h>
#include <stdint.h>

#define LAPIC_EOI            0x0B0U
#define LAPIC_SVR            0x0F0U
#define LAPIC_LVT_TIMER      0x320U
#define LAPIC_TIMER_INIT     0x380U
#define LAPIC_TIMER_CURR     0x390U
#define LAPIC_TIMER_DIV      0x3E0U

#define LAPIC_SVR_ENABLE     (1U << 8)
#define LAPIC_LVT_MASKED     (1U << 16)
#define LAPIC_TIMER_PERIODIC (1U << 17)

#define PIT_CH2_DATA         0x42U
#define PIT_CMD              0x43U
#define PIT_PORT_B           0x61U
#define PIT_TICK_HZ          1193182U

// NMI shit
#define LAPIC_LVT_LINT0      0x350u
#define LAPIC_LVT_LINT1      0x360u
#define LAPIC_DELIV_NMI      (4u << 8)
#define LAPIC_TRIG_LEVEL     (1u << 15)
#define LAPIC_POL_ACTIVE_LOW (1u << 13)

static volatile uint8_t *lapic_virt;

static inline void lapic_write(volatile uint8_t *base, uint32_t reg, uint32_t val) {
    *(volatile uint32_t *)(base + reg) = val;
}

static inline uint32_t lapic_read(volatile uint8_t *base, uint32_t reg) {
    return *(volatile uint32_t *)(base + reg);
}

void lapic_timer_init(uint8_t vector) {
    const uint16_t pit_10ms = (uint16_t)(PIT_TICK_HZ / 100U); // ~11932 ticks

    // Enable LAPIC and mask timer during calibration
    lapic_write(lapic_virt, LAPIC_SVR, LAPIC_SVR_ENABLE | 0xFFU);
    lapic_write(lapic_virt, LAPIC_LVT_TIMER, LAPIC_LVT_MASKED | vector);
    lapic_write(lapic_virt, LAPIC_TIMER_DIV, 0x3U); // divider = 16

    // Configure PIT channel 2: one-shot (mode 0), lobyte/hibyte, binary
    uint8_t port_b = inb(PIT_PORT_B);
    port_b = (uint8_t)((port_b & ~0x02U) | 0x01U); // gate high, speaker off
    outb(PIT_PORT_B, port_b);

    outb(PIT_CMD, 0xB0U);
    outb(PIT_CH2_DATA, (uint8_t)(pit_10ms & 0xFFU));
    outb(PIT_CH2_DATA, (uint8_t)((pit_10ms >> 8) & 0xFFU));

    // Reset gate edge to arm the 10 ms countdown, then start LAPIC from max
    outb(PIT_PORT_B, (uint8_t)(port_b & ~0x01U));
    outb(PIT_PORT_B, port_b);
    lapic_write(lapic_virt, LAPIC_TIMER_INIT, 0xFFFFFFFFU);

    // Spin until PIT channel 2 OUT pin (bit 5) goes high
    while ((inb(PIT_PORT_B) & 0x20U) == 0U) {
        __asm__ volatile ("pause");
    }

    // Stop counting and compute elapsed ticks over the 10 ms window
    lapic_write(lapic_virt, LAPIC_LVT_TIMER, LAPIC_LVT_MASKED | vector);
    uint32_t curr = lapic_read(lapic_virt, LAPIC_TIMER_CURR);
    uint32_t elapsed_10ms = 0xFFFFFFFFU - curr;

    // Divide by 10 for ~1 ms periodic ticks (clamp to >= 1)
    uint32_t ticks_1ms = elapsed_10ms / 10U;
    if (ticks_1ms == 0U) {
        ticks_1ms = 1U;
    }

    // Re-arm in periodic mode at ~1 ms
    lapic_write(lapic_virt, LAPIC_TIMER_DIV, 0x3U);
    lapic_write(lapic_virt, LAPIC_LVT_TIMER, LAPIC_TIMER_PERIODIC | vector);
    lapic_write(lapic_virt, LAPIC_TIMER_INIT, ticks_1ms);
}

extern "C" void lapic_stub(void);

void nmi_init(uint8_t lint) {
    uint32_t reg = 0;

    if (lint == 0) {
        reg = LAPIC_LVT_LINT0;
    } else if (lint == 1) {
        reg = LAPIC_LVT_LINT1;
    } else {
        return;
    }

    uint32_t val = LAPIC_DELIV_NMI;
    lapic_write(lapic_virt, reg, val);
}

void lapic_init(uint8_t* lapic) {
    lapic_virt = lapic;
    idt_set_descriptor(0x40, (void*)lapic_stub, 0x8E);
    lapic_timer_init(0x40);
}

extern "C" void lapic_eoi(void) {
    lapic_write(lapic_virt, LAPIC_EOI, 0);
}