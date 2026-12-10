#include "MonitorWiFi.h"
#include "PaginaMonitor.h"
#include <ConfigWiFi.h>
#include <WiFi.h>
#include <WebServer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <freertos/queue.h>
#include <esp_system.h>
#include <cstring>
#include <cstdlib>

namespace {
constexpr size_t CAPACIDAD = 24;
struct Evento { uint32_t id; uint32_t ms; char texto[120]; };
struct Orden { char texto[48]; };
Evento anillo[CAPACIDAD] = {};
uint32_t secuencia = 0, arranque = 0, ultimaPublicacion = 0;
char estado[256] = {};
portMUX_TYPE mutexDatos = portMUX_INITIALIZER_UNLOCKED;
QueueHandle_t ordenes = nullptr;
WebServer servidor(80);

void agregarJSON(String& s, const char* texto) {
    s += '"';
    for (const unsigned char* p = reinterpret_cast<const unsigned char*>(texto); *p; ++p) {
        if (*p == '"' || *p == '\\') { s += '\\'; s += (char)*p; }
        else if (*p < 32) s += ' ';
        else s += (char)*p;
    }
    s += '"';
}
void responderEstado() {
    uint32_t desde = strtoul(servidor.arg("desde").c_str(), nullptr, 10);
    if (strtoul(servidor.arg("boot").c_str(), nullptr, 10) != arranque) desde = 0;
    char copia[sizeof(estado)];
    Evento eventos[CAPACIDAD];
    uint32_t ultimo, publicado;
    portENTER_CRITICAL(&mutexDatos);
    memcpy(copia, estado, sizeof(copia));
    memcpy(eventos, anillo, sizeof(eventos));
    ultimo = secuencia;
    publicado = ultimaPublicacion;
    portEXIT_CRITICAL(&mutexDatos);
    if (desde > ultimo) desde = 0;
    uint32_t primero = ultimo >= CAPACIDAD ? ultimo - CAPACIDAD + 1 : 1;
    bool perdidos = desde < primero - 1;
    if (desde >= primero) primero = desde + 1;
    String json;
    json.reserve(4600);
    json += "{\"boot\":"; json += arranque;
    json += ",\"ultimo\":"; json += ultimo;
    json += ",\"edad_ms\":"; json += (uint32_t)(millis() - publicado);
    json += ",\"perdidos\":"; json += perdidos ? "true" : "false";
    json += ",\"estado\":"; agregarJSON(json, copia);
    json += ",\"eventos\":[";
    bool coma = false;
    for (uint32_t i = primero; i <= ultimo; ++i) {
        const Evento& e = eventos[(i - 1) % CAPACIDAD];
        if (e.id != i) continue;
        if (coma) json += ',';
        coma = true;
        json += "{\"id\":"; json += e.id;
        json += ",\"ms\":"; json += e.ms;
        json += ",\"texto\":"; agregarJSON(json, e.texto);
        json += '}';
    }
    json += "]}";
    servidor.sendHeader("Cache-Control", "no-store");
    servidor.send(200, "application/json", json);
}
void recibirHTTP() {
    if (servidor.header("X-HMI-Key") != WIFI_CLAVE) {
        servidor.send(403, "text/plain", "Clave incorrecta"); return;
    }
    String texto = servidor.arg("plain");
    texto.trim();
    bool pwmValido = false;
    if (texto.startsWith("PWM=")) {
        const char* v = texto.c_str() + 4;
        if (*v && strlen(v) <= 3 && strspn(v, "0123456789") == strlen(v)) {
            long porcentaje = strtol(v, nullptr, 10);
            pwmValido = porcentaje >= 20 && porcentaje <= 100;
        }
    }
    if (texto != "ESTADO" && texto != "NODOS" && texto != "CERRAR" && texto != "ALARMA_PRUEBA" && !pwmValido) {
        servidor.send(400, "text/plain", "Orden no permitida"); return;
    }
    Orden orden = {};
    texto.toCharArray(orden.texto, sizeof(orden.texto));
    if (xQueueSend(ordenes, &orden, 0) != pdTRUE) {
        servidor.send(503, "text/plain", "Cola ocupada"); return;
    }
    servidor.send(202, "text/plain", "Orden recibida; pendiente de ejecutar");
}
void tareaWeb(void*) {
    servidor.on("/", HTTP_GET, [] { servidor.send_P(200, "text/html; charset=utf-8", PAGINA_MONITOR); });
    servidor.on("/api/estado", HTTP_GET, responderEstado);
    servidor.on("/api/comando", HTTP_POST, recibirHTTP);
    const char* cabeceras[] = {"X-HMI-Key"};
    servidor.collectHeaders(cabeceras, 1);
    servidor.begin();
    for (;;) { servidor.handleClient(); vTaskDelay(pdMS_TO_TICKS(10)); }
}
}

void MonitorWiFi::iniciar() {
    arranque = esp_random();
    ordenes = xQueueCreate(8, sizeof(Orden));
    if (!ordenes) { Serial.println("ERROR: cola WiFi"); return; }
    WiFi.mode(WIFI_AP);
    if (!WiFi.softAP(WIFI_SSID, WIFI_CLAVE)) {
        Serial.println("ERROR: no se pudo iniciar WiFi"); return;
    }
    if (xTaskCreate(tareaWeb, "MonitorWeb", 12288, nullptr, 1, nullptr) != pdPASS) {
        WiFi.softAPdisconnect(true);
        Serial.println("ERROR: tarea web"); return;
    }
    Serial.print("Monitor WiFi: http://"); Serial.println(WiFi.softAPIP());
    evento("Monitor WiFi iniciado");
}
void MonitorWiFi::publicar(const char* trama) {
    portENTER_CRITICAL(&mutexDatos);
    snprintf(estado, sizeof(estado), "%s", trama);
    ultimaPublicacion = millis();
    portEXIT_CRITICAL(&mutexDatos);
}
void MonitorWiFi::evento(const char* texto) {
    const uint32_t ms = millis();
    portENTER_CRITICAL(&mutexDatos);
    ++secuencia;
    Evento& e = anillo[(secuencia - 1) % CAPACIDAD];
    e.id = secuencia; e.ms = ms;
    snprintf(e.texto, sizeof(e.texto), "%s", texto);
    portEXIT_CRITICAL(&mutexDatos);
}
bool MonitorWiFi::recibir(char (&orden)[48]) {
    Orden item;
    if (!ordenes || xQueueReceive(ordenes, &item, 0) != pdTRUE) return false;
    memcpy(orden, item.texto, sizeof(item.texto));
    return true;
}
