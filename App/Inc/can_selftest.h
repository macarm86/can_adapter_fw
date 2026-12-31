/**
 * @file    can_selftest.h
 * @brief   CAN driver test, built only with -DFW_CAN_SELFTEST=ON.
 */
#ifndef CAN_SELFTEST_H
#define CAN_SELFTEST_H

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Test the driver and leave the results in can_selftest_result, to be read
 * with a debugger. Call from a task; leaves CAN running in normal mode.
 */
void can_selftest_run(void);

#ifdef __cplusplus
}
#endif

#endif /* CAN_SELFTEST_H */
