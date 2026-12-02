#include "SistemaControl.h"
// Instancia estatica: no se usa new/delete en el bucle.
SistemaControl sistema;
void setup() { sistema.iniciar(); }
void loop() { sistema.actualizar(); }
