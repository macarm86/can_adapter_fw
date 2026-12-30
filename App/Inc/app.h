/**
 * @file    app.h
 * @brief   Application entry points, called from main.c.
 */
#ifndef APP_H
#define APP_H

#ifdef __cplusplus
extern "C" {
#endif

/** Called once after all MX_xxx_Init() peripherals are initialised. */
void app_init(void);

/** Called repeatedly from the main loop. Must not block. */
void app_process(void);

#ifdef __cplusplus
}
#endif

#endif /* APP_H */
