#include "SistemaControl.h"
#include <SPI.h>
#include <cstring>

void SistemaControl::iniciarPitidosAutorizacion() {

    if (alarmaIntrusionActiva) {
        return;
    }

    pitidosActivos = true;
    fasePitido = 1;
    tiempoPitido = millis();

    salidaAlarma->activar();

    Serial.println("Dos pitidos de autorizacion");
}

void SistemaControl::actualizarPitidos() {

    if (!pitidosActivos || alarmaIntrusionActiva) {
        return;
    }

    unsigned long ahora = millis();

    switch (fasePitido) {

        case 1:

            if (ahora - tiempoPitido >= DURACION_PITIDO) {

                salidaAlarma->desactivar();

                fasePitido = 2;
                tiempoPitido = ahora;
            }
            break;

        case 2:

            if (ahora - tiempoPitido >= PAUSA_PITIDO) {

                salidaAlarma->activar();

                fasePitido = 3;
                tiempoPitido = ahora;
            }
            break;

        case 3:

            if (ahora - tiempoPitido >= DURACION_PITIDO) {

                salidaAlarma->desactivar();

                fasePitido = 0;
                pitidosActivos = false;
            }
            break;
    }
}

void SistemaControl::bloquearAcceso() {

    if (servoConectado) salidaCerradura->desactivar();

    accesoActivo = false;
    puertaFueAbierta = false;
    alertaPuertaEmitida = false;
    cierrePendiente = false;

    Serial.println("==========================");
    Serial.println("PUERTA BLOQUEADA");
    Serial.println("Servo enviado a 0 grados");
    Serial.println("==========================");
}

void SistemaControl::autorizarAcceso() {
    if (!servoConectado || sensorPuerta.getEstadoPuerta()) {
        Serial.println("Acceso rechazado: servo no disponible o puerta abierta");
        return;
    }

    if (alarmaIntrusionActiva) {

        Serial.println(
            "Alarma activa: acceso temporalmente bloqueado"
        );

        return;
    }

    if (accesoActivo) {

        Serial.println("Acceso ya activo");
        return;
    }

    salidaCerradura->activar();

    accesoActivo = true;
    puertaFueAbierta = false;
    alertaPuertaEmitida = false;
    cierrePendiente = false;

    inicioAcceso = millis();

    iniciarPitidosAutorizacion();

    Serial.println("==========================");
    Serial.println("ACCESO AUTORIZADO");
    Serial.println("Servo enviado a 90 grados");
    Serial.println("LED VERDE ENCENDIDO");
    Serial.println("==========================");
}

void SistemaControl::denegarAcceso() {

    Serial.println("ACCESO DENEGADO");
    Serial.println("Tarjeta no autorizada");

    if (!alarmaIntrusionActiva && !pitidosActivos) {

        alarma.emitir_alerta();
    }
}

void SistemaControl::revisarTarjeta() {

    if (!rfid.consumirTarjeta()) return;
    const String& uid = rfid.ultimoUID();

    Serial.print("Tarjeta detectada: ");
    Serial.println(uid);

    if (rfid.validar_uid(uid)) {

        autorizarAcceso();

    } else {

        denegarAcceso();
    }
}

void SistemaControl::detectarIntrusion(bool puertaAbierta) {

    unsigned long ahora = millis();

    if (puertaAbierta &&
        !puertaAbiertaAnterior &&
        !accesoActivo &&
        !alarmaIntrusionActiva) {

        pitidosActivos = false;
        fasePitido = 0;

        alarmaIntrusionActiva = true;
        inicioAlarmaIntrusion = ahora;

        salidaAlarma->activar();

        Serial.println("==========================");
        Serial.println("ALERTA DE SEGURIDAD");
        Serial.println("PUERTA ABIERTA SIN RFID");
        Serial.println("BUZZER ACTIVADO: 10 SEG");
        Serial.println("LED ROJO PARPADEANDO");
        Serial.println("==========================");
    }

    if (alarmaIntrusionActiva &&
        ahora - inicioAlarmaIntrusion >=
        DURACION_ALARMA_INTRUSION) {

        salidaAlarma->desactivar();

        alarmaIntrusionActiva = false;

        Serial.println("==========================");
        Serial.println("ALARMA FINALIZADA");
        Serial.println("Buzzer apagado");
        Serial.println("==========================");
    }

    puertaAbiertaAnterior = puertaAbierta;
}

void SistemaControl::supervisarPuerta(bool puertaAbierta) {

    unsigned long ahora = millis();

    detectarIntrusion(puertaAbierta);

    if (!accesoActivo) {
        return;
    }

    if (puertaAbierta && !puertaFueAbierta) {

        puertaFueAbierta = true;
        inicioPuertaAbierta = ahora;

        Serial.println("==========================");
        Serial.println("PUERTA ABIERTA");
        Serial.println("Acceso autorizado");
        Serial.println("Servo permanece a 90 grados");
        Serial.println("==========================");
    }

    if (puertaFueAbierta &&
        !puertaAbierta &&
        !cierrePendiente) {

        cierrePendiente = true;

        inicioEsperaCierre = ahora;

        Serial.println("==========================");
        Serial.println("PUERTA CERRADA");
        Serial.println("Esperando 1 segundo");
        Serial.println("==========================");
    }

    if (cierrePendiente && puertaAbierta) {

        cierrePendiente = false;

        Serial.println(
            "Puerta reabierta: cierre cancelado"
        );
    }

    if (cierrePendiente &&
        !puertaAbierta &&
        ahora - inicioEsperaCierre >= RETARDO_CIERRE) {

        bloquearAcceso();
        return;
    }

    if (!puertaFueAbierta &&
        ahora - inicioAcceso >= TIEMPO_ACCESO) {

        Serial.println("Tiempo de acceso agotado");

        bloquearAcceso();
        return;
    }

    if (puertaFueAbierta &&
        puertaAbierta &&
        !alertaPuertaEmitida &&
        ahora - inicioPuertaAbierta >=
        TIEMPO_MAX_ABIERTO) {

        Serial.println(
            "ALERTA: PUERTA ABIERTA MAS DE 15 SEG"
        );

        if (!alarmaIntrusionActiva && !pitidosActivos) {

            alarma.emitir_alerta();
        }

        alertaPuertaEmitida = true;
    }
}

