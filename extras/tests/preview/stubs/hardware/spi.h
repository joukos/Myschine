#pragma once
#include <stdint.h>
typedef struct { uint32_t cr0, cr1, dr, icr; } spi_hw_t;
typedef struct spi_inst spi_inst_t;
extern spi_hw_t g_spi_hw;
#define spi0 ((spi_inst_t *)0)
inline spi_hw_t *spi_get_hw(spi_inst_t *) { return &g_spi_hw; }
inline int spi_get_dreq(spi_inst_t *, bool) { return 0; }
inline bool spi_is_busy(spi_inst_t *) { return false; }
inline bool spi_is_readable(spi_inst_t *) { return false; }
#define SPI_SSPCR1_SSE_BITS 2u
#define SPI_SSPCR0_DSS_LSB 0
#define SPI_SSPCR0_DSS_BITS 0xfu
#define SPI_SSPICR_RORIC_BITS 1u
inline void hw_clear_bits(volatile uint32_t *a, uint32_t m) { *a &= ~m; }
inline void hw_set_bits(volatile uint32_t *a, uint32_t m) { *a |= m; }
inline void hw_write_masked(volatile uint32_t *a, uint32_t v, uint32_t m) { *a = (*a & ~m) | (v & m); }
