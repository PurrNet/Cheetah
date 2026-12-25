// How long a player's messages take to PurrLay's relay and back over UDP (src/relay_udp.c), measured by relay_link.mjs:
//
//   relay_link <port on this machine> <certificate's SHA-256> <messages a second> <seconds>
//
// Every message is as an input's packet is, with its number and when it left. The relay says each back. A match can use
// one only behind those before it, so what counts is when it's heard in order, which is all this link gives.

#ifndef _WIN32
#define _DEFAULT_SOURCE
#endif

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "purr/time.h"
#include "relay_udp.h"
#include "rtc/rtc.h"

#ifdef _WIN32
#include <windows.h>
#else
#include <time.h>
#endif

#define SIZE 40u

static void rest(void)
{
#ifdef _WIN32
    Sleep(1);
#else
    nanosleep(&(struct timespec){0, 1000000}, NULL);
#endif
}

static int by_length(const void *a, const void *b)
{
    const double x = *(const double *)a, y = *(const double *)b;
    return (x > y) - (x < y);
}

static double ms(const uint64_t from, const uint64_t to)
{
    return (double)(to - from) * 1e-6;
}

int main(const int count, char **words)
{
    uint8_t certificate[32];
    if (count != 5 || strlen(words[2]) != 64u) {
        fprintf(stderr, "Use: relay_link <port> <certificate's SHA-256> <messages a second> <seconds>\n");
        return 2;
    }
    for (int i = 0; i < 32; i++) {
        const char digits[3] = {words[2][2 * i], words[2][2 * i + 1], '\0'};
        certificate[i] = (uint8_t)strtoul(digits, NULL, 16);
    }
    const uint32_t rate = (uint32_t)atoi(words[3]), most = rate * (uint32_t)atoi(words[4]);
    double *trips = calloc((size_t)most + 1u, sizeof *trips);
    purr_relay_udp *link = purr_relay_udp_open("127.0.0.1", (uint16_t)atoi(words[1]), certificate);
    if (!link || !trips || !most) return 2;
    const uint64_t asked = purr_time_now_ns();
    while (purr_relay_udp_state(link) == PURR_RELAY_UDP_CONNECTING && ms(asked, purr_time_now_ns()) < 10000.0) rest();
    if (purr_relay_udp_state(link) != PURR_RELAY_UDP_OPEN) {
        fprintf(stderr, "The relay didn't let this player in\n");
        return 1;
    }
    const uint64_t start = purr_time_now_ns();
    printf("in after %.0f ms, ", ms(asked, start));
    uint32_t sent = 0, heard = 0;
    uint64_t last = start;
    while (heard < most && ms(last, purr_time_now_ns()) < 10000.0) {
        const uint64_t now = purr_time_now_ns();
        while (sent < most && now - start >= (uint64_t)sent * 1000000000u / rate) {
            uint8_t m[SIZE] = {0x10u};
            memcpy(m + 4, &sent, 4);
            memcpy(m + 8, &now, 8);
            purr_relay_udp_send(link, m, SIZE);
            sent++;
        }
        const int state = purr_relay_udp_state(link); // Which sends what was said
        uint8_t m[1200];
        for (uint32_t size; (size = purr_relay_udp_receive(link, m, sizeof m)) != 0;) {
            uint32_t number;
            uint64_t left;
            memcpy(&number, m + 4, 4);
            memcpy(&left, m + 8, 8);
            if (size != SIZE || number != heard) {
                printf("message %u came where %u was due\n", (unsigned)number, (unsigned)heard);
                return 1;
            }
            last = purr_time_now_ns();
            trips[heard++] = ms(left, last);
        }
        if (state == PURR_RELAY_UDP_CLOSED) break;
        rest();
    }
    qsort(trips, heard, sizeof *trips, by_length);
    printf("%u of %u heard in order, there and back %.1f ms in the middle, %.1f for 95 of 100, %.1f for 99, %.1f at worst\n",
           (unsigned)heard, (unsigned)most, trips[heard / 2u], trips[heard * 95u / 100u], trips[heard * 99u / 100u],
           trips[heard ? heard - 1u : 0u]);
    const uint64_t leaving = purr_time_now_ns();
    while (!purr_relay_udp_finish(link, ms(leaving, purr_time_now_ns()) > 2000.0)) {
        uint8_t late[6144];
        while (purr_relay_udp_receive(link, late, sizeof late)) {
        }
        rest();
    }
    free(trips);
    return heard == most ? 0 : 1;
}
