// Screen. It is redrawn by its own low-priority task on the other core, so
// drawing never delays sending data.
#pragma once

void displayInit();

// "Boot" screens (called before the tasks start).
void displayShowMessage(const char* line1, const char* line2 = "");
void displayShowPortal(const char* apName);

// Normal status screen, refreshed at DISPLAY_HZ.
void displayStartTask();
