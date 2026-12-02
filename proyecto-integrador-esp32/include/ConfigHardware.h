#pragma once
// Pines y tiempos del montaje de la etapa 2.
constexpr int RFID_SS = 5, RFID_RST = 22;
constexpr int RFID_SCK = 18, RFID_MISO = 19, RFID_MOSI = 23;
constexpr int PUERTA_PIN = 27, SERVO_PIN = 14, BUZZER_PIN = 26;
constexpr int LED_VERDE = 32, LED_ROJO = 33;
constexpr char UID_AUTORIZADO[] = "25 2F E3 BE";
constexpr unsigned long TIEMPO_ACCESO = 5000;
constexpr unsigned long TIEMPO_MAX_ABIERTO = 15000;
constexpr unsigned long DURACION_ALARMA_INTRUSION = 10000;
constexpr unsigned long RETARDO_CIERRE = 1000;
constexpr unsigned long DURACION_PITIDO = 120, PAUSA_PITIDO = 120;
constexpr unsigned long INTERVALO_PARPADEO = 250;
constexpr unsigned long INTERVALO_RFID = 25, INTERVALO_HMI = 500;
constexpr unsigned long BAUDIOS = 115200;
