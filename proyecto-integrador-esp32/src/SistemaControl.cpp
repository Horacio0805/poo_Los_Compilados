#include "SistemaControl.h"
#include "MonitorWiFi.h"
#include <SPI.h>
#include <cstring>
#include <cstdlib>

namespace {
void registrarEvento(const char* texto) {
    Serial.println(texto);
    MonitorWiFi::evento(texto);
}
}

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
    registrarEvento("PUERTA BLOQUEADA");
    if (servoConectado) Serial.printf("Servo enviado a %d grados\n", cerradura.getAngulo());
    Serial.println("==========================");
}

void SistemaControl::autorizarAcceso() {
    if (!servoConectado || sensorPuerta.getEstadoPuerta()) {
        Serial.println("Acceso rechazado: servo no disponible o puerta abierta");
        return;
    }

    if (alarmaIntrusionActiva) {

        registrarEvento("Alarma activa: acceso temporalmente bloqueado");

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
    registrarEvento("ACCESO AUTORIZADO");
    Serial.printf("Servo enviado a %d grados\n", cerradura.getAngulo());
    Serial.println("LED VERDE ENCENDIDO");
    Serial.println("==========================");
}

void SistemaControl::denegarAcceso() {

    registrarEvento("ACCESO DENEGADO");
    Serial.println("Tarjeta no autorizada");

    if (!alarmaIntrusionActiva && !pitidosActivos) {

        alarma.emitir_alerta();
    }
}

void SistemaControl::revisarTarjeta() {

    if (!rfid.consumirTarjeta()) return;
    const String& uid = rfid.ultimoUID();

    char eventoTarjeta[80];
    snprintf(eventoTarjeta, sizeof(eventoTarjeta), "Tarjeta detectada: %s", uid.c_str());
    registrarEvento(eventoTarjeta);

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
        registrarEvento("ALERTA DE SEGURIDAD");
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
        registrarEvento("ALARMA FINALIZADA");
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
        registrarEvento("PUERTA ABIERTA");
        Serial.println("Acceso autorizado");
        Serial.printf("Servo permanece a %d grados\n", cerradura.getAngulo());
        Serial.println("==========================");
    }

    if (puertaFueAbierta &&
        !puertaAbierta &&
        !cierrePendiente) {

        cierrePendiente = true;

        inicioEsperaCierre = ahora;

        Serial.println("==========================");
        registrarEvento("PUERTA CERRADA");
        Serial.println("Esperando 1 segundo");
        Serial.println("==========================");
    }

    if (cierrePendiente && puertaAbierta) {

        cierrePendiente = false;

        registrarEvento("Puerta reabierta: cierre cancelado");
    }

    if (cierrePendiente &&
        !puertaAbierta &&
        ahora - inicioEsperaCierre >= RETARDO_CIERRE) {

        bloquearAcceso();
        return;
    }

    if (!puertaFueAbierta &&
        ahora - inicioAcceso >= TIEMPO_ACCESO) {

        registrarEvento("Tiempo de acceso agotado");

        bloquearAcceso();
        return;
    }

    if (puertaFueAbierta &&
        puertaAbierta &&
        !alertaPuertaEmitida &&
        ahora - inicioPuertaAbierta >=
        TIEMPO_MAX_ABIERTO) {

        registrarEvento("ALERTA: PUERTA ABIERTA MAS DE 15 SEG");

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

void SistemaControl::actualizarLEDVerde(bool encendido) {
    const int duty = encendido ? (brilloVerde * 255 + 50) / 100 : 0;
    if (duty == ultimoDutyVerde) return;
    if (pwmDisponible) {
        if (!ledcWrite(LED_VERDE, duty)) return;
    } else {
        digitalWrite(LED_VERDE, encendido ? HIGH : LOW);
    }
    ultimoDutyVerde = duty;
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

        actualizarLEDVerde(false);
    }

    else if (accesoActivo) {

        digitalWrite(LED_ROJO, LOW);
        actualizarLEDVerde(true);
    }

    else {

        digitalWrite(LED_ROJO, HIGH);
        actualizarLEDVerde(false);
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

    // ESP32 clasico, Arduino-ESP32 3.x: canal 14, separado del servo.
    // Inicializar despues de conectar el servo y mantener salida digital si falla.
    pwmDisponible = ledcAttachChannel(LED_VERDE, 1000, 8, 14);
    if (!pwmDisponible) registrarEvento("ERROR: PWM LED verde no disponible");
    actualizarLEDVerde(false);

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
    registrarEvento("Sistema listo");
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
    char ordenWiFi[48];
    if (MonitorWiFi::recibir(ordenWiFi)) procesarComando(ordenWiFi);
    if (millis() - ultimaTelemetria >= INTERVALO_HMI) {
        ultimaTelemetria = millis();
        enviarEstado();
    }
}


void SistemaControl::enviarEstado() {
    char trama[256];
    snprintf(trama, sizeof(trama), "ESTADO|puerta=%d|cerradura=%d|alarma=%d|intrusion=%d|acceso=%d|servo_ok=%d|angulo=%d|verde=%d|rojo=%d|heap=%lu|pwm=%u|pwm_ok=%d",
        sensorPuerta.getEstadoPuerta(), cerradura.getEstado(), alarma.getEstadoAlarma(),
        alarmaIntrusionActiva, accesoActivo, servoConectado, cerradura.getAngulo(),
        ultimoDutyVerde > 0, digitalRead(LED_ROJO), (unsigned long) ESP.getFreeHeap(),
        (unsigned) brilloVerde, pwmDisponible);
    Serial.println(trama);
    MonitorWiFi::publicar(trama);
}

void SistemaControl::procesarComando(const char* orden) {
    if (!strncmp(orden, "PWM=", 4)) {
        const char* valor = orden + 4;
        // Validar todos los caracteres, sin aceptar sufijos ni signos.
        if (!*valor || strlen(valor) > 3 || strspn(valor, "0123456789") != strlen(valor)) {
            registrarEvento("EVENTO|PWM invalido");
            return;
        }
        const long porcentaje = strtol(valor, nullptr, 10);
        if (!pwmDisponible || porcentaje < 20 || porcentaje > 100) {
            registrarEvento("EVENTO|PWM rechazado: rango 20-100 o salida no disponible");
            return;
        }
        brilloVerde = (uint8_t) porcentaje;
        actualizarLEDVerde(accesoActivo && !alarmaIntrusionActiva);
        char mensaje[80];
        snprintf(mensaje, sizeof(mensaje), "EVENTO|PWM LED verde configurado: %u%%", (unsigned) brilloVerde);
        registrarEvento(mensaje);
        enviarEstado();
    } else if (!strcmp(orden, "ESTADO")) {
        enviarEstado();
    } else if (!strcmp(orden, "NODOS")) {
        for (NodoIoT* nodo : nodos) nodo->enviar_telemetria();
        registrarEvento("Nodos: RFID, puerta, cerradura y alarma; consulte estado");
    } else if (!strcmp(orden, "CERRAR")) {
        if (!servoConectado || sensorPuerta.getEstadoPuerta() || alarmaIntrusionActiva) {
            registrarEvento("EVENTO|Cierre remoto rechazado: revise puerta, servo o alarma");
        } else {
            bloquearAcceso();
            registrarEvento("EVENTO|Cierre remoto ejecutado");
        }
    } else if (!strcmp(orden, "ALARMA_PRUEBA")) {
        if (alarmaIntrusionActiva || pitidosActivos || alarma.getEstadoAlarma()) {
            registrarEvento("EVENTO|Prueba de buzzer no disponible");
        } else {
            alarma.emitir_alerta();
            registrarEvento("EVENTO|Prueba remota de buzzer (500 ms)");
        }
    } else {
        registrarEvento("EVENTO|Comando no reconocido");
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
                procesarComando(comando);
            }
            longitudComando = 0;
            descartarComando = false;
        } else if (!descartarComando) {
            if (longitudComando < sizeof(comando) - 1) comando[longitudComando++] = c;
            else descartarComando = true;
        }
    }
}
