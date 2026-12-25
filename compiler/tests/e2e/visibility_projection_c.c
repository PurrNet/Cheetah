#include "purr/rows.h"

uint32_t visibility_present_rows;
uint32_t visibility_absent_rows;

void CountPresent(purr_rows *rows)
{
    visibility_present_rows += purr_rows_count(rows);
}

void CountAbsent(purr_rows *rows)
{
    visibility_absent_rows += purr_rows_count(rows);
}
