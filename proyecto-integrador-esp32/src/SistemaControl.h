#pragma once
#include <Arduino.h>
#include <ConfigHardware.h>
#include "../lib/SensorRFID/SensorRFID.h"
#include "../lib/SensorPuerta/SensorPuerta.h"
#include "../lib/ActuadorCerradura/ActuadorCerradura.h"
#include "../lib/ActuadorAlarma/ActuadorAlarma.h"

class SistemaControl {
private:
    SensorRFID rfid{UID_AUTORIZADO};
    SensorPuerta sensorPuerta{PUERTA_PIN};
    ActuadorCerradura cerradura{SERVO_PIN};
    ActuadorAlarma alarma{BUZZER_PIN, 500};
    NodoIoT* nodos[4] = {&sensorPuerta, &rfid, &cerradura, &alarma};
    ActuadorBase* salidaCerradura = &cerradura;
    ActuadorBase* salidaAlarma = &alarma;
    bool servoConectado = false;
    bool pwmDisponible = false;
    uint8_t brilloVerde = 100;
    int ultimoDutyVerde = -1;
    void actualizarLEDVerde(bool encendido);
    bool accesoActivo = false, puertaFueAbierta = false;
    bool alertaPuertaEmitida = false, puertaAbiertaAnterior = false;
    bool cierrePendiente = false;
    unsigned long inicioEsperaCierre = 0;
    bool alarmaIntrusionActiva = false;
    unsigned long inicioAlarmaIntrusion = 0;
    bool pitidosActivos = false;
    uint8_t fasePitido = 0;
    unsigned long tiempoPitido = 0, inicioAcceso = 0, inicioPuertaAbierta = 0;
    unsigned long ultimaTelemetria = 0;
    char comando[48] = {};
    size_t longitudComando = 0;
    bool descartarComando = false;
    void iniciarPitidosAutorizacion();
    void actualizarPitidos();
    void bloquearAcceso();
    void autorizarAcceso();
    void denegarAcceso();
    void revisarTarjeta();
    void detectarIntrusion(bool puertaAbierta);
    void supervisarPuerta(bool puertaAbierta);
    void actualizarAlarmas();
    void actualizarIndicadores();
    void recibirComandos();
    void procesarComando(const char* orden);
    void enviarEstado();
public:
    void iniciar();
    void actualizar();
};
