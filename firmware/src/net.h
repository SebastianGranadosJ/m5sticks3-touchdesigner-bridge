// Red: Wi-Fi (con portal de configuración), descubrimiento de TouchDesigner
// y envío/recepción de OSC por UDP.
#pragma once
#include "settings.h"

// Conecta al Wi-Fi guardado. Si no hay red guardada (o falla), abre el portal
// "S3-Setup" y espera a que el usuario la configure. Bloquea hasta conectar.
void netConnectWifi(Settings& settings);

// Arranca la tarea de red: envía los datos a SEND_HZ, busca a TD y escucha comandos.
void netStartTask();
