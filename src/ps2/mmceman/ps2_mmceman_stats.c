#include "ps2_mmceman_stats.h"

#include <stdio.h>
#include <string.h>
#include <sys/_default_fcntl.h>

#include "pico/time.h"
#include "sd.h"

#include "ps2_cardman.h"
#include "ps2_mmceman_fs.h"

#define STATS_PATH          ".sd2psx/mmce_stats.txt"
#define STATS_IDLE_US       (5 * 1000 * 1000)
#define STATS_WINDOW_US     (1000 * 1000)
#define STATS_WINDOW_GAP_US (250 * 1000)

static struct {
    uint64_t rd_bytes;
    uint64_t rd_us;
    uint32_t rd_ops;
    uint32_t rd_aborts;
    uint32_t sd_errors;
    uint64_t sd_bytes;
    uint64_t sd_us;
    uint32_t sd_max_us;
    uint32_t peak_bps;
} st;

static volatile uint32_t st_timeouts;
static uint64_t op_t0;
static uint32_t op_start_bytes;
static uint64_t win_t0;
static uint64_t win_last_end;
static uint32_t win_bytes;
static uint64_t last_activity;
static bool dirty;

void ps2_mmceman_stats_read_begin(uint32_t bytes_already_read) {
    op_t0 = time_us_64();
    op_start_bytes = bytes_already_read;
    if ((win_bytes == 0) || ((op_t0 - win_last_end) > STATS_WINDOW_GAP_US)) {
        win_bytes = 0;
        win_t0 = op_t0;
    }
}

void ps2_mmceman_stats_sd(int bytes, uint32_t us) {
    if (bytes > 0)
        st.sd_bytes += (uint32_t)bytes;
    st.sd_us += us;
    if (us > st.sd_max_us)
        st.sd_max_us = us;
}

void ps2_mmceman_stats_read_end(uint32_t bytes_read_total, bool aborted, bool sd_error) {
    uint64_t now = time_us_64();
    uint32_t bytes = bytes_read_total - op_start_bytes;

    st.rd_ops++;
    st.rd_bytes += bytes;
    st.rd_us += (now - op_t0);
    if (aborted)
        st.rd_aborts++;
    if (sd_error)
        st.sd_errors++;

    win_bytes += bytes;
    win_last_end = now;
    if ((now - win_t0) >= STATS_WINDOW_US) {
        uint32_t bps = (uint32_t)(((uint64_t)win_bytes * 1000000ULL) / (now - win_t0));
        if (bps > st.peak_bps)
            st.peak_bps = bps;
        win_bytes = 0;
    }

    last_activity = now;
    dirty = true;
}

void ps2_mmceman_stats_timeout(void) {
    st_timeouts++;
}

void ps2_mmceman_stats_task(void) {
    static uint32_t written_timeouts;
    char buf[512];
    int len, fd;

    if (!dirty && (written_timeouts == st_timeouts))
        return;
    if (!ps2_mmceman_fs_idle() || !ps2_cardman_is_idle())
        return;
    if ((time_us_64() - last_activity) < STATS_IDLE_US)
        return;

    uint32_t avg_kbps = st.rd_us ? (uint32_t)((st.rd_bytes * 1000ULL) / st.rd_us) : 0;
    uint32_t sd_kbps = st.sd_us ? (uint32_t)((st.sd_bytes * 1000ULL) / st.sd_us) : 0;
    uint32_t sd_share = st.rd_us ? (uint32_t)((st.sd_us * 100ULL) / st.rd_us) : 0;

    len = snprintf(buf, sizeof(buf),
                   "MMCE read statistics since power-on\r\n"
                   "read_ops=%lu\r\n"
                   "read_kB=%lu\r\n"
                   "avg_read_kB_per_s=%lu\r\n"
                   "peak_1s_kB_per_s=%lu\r\n"
                   "sd_avg_kB_per_s=%lu\r\n"
                   "sd_time_share_pct=%lu\r\n"
                   "sd_slowest_chunk_us=%lu\r\n"
                   "aborted_reads=%lu\r\n"
                   "sd_read_errors=%lu\r\n"
                   "bus_timeouts=%lu\r\n",
                   (unsigned long)st.rd_ops,
                   (unsigned long)(st.rd_bytes / 1000ULL),
                   (unsigned long)avg_kbps,
                   (unsigned long)(st.peak_bps / 1000U),
                   (unsigned long)sd_kbps,
                   (unsigned long)sd_share,
                   (unsigned long)st.sd_max_us,
                   (unsigned long)st.rd_aborts,
                   (unsigned long)st.sd_errors,
                   (unsigned long)st_timeouts);

    dirty = false;
    written_timeouts = st_timeouts;
    last_activity = time_us_64();

    if (len <= 0)
        return;
    if (len > (int)sizeof(buf))
        len = sizeof(buf);

    fd = sd_open(STATS_PATH, O_RDWR | O_CREAT | O_TRUNC);
    if (fd < 0)
        return;
    sd_write(fd, buf, (size_t)len);
    sd_close(fd);
}
