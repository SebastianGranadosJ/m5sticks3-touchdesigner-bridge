// Microphone: level (RMS, peak, dB), 16 frequency bands (FFT) and a simple
// bass-hit ("beat") detector.
//
// The MEMS microphone goes through the ES8311 codec and arrives over I2S.
// M5Unified records in the background; this task processes each block of 256
// samples (16 ms at 16 kHz) as soon as it arrives.
#pragma once

// Configures and starts the microphone. Call it in setup(), BEFORE starting
// the tasks: starting the codec uses the I2C bus shared with the IMU.
bool audioBegin();

void audioStartTask();
