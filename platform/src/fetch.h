#pragma once

// Web.Fetch on desktop and Android (fetch.c): the provider's part of it
// (purr_io's fetch_begin, fetch_poll and fetch_forget, see purr/io.h), which
// platform/src/io.c hands out. The web has the page's (purr_web.h).

#include <stdbool.h>
#include <stdint.h>

#include "purr/io.h"

uint32_t purr_fetch_begin(const char *url);
bool purr_fetch_poll(uint32_t ticket, purr_io_error *error, uint8_t **data, uint32_t *size);
void purr_fetch_forget(uint32_t ticket);

// Web.Request's Send (purr_io's request_begin and request_poll): a request
// with a method, headers and a body, whose answer is its result whatever its
// status. Its ticket is a fetch's: purr_fetch_forget lets it go. `timeout`
// is the seconds it may take, 0 for no limit: past them its poll is
// PURR_IO_TIMED_OUT, and its thread stops where it next looks.
uint32_t purr_request_begin(const char *method, const char *url, const char *headers, const uint8_t *body, uint32_t size,
                            float timeout);
// A GET that goes nowhere but `url`: a redirect is its answer, for one whose headers are nobody else's to read
uint32_t purr_request_direct_begin(const char *url, const char *headers, float timeout);
bool purr_request_poll(uint32_t ticket, purr_io_error *error, int32_t *status, uint8_t **data, uint32_t *size);
// How many seconds the one that's done took, however late its poll is: asked before the poll that lets the ticket go
double purr_request_took(uint32_t ticket);
