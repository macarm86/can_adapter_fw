/**
 * @file    app.h
 * @brief   Application entry point.
 */
#ifndef APP_H
#define APP_H

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Entry function of the "app" task, the only task created by STM32CubeMX
 * (Core/Src/app_freertos.c). It creates the other tasks and RTOS objects of
 * the application, then drives the status LED.
 *
 * CubeMX generates a weak stub with the same name; this definition replaces
 * it at link time. The stub calls fault_halt() so that a missing definition
 * shows up as a fast blinking LED instead of a silently idle board.
 */
void app_task(void *argument);

#ifdef __cplusplus
}
#endif

#endif /* APP_H */
