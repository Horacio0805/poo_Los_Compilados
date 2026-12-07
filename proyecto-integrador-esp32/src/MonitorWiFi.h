#pragma once
#include <Arduino.h>
namespace MonitorWiFi {
    void iniciar();
    void publicar(const char* trama);
    void evento(const char* texto);
    bool recibir(char (&orden)[48]);
}
