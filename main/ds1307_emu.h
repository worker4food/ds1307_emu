#pragma once

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Initialize and start the read-only DS1307 I2C slave emulator.
 *        Safe to call multiple times (no-op if already initialized).
 */
void ds1307_emu_init(void);

/**
 * @brief Check if the DS1307 I2C slave peripheral is currently active.
 * 
 * @return true if active, false otherwise.
 */
bool ds1307_emu_is_active(void);

#ifdef __cplusplus
}
#endif
