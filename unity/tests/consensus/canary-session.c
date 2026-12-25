// One reconnect trial per process. Observe the actual Unity transport and
// native prediction counters without changing the game, adapter or wire.
#define purr_session_join_consensus canary_join
#define purr_session_update canary_update
#include "../../../engine/src/session.c"
#if defined(PURR_CONSENSUS_FIXED_TEST)
#define CANARY_MODE "fixed"
#elif defined(PURR_CONSENSUS_PLAIN_TEST)
#define CANARY_MODE "adaptive"
#else
#define CANARY_MODE "margin"
#endif
#undef purr_session_join_consensus
#undef purr_session_update

enum { CANARY_TICKS = 1800 };
static struct {
    purr_transport network;
    uint64_t sent[CANARY_TICKS], latency_us[CANARY_TICKS], total_us;
    uint32_t joins, welcomes, seat, live, timed, missed, measured;
    uint32_t depth_samples, depth_sum, max_depth, run[2], again[2];
    bool invalid, done;
} probe;

static void canary_send(void *self, purr_address to, const void *data, uint32_t size)
{
    purr_reader r = {data, size, 0, false};
    if (purr_read_u8(&r) == 0x10) {
        const uint32_t tick = purr_read_u32(&r);
        if (!r.failed && tick < CANARY_TICKS) probe.sent[tick] = purr_time_now_ns();
    }
    probe.network.send(self, to, data, size);
}

static uint32_t canary_receive(void *self, purr_address *from, void *data, uint32_t capacity)
{
    const uint32_t size = probe.network.receive(self, from, data, capacity);
    if (!size || size > capacity) return size;
    // Read just the welcome and live decision headers. A history replay
    // cannot count as a second observation of an earlier connection.
    purr_reader r = {data, size, 0, false};
    const uint8_t type = purr_read_u8(&r);
    if (type == 0x80) {
        purr_read_bytes(&r, 2);
        const uint8_t seat = purr_read_u8(&r);
        if (r.failed || seat >= 2 || (probe.welcomes && probe.seat != seat)) probe.invalid = true;
        probe.seat = seat;
        probe.welcomes++;
    }
    if (probe.invalid || (type != 0x82 && type != 0x8a)) return size;
    if (type == 0x8a) {
        purr_read_u8(&r);
        probe.timed++;
    }
    const uint32_t tick = purr_read_varint(&r);
    const uint32_t changes = purr_read_u8(&r);
    purr_read_bytes(&r, 2 * changes);
    const uint8_t missing = purr_read_u8(&r);
    if (r.failed || tick >= CANARY_TICKS || ++probe.live > CANARY_TICKS) {
        probe.invalid = true;
    } else if (missing & (1u << probe.seat)) {
        probe.missed++;
    } else if (probe.sent[tick]) {
        // Opening inputs do not have an assigned tick when sent.
        const uint64_t us = (purr_time_now_ns() - probe.sent[tick]) / 1000;
        probe.latency_us[probe.measured++] = us;
        probe.total_us += us;
    }
    return size;
}

void purr_session_join_consensus(purr_session *s, purr_transport network, const purr_address relay, const void *opened,
                                 const double now)
{
    probe.joins++;
    memset(probe.sent, 0, sizeof probe.sent);
    probe.network = network;
    network.send = canary_send;
    network.receive = canary_receive;
    canary_join(s, network, relay, opened, now);
}

static int canary_compare(const void *a, const void *b)
{
    const uint64_t x = *(const uint64_t *)a, y = *(const uint64_t *)b;
    return (x > y) - (x < y);
}

static void canary_summary(void)
{
    const wchar_t *path = _wgetenv(L"PURR_TRIAL_METRICS_FILE");
    if (!path || probe.invalid || !probe.measured) return;
    FILE *file = _wfopen(path, L"wb");
    if (!file) return;
    qsort(probe.latency_us, probe.measured, sizeof probe.latency_us[0], canary_compare);
    fprintf(file, "{\"mode\":\"%s\",\"joins\":%u,\"welcomes\":%u,\"seat\":%u,"
        "\"live\":%u,\"timed\":%u,\"missed\":%u,\"measured\":%u,"
        "\"totalUs\":%.0f,\"p95Us\":%.0f,\"depthSamples\":%u,\"depthSum\":%u,"
        "\"maxDepth\":%u,\"runTicks\":%u,\"againTicks\":%u}\n",
        CANARY_MODE, probe.joins, probe.welcomes, probe.seat, probe.live, probe.timed, probe.missed, probe.measured,
        (double)probe.total_us, (double)probe.latency_us[(probe.measured * 95 - 1) / 100],
        probe.depth_samples, probe.depth_sum, probe.max_depth, probe.run[0] + probe.run[1], probe.again[0] + probe.again[1]);
    fclose(file);
}

void purr_session_update(purr_session *s, const double now)
{
    canary_update(s, now);
    if (!s->client || !s->client->consensus || !s->client->welcomed || probe.done ||
        !probe.joins || probe.joins > 2) return;
    const purr_client_status status = purr_client_status_of(s->client);
    probe.run[probe.joins - 1] = status.run_ticks;
    probe.again[probe.joins - 1] = status.again_ticks;
    if (!status.verified_tick) return;
    const uint32_t depth = status.predicted_tick - status.verified_tick;
    probe.depth_samples++;
    probe.depth_sum += depth;
    if (depth > probe.max_depth) probe.max_depth = depth;
    if (status.verified_tick == CANARY_TICKS) {
        probe.done = true;
        canary_summary();
    }
}
