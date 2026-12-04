// Micrófono: nivel (RMS, pico, dB), 16 bandas de frecuencia (FFT) y un
// detector simple de golpes de bajo ("beat").
//
// El micrófono MEMS pasa por el códec ES8311 y llega por I2S. M5Unified lo
// graba en segundo plano; esta tarea procesa cada bloque de 256 muestras
// (16 ms a 16 kHz) en cuanto llega.
#pragma once

// Configura e inicia el micrófono. Llamar en setup(), ANTES de arrancar las
// tareas: el arranque del códec usa el bus I2C compartido con la IMU.
bool audioBegin();

void audioStartTask();
