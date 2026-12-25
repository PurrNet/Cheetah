#pragma once

#include "transcript.h"

bool cr_validation(uint32_t seed, const purr_writer *log, uint32_t winner, int32_t score, uint64_t final);
#ifdef PURR_LOCAL_CONSENSUS
int cr_validate_local(bool measure, bool departure);
#endif
