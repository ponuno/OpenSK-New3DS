#pragma once
#include <3ds.h>

/* 0: baseline; 1: request 30% on Core 1; 2: move both readers to Core 2.
 * The probe still measures all four cores before the readers start. */
extern unsigned ctr_mode160;
extern int ctr_reader160;
Result ctr_limit160(void);
