#include "SistemaControl.h"
#include "MonitorWiFi.h"
// Instancia estatica: no se usa new/delete en el bucle.
SistemaControl sistema;
void setup() { sistema.iniciar(); MonitorWiFi::iniciar(); }
void loop() { sistema.actualizar(); }
