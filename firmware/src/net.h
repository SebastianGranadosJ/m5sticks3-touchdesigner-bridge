// Network: Wi-Fi (with a setup portal), TouchDesigner discovery and OSC
// send/receive over UDP.
#pragma once
#include "settings.h"

// Connects to the saved Wi-Fi. If there is no saved network (or it fails), it
// opens the "S3-Setup" portal and waits for the user to configure it. Blocks
// until connected.
void netConnectWifi(Settings& settings);

// Starts the network task: sends data at SEND_HZ, looks for TD and listens for commands.
void netStartTask();
