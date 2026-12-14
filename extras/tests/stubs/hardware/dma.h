#pragma once
#include <stdint.h>
typedef struct { int x; } dma_channel_config;
enum { DMA_SIZE_16 = 1 };
inline int dma_claim_unused_channel(bool) { return 3; }
inline dma_channel_config dma_channel_get_default_config(int) { return {}; }
inline void channel_config_set_transfer_data_size(dma_channel_config *, int) {}
inline void channel_config_set_read_increment(dma_channel_config *, bool) {}
inline void channel_config_set_write_increment(dma_channel_config *, bool) {}
inline void channel_config_set_dreq(dma_channel_config *, int) {}
extern int g_dma_pushes; extern int g_dma_rows;
inline void dma_channel_configure(int, dma_channel_config *, volatile void *, const void *, uint32_t n, bool) { g_dma_pushes++; g_dma_rows += n / 240; }
inline bool dma_channel_is_busy(int) { return false; }
