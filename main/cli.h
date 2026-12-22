#pragma once

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Initialize the ESP console REPL and register serial CLI commands
 *        ("wifi" and "status").
 */
void cli_start(void);

#ifdef __cplusplus
}
#endif
