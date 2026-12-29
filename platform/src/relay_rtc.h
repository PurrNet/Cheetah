#pragma once

// A room's messages to and from PurrLay's relay over WebRTC (relay_rtc.c), for purrlay.c on every system but the web,
// whose pages have their browser's (purr.js). Over a WebSocket one lost packet holds up everything behind it for a round
// trip or more, and a few of them slow the whole connection down; here a lost datagram is lost, and the next one isn't
// late for it, as over UDP.
//
// The relay's gateway has four channels, PurrNet's transport's kinds of delivery. Two are used: one that is reliable and
// in order, for what a room says to its relay and back, and one like UDP, for datagrams.

#include <stdbool.h>
#include <stdint.h>

typedef struct purr_relay_rtc purr_relay_rtc;
enum { PURR_RELAY_RTC_CONNECTING, PURR_RELAY_RTC_OPEN, PURR_RELAY_RTC_CLOSED };

#define PURR_RELAY_RTC_MESSAGE_MOST 1232u // The longest message it sends

// Whether `url` is where a balancer takes offers for one of its relays: at its own address (no `/` at its end) and
// nowhere else
bool purr_relay_rtc_url(const char *balancer, const char *url);
// Offers itself at `url` (POST, and the answer is the gateway's), then connects on a thread of its own, which also keeps
// it up however long a frame takes. NULL where that can't start.
purr_relay_rtc *purr_relay_rtc_open(const char *url);
// Asks for the answer too: once a frame until it's open. Closed once what came before that was received
int purr_relay_rtc_state(purr_relay_rtc *u);
// Reliably and in order, or as a datagram: lost where the way there is full
void purr_relay_rtc_send(purr_relay_rtc *u, bool reliable, const void *data, uint32_t size);
// The next message's size, 0 for none, whether it came reliably, and when: seconds, by rtc_now. Longer ones than
// `capacity` are dropped.
uint32_t purr_relay_rtc_receive(purr_relay_rtc *u, void *out, uint32_t capacity, bool *reliable, double *arrived);
// Closes it, behind what was sent reliably: true once the relay knows, or with `now` at once, and it's freed
bool purr_relay_rtc_finish(purr_relay_rtc *u, bool now);
