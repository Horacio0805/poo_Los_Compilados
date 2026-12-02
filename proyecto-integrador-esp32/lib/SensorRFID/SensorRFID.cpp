#include "SensorRFID.h"

#include <ConfigHardware.h>

SensorRFID::SensorRFID(String uidAutorizado)
    : SensorBase("RFID01", "Entrada principal"),
      lector(RFID_SS, RFID_RST),
      uid_autorizado(uidAutorizado) {

    uid_detectado.reserve(30);

}

bool SensorRFID::conectar() {

    lector.PCD_Init();

    return SensorBase::conectar();

}

bool SensorRFID::leer_uid() {
    if (!lector.PICC_IsNewCardPresent() || !lector.PICC_ReadCardSerial()) return false;
    char texto[30] = {};
    const char hex[] = "0123456789ABCDEF";
    size_t pos = 0;
    for (byte i = 0; i < lector.uid.size && i < 10; ++i) {
        if (i) texto[pos++] = ' ';
        byte b = lector.uid.uidByte[i];
        texto[pos++] = hex[b >> 4];
        texto[pos++] = hex[b & 15];
    }
    texto[pos] = '\0';
    uid_detectado = texto;
    lector.PICC_HaltA();
    lector.PCD_StopCrypto1();
    return true;
}

String SensorRFID::leer_tarjeta() {
    return leer_uid() ? uid_detectado : String();
}

void SensorRFID::sondear() {
    unsigned long ahora = millis();
    if (ahora - ultimoSondeo < INTERVALO_RFID || tarjetaPendiente) return;
    ultimoSondeo = ahora;
    tarjetaPendiente = leer_uid();
}

bool SensorRFID::consumirTarjeta() {
    bool hay = tarjetaPendiente;
    tarjetaPendiente = false;
    return hay;
}

String SensorRFID::leer_sensor() {

    return uid_detectado;

}

bool SensorRFID::validar_uid(const String& uid) {

    return uid == uid_autorizado;

}
