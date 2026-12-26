#pragma once

/* Pick up a crash recorded before the last restart. Call once at startup. */
void fault_init(void);

/* Print the previous crash, if there was one. */
void fault_report(void);
