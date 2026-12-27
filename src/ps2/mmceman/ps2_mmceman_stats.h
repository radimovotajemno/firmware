#pragma once

#include <stdbool.h>
#include <stdint.h>

/* Lightweight MMCE read statistics, written to .sd2psx/mmce_stats.txt when idle. */
void ps2_mmceman_stats_read_begin(uint32_t bytes_already_read);
void ps2_mmceman_stats_sd(int bytes, uint32_t us);
void ps2_mmceman_stats_read_end(uint32_t bytes_read_total, bool aborted, bool sd_error);
void ps2_mmceman_stats_timeout(void);
void ps2_mmceman_stats_task(void);
