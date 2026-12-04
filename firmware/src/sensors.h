// Tarea de sensores: lee la IMU (y luego botones, batería...) a ritmo fijo.
//
// La IMU, el PMIC (batería) y el códec de audio comparten el mismo bus I2C.
// Para que dos tareas nunca hablen por el bus a la vez, TODO el acceso I2C
// pasa por esta única tarea.
#pragma once

void sensorsStartTask();
