// Pantalla. Se redibuja en su propia tarea de prioridad baja, en el otro
// núcleo, así que dibujar nunca retrasa el envío de datos.
#pragma once

void displayInit();

// Pantallas "de arranque" (se llaman antes de iniciar las tareas).
void displayShowMessage(const char* line1, const char* line2 = "");
void displayShowPortal(const char* apName);

// Pantalla de estado normal, actualizada a DISPLAY_HZ.
void displayStartTask();
