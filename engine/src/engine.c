#include "purr/engine.h"

#include "purr/preparation.h"
#include "purr/storage.h"

const purr_engine purr_engine_own = {
    .storage_bind = purr_storage_bind,
    .storage_unbind = purr_storage_unbind,
    .loops_enter = purr_loops_enter,
    .loops_leave = purr_loops_leave,
    .budget_use = purr_budget_use,
    .text_keep = purr_text_keep,
    .text_put_back = purr_text_put_back,
    .prepare = purr_preparation_run,
};