void SistemaControl::actualizarAlarmas() {

    if (!alarmaIntrusionActiva && !pitidosActivos) {

        alarma.actualizar();
    }
}

void SistemaControl::actualizarIndicadores() {

    unsigned long ahora = millis();

    if (alarmaIntrusionActiva) {

        bool estadoRojo =
            ((ahora / INTERVALO_PARPADEO) % 2) == 0;

        digitalWrite(
            LED_ROJO,
            estadoRojo ? HIGH : LOW
        );

        digitalWrite(LED_VERDE, LOW);
    }

    else if (accesoActivo) {

        digitalWrite(LED_ROJO, LOW);
        digitalWrite(LED_VERDE, HIGH);
    }

    else {

        digitalWrite(LED_ROJO, HIGH);
        digitalWrite(LED_VERDE, LOW);
    }
}

void SistemaControl::iniciar() {

    Serial.begin(BAUDIOS);

    pinMode(LED_VERDE, OUTPUT);
    pinMode(LED_ROJO, OUTPUT);

    digitalWrite(LED_VERDE, LOW);
    digitalWrite(LED_ROJO, HIGH);

    SPI.begin(RFID_SCK, RFID_MISO, RFID_MOSI, RFID_SS);

    for (NodoIoT* nodo : nodos) {
        bool ok = nodo->conectar();
        if (nodo == &cerradura) servoConectado = ok;
    }

    sensorPuerta.sondear();
    puertaAbiertaAnterior = false; // Detectar también una puerta abierta al arrancar.

    Serial.println("==========================");
    Serial.println("CONTROL DE ACCESO RFID");
    Serial.println("ETAPA 3 - POO + HMI");
    Serial.println("ESP32");
    Serial.println("==========================");

    if (servoConectado) {

        Serial.println("Servo inicializado: GPIO 14");

    } else {

        Serial.println("ERROR AL INICIALIZAR SERVO");
    }

    Serial.println("LED rojo: GPIO 33");
    Serial.println("LED verde: GPIO 32");
    Serial.println("Retardo de cierre: 1 segundo");
    Serial.println("Alarma de intrusion: 10 segundos");
    Serial.println("Sistema listo");
    Serial.println("==========================");
}

void SistemaControl::actualizar() {

    for (NodoIoT* nodo : nodos) nodo->sondear();
    bool puertaAbierta = sensorPuerta.getEstadoPuerta();

    supervisarPuerta(puertaAbierta);

    revisarTarjeta();

    actualizarPitidos();

    actualizarAlarmas();

    actualizarIndicadores();
    recibirComandos();
    if (millis() - ultimaTelemetria >= INTERVALO_HMI) {
        ultimaTelemetria = millis();
        enviarEstado();
    }
}


void SistemaControl::enviarEstado() {
    Serial.printf("ESTADO|puerta=%d|cerradura=%d|alarma=%d|intrusion=%d|acceso=%d|servo_ok=%d|angulo=%d|verde=%d|rojo=%d|heap=%lu\n",
        sensorPuerta.getEstadoPuerta(), cerradura.getEstado(), alarma.getEstadoAlarma(),
        alarmaIntrusionActiva, accesoActivo, servoConectado, cerradura.getAngulo(),
        digitalRead(LED_VERDE), digitalRead(LED_ROJO), (unsigned long) ESP.getFreeHeap());
}

void SistemaControl::procesarComando() {
    if (!strcmp(comando, "ESTADO")) {
        enviarEstado();
    } else if (!strcmp(comando, "NODOS")) {
        for (NodoIoT* nodo : nodos) nodo->enviar_telemetria();
    } else if (!strcmp(comando, "CERRAR")) {
        if (!servoConectado || sensorPuerta.getEstadoPuerta() || alarmaIntrusionActiva) {
            Serial.println("EVENTO|Cierre remoto rechazado: revise puerta, servo o alarma");
        } else {
            bloquearAcceso();
            Serial.println("EVENTO|Cierre remoto ejecutado");
        }
    } else if (!strcmp(comando, "ALARMA_PRUEBA")) {
        if (alarmaIntrusionActiva || pitidosActivos || alarma.getEstadoAlarma()) {
            Serial.println("EVENTO|Prueba de buzzer no disponible");
        } else {
            alarma.emitir_alerta();
            Serial.println("EVENTO|Prueba remota de buzzer (500 ms)");
        }
    } else {
        Serial.println("EVENTO|Comando no reconocido");
    }
}

void SistemaControl::recibirComandos() {
    // Limite de bytes por iteracion para no monopolizar el bucle.
    for (int i = 0; i < 32 && Serial.available(); ++i) {
        char c = (char) Serial.read();
        if (c == '\r') continue;
        if (c == '\n') {
            if (!descartarComando && longitudComando) {
                comando[longitudComando] = '\0';
                procesarComando();
            }
            longitudComando = 0;
            descartarComando = false;
        } else if (!descartarComando) {
            if (longitudComando < sizeof(comando) - 1) comando[longitudComando++] = c;
            else descartarComando = true;
        }
    }
}
