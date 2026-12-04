// Sensor task: reads the IMU, buttons, battery and temperature at a fixed rate.
//
// The IMU, the PMIC (battery and buttons) and the audio codec share the same
// I2C bus. So that two tasks never talk on the bus at the same time, ALL I2C
// access goes through this single task.
#pragma once

void sensorsStartTask();
