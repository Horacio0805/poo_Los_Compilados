# Sistema de control de acceso RFID con ESP32

**Proyecto integrador — Etapa 3: Integración y demostración final**  
Universidad Veracruzana · Facultad de Instrumentación Electrónica  
Ingeniería en Instrumentación Electrónica · Temas Selectos de IIE II (IEDI 18005)  
Docente: José Alfonso Dominguez Chaves  
Equipo 1: Los Compilados

## 1. Descripción y objetivo

El proyecto integra un sistema de control de acceso mediante RFID, un sensor magnético de puerta, una cerradura accionada por servomotor y una alarma acústica y visual. El firmware está desarrollado en C++ con programación orientada a objetos (POO) y se ejecuta en un ESP32. La supervisión se realiza mediante un dashboard HMI en Python/Tkinter por USB o Wi-Fi y una página web alojada en el microcontrolador.

El objetivo es integrar sensores, actuadores y una interfaz de supervisión con una arquitectura modular, polimorfismo y temporización no bloqueante, sin depender de una computadora conectada permanentemente por USB para la operación local.

## 2. Integrantes

| Integrante | Matrícula | GitHub |
| --- | --- | --- |
| Romero Hernández Luis Horacio | Zs23013984 | [Horacio0805](https://github.com/Horacio0805) |
| Hurtado Vasconcelos Rafael Alejandro | Zs23013988 | [rafahurv12](https://github.com/rafahurv12) |
| Vázquez Espinosa Santiago Maximiliano | Zs23013992 | [MaxVazquez5677](https://github.com/MaxVazquez5677) |
| Landa Cervantes Juan Giovanni | Zs23013922 | [G10V4N1C3RV4NTE5](https://github.com/G10V4N1C3RV4NTE5) |

## 3. Hardware y conexiones

### Materiales

- ESP32 DevKit y cable USB de datos.
- Lector RFID MFRC522 (RC522) y tarjetas o llaveros compatibles.
- Sensor magnético de puerta de contacto seco.
- Servomotor y mecanismo de cerradura.
- Buzzer, LED verde, LED rojo y resistencias de 220 Ω para los LED.
- Protoboard, cableado y fuente regulada adecuada para el servo.
- Etapa de manejo del buzzer según su tensión y consumo.

### Asignación de pines

| Dispositivo | Terminal o señal | ESP32 |
| --- | --- | --- |
| RC522 | SDA / SS | GPIO5 |
| RC522 | SCK | GPIO18 |
| RC522 | MISO | GPIO19 |
| RC522 | MOSI | GPIO23 |
| RC522 | RST | GPIO22 |
| RC522 | IRQ | Sin conectar |
| RC522 | VCC | 3V3 |
| RC522 | GND | GND |
| Sensor magnético | Contacto de señal | GPIO27 |
| Sensor magnético | Segundo contacto | GND |
| Servomotor | Señal | GPIO14 |
| Buzzer | Señal de control | GPIO26 |
| LED verde | Ánodo mediante resistencia | GPIO32 |
| LED rojo | Ánodo mediante resistencia | GPIO33 |

Los cátodos de los LED se conectan a GND. El sensor magnético utiliza `INPUT_PULLUP`: LOW corresponde a puerta cerrada y HIGH a puerta abierta. Verificar que el contacto físico tenga ese comportamiento.

**Alimentación:** el RC522 funciona a 3.3 V. Alimentar el servo con una fuente regulada conforme a su especificación, con tierra común con el ESP32. No alimentar el servo desde un GPIO o 3V3. No conectar un buzzer directamente a un GPIO sin verificar su consumo, tensión y tipo; emplear una etapa de manejo si es necesario. Desenergizar antes de modificar el cableado y comprobar que el servo no fuerce la cerradura.

La asignación oficial del firmware se encuentra en [`include/ConfigHardware.h`](include/ConfigHardware.h). En la versión corregida del actuador, 0° corresponde a desbloqueo y 90° a bloqueo. El ángulo mostrado en la HMI es la orden enviada, no una medición de posición.

## 4. Arquitectura del software

```mermaid
classDiagram
    NodoIoT <|-- SensorBase
    NodoIoT <|-- ActuadorBase
    SensorBase <|-- SensorRFID
    SensorBase <|-- SensorPuerta
    ActuadorBase <|-- ActuadorCerradura
    ActuadorBase <|-- ActuadorAlarma
    SistemaControl *-- SensorRFID
    SistemaControl *-- SensorPuerta
    SistemaControl *-- ActuadorCerradura
    SistemaControl *-- ActuadorAlarma
    SistemaControl ..> NodoIoT : punteros
```

| Clase o módulo | Responsabilidad |
| --- | --- |
| `NodoIoT` | Identificación, conexión, sondeo y telemetría de los nodos. |
| `SensorBase` | Interfaz común de lectura de sensores. |
| `SensorRFID` | Lectura de UID y validación de tarjetas. |
| `SensorPuerta` | Adquisición del estado del contacto magnético. |
| `ActuadorBase` | Interfaz común de activación y desactivación. |
| `ActuadorCerradura` | Control de la posición ordenada al servo. |
| `ActuadorAlarma` | Control de alertas acústicas temporizadas. |
| `SistemaControl` | Coordinación de nodos, lógica de acceso, indicadores y comandos. |
| `MonitorWiFi` | Espacio de nombres que administra el punto de acceso, servidor HTTP, eventos y cola de órdenes. |
| `PaginaMonitor.h` | Contenido HTML de la interfaz web. |
| `DashboardHMI` | Interfaz gráfica principal en Tkinter. |
| `ComunicacionSerial` / `ComunicacionWiFi` | Transporte de datos en hilos secundarios. |
| `DashboardWiFi` / `SimuladorHMI` | Especializaciones de la interfaz principal. |

### Aplicación de POO

- **Herencia:** las clases especializadas reutilizan la interfaz y los datos comunes de sus clases base.
- **Encapsulamiento:** los estados de los dispositivos se administran mediante funciones miembro, con atributos privados o protegidos.
- **Polimorfismo:** `SistemaControl` conserva un arreglo `NodoIoT* nodos[4]` y ejecuta `conectar()` y `sondear()` mediante punteros a la clase base. Las referencias a `ActuadorBase` permiten activar y desactivar actuadores con una interfaz común.
- **Composición:** las cuatro instancias físicas pertenecen a `SistemaControl` y se construyen junto con él.
- **Concurrencia:** el servidor HTTP trabaja en una tarea FreeRTOS; Tkinter recibe mensajes mediante una cola y los procesa con `after()` en el hilo de la GUI, mientras las operaciones de comunicación se ejecutan en un `threading.Thread`.

El objeto `SistemaControl` se instancia estáticamente. El ciclo principal ejecuta `sistema.actualizar()` y utiliza `millis()` para las temporizaciones. Los buffers de estado y eventos son de tamaño fijo; la serialización HTTP y ciertas operaciones con `String` todavía utilizan memoria dinámica, por lo que la ausencia de fragmentación no se considera demostrada.

## 5. Instalación y programación del ESP32

### Requisitos

- Visual Studio Code con la extensión PlatformIO IDE.
- Git, si se desea clonar y actualizar el repositorio.
- Python 3.9 o posterior con Tkinter.
- Bibliotecas de firmware `MFRC522` y `ESP32Servo`, declaradas en `platformio.ini`.

### Descargar el repositorio

```powershell
git clone https://github.com/Horacio0805/poo_Los_Compilados.git
cd poo_Los_Compilados/proyecto-integrador-esp32
code .
```

Si el repositorio ya está descargado, abrir directamente la carpeta `proyecto-integrador-esp32` en VS Code.

### Configurar el firmware

1. Comprobar los pines en `include/ConfigHardware.h` y el UID de la tarjeta autorizada. Para registrar una tarjeta propia, leer su UID en el monitor serial y configurar `UID_AUTORIZADO` con el mismo formato.
2. Configurar el nombre y contraseña de la red de demostración en `include/ConfigWiFi.h`. Utilizar una clave de al menos ocho caracteres; no publicar credenciales privadas en GitHub. La validación de comandos HTTP emplea esa misma clave.
3. Seleccionar la placa `esp32dev` en PlatformIO y verificar el puerto COM asignado por Windows.
4. Ejecutar **Build** y comprobar `[SUCCESS]`.
5. Conectar el ESP32 y ejecutar **Upload**. Si no entra en modo de carga, utilizar BOOT durante `Connecting...` y soltarlo cuando comience la escritura.
6. Abrir el monitor serial a 115200 baudios y comprobar los mensajes de inicialización.

Alternativamente, desde una terminal con PlatformIO CLI disponible:

```powershell
pio run
pio run -t upload
pio device monitor -b 115200
```

## 6. Manual de usuario

### Operación local

| Condición | Respuesta programada |
| --- | --- |
| Reposo | Cerradura bloqueada a 90°, LED rojo activo. |
| Tarjeta autorizada, con puerta cerrada y sistema disponible | Desbloqueo a 0°, LED verde y dos pitidos. |
| Tarjeta no autorizada | Registro de rechazo y alerta acústica si la alarma está disponible; no concede acceso. |
| No se abre la puerta tras autorizar | Bloqueo al agotarse el tiempo de acceso de 5 s. |
| Cierre de puerta tras acceso autorizado | Bloqueo después de 1 s; se cancela si se vuelve a abrir. |
| Puerta abierta sin autorización | Alarma de 10 s y LED rojo intermitente. |
| Puerta abierta más de 15 s durante acceso autorizado | Registro de alerta y aviso acústico según disponibilidad. |

El desbloqueo requiere una tarjeta autorizada. No se ofrece un comando remoto de apertura.

### Instalar las dependencias de la HMI

Desde la raíz del proyecto integrador en Windows:

```powershell
py -m pip install -r dashboard/requirements.txt
```

La dependencia externa de Python es `pyserial==3.5`. Tkinter, `threading`, `queue`, `urllib` y `unittest` forman parte de la biblioteca estándar de Python (Tkinter debe estar incluido en la instalación).

### A. Dashboard por USB

```powershell
py dashboard/main.py
```

Cerrar primero el monitor serial de PlatformIO. Seleccionar el puerto COM del ESP32 y pulsar **Conectar**. La comunicación usa 115200 baudios. Los indicadores muestran el estado del sensor, cerradura, buzzer, intrusión, autorización, última tarjeta, ángulo ordenado, Heap y LED. Los controles remotos permiten consultar estado y nodos, solicitar el cierre y probar el buzzer.

### B. Dashboard por Wi-Fi

1. Alimentar el ESP32 con el firmware Wi-Fi cargado.
2. Conectar la computadora a la red `LosCompilados-RFID` (o al nombre configurado en el firmware). No es necesario tener Internet.
3. Ejecutar:

```powershell
py dashboard/wifi.py
```

4. Seleccionar `http://192.168.4.1`, pulsar **Conectar** e introducir la clave configurada en el ESP32.
5. Comprobar que la HMI reciba estados actualizados antes de enviar órdenes.

El puerto USB de la computadora no es necesario para este modo. El prototipo debe contar con alimentación adecuada e independiente.

### C. Página web local

Desde un teléfono o computadora conectado a la red del ESP32, abrir [http://192.168.4.1](http://192.168.4.1). La página permite supervisar estados y eventos recientes; no requiere ejecutar Python ni VS Code. La dirección es privada y solo es accesible desde la red local correspondiente.

### D. Simulador sin hardware

```powershell
py dashboard/simulador.py
```

Permite seleccionar cuatro escenarios: estado normal, acceso autorizado, acceso denegado e intrusión. Los eventos incluyen la marca `[SIMULADO]`. Este modo sirve para verificar la interfaz y sus estadísticas, no para acreditar el funcionamiento eléctrico del prototipo.

### Bitácora y estadísticas

En el dashboard, el botón **Estadísticas** abre el historial, los contadores, los filtros por categoría y origen, la búsqueda y la gráfica de distribución. **Exportar CSV** permite conservar información de la sesión. El historial no constituye almacenamiento permanente: exportar los datos antes de cerrar la aplicación si se requieren para un reporte.

## 7. Protocolo de comunicación

El firmware publica una trama de texto `ESTADO` aproximadamente cada 500 ms. Los campos incluyen `puerta`, `cerradura`, `alarma`, `intrusion`, `acceso`, `servo_ok`, `angulo`, `verde`, `rojo` y `heap`. Los mensajes de eventos se transmiten por serial y se incorporan a la bitácora Wi-Fi.

| Orden | Función |
| --- | --- |
| `ESTADO` | Solicitar telemetría. |
| `NODOS` | Consultar los nodos. |
| `CERRAR` | Solicitar cierre si las condiciones de seguridad lo permiten. |
| `ALARMA_PRUEBA` | Solicitar prueba acústica de 500 ms si el sistema está disponible. |

Por USB las órdenes se envían terminadas en salto de línea. En Wi-Fi se utiliza una API HTTP local:

| Método | Ruta | Descripción |
| --- | --- | --- |
| GET | `/` | Página web de monitoreo. |
| GET | `/api/estado?boot=0&desde=0` | Estado y eventos recientes en JSON. |
| POST | `/api/comando` | Orden de texto autorizada con encabezado `X-HMI-Key`. |

HTTP 202 indica que la orden entró en cola, no que se completó físicamente. La bitácora del ESP32 conserva hasta 24 eventos recientes. No exponer el servidor a Internet: utiliza HTTP sin TLS y está destinado a una demostración en red local controlada. El UID RFID por sí solo no proporciona seguridad criptográfica contra clonación.

### Actualización de PWM (parche posterior al ZIP del repositorio)

La actualización `PWM_Etapa3.zip` incorpora el comando `PWM=<porcentaje>` y un deslizador de 20–100 % para ajustar el ciclo de trabajo del LED verde en GPIO32, con LEDC a 1 kHz y resolución de 8 bits. El LED permanece apagado cuando no hay acceso autorizado. El servo y la alarma conservan sus funciones.

Para utilizar esta función deben integrarse los seis archivos del parche (firmware y HMI), compilar y cargar el firmware correspondiente. Seleccionar el valor en Tkinter, pulsar **Aplicar PWM**, verificar el porcentaje confirmado y observar el LED durante un acceso autorizado. El último ZIP completo revisado no contiene este parche; verificar su incorporación y funcionamiento antes de publicar la versión final. La API LEDC utilizada requiere compatibilidad con la versión del framework Arduino-ESP32 instalada.

## 8. Pruebas y rendimiento

### Pruebas unitarias de Python

```powershell
py -m unittest discover -s dashboard -p "test_estadisticas.py" -v
```

El módulo de estadísticas cuenta con siete pruebas de clasificación, conteo, origen, filtros, tasa de autorización y exportación, verificadas con resultado `OK`. Las pruebas del firmware de la etapa 2 se encuentran en `test/` y su ejecución con Unity depende del montaje y de cada caso; revisar sus pines y expectativas antes de ejecutarlas con la configuración actual.

### Validación física final

| Prueba | Criterio de aceptación | Estado documental |
| --- | --- | --- |
| RFID válido e inválido | Autorizar solo la tarjeta configurada | Pendiente de evidencia final |
| Servo y sensor de puerta | Apertura y cierre con temporización correcta | Pendiente de evidencia final |
| Intrusión | Activar buzzer y LED rojo intermitente | Pendiente de evidencia final |
| HMI USB/Wi-Fi | Telemetría y comandos bidireccionales | Pendiente de validación integral |
| Página web sin USB | Mostrar datos actuales desde otro dispositivo | Pendiente de evidencia final |
| PWM | Ajustar y confirmar el ciclo de trabajo | Pendiente de integración en el ZIP y prueba física |

### Memoria y velocidad

En una compilación anterior a la integración Wi-Fi se registraron 23 056 bytes de RAM (7.0 %) y 297 139 bytes de Flash (22.7 % del espacio de programa indicado por PlatformIO). Estos valores no corresponden necesariamente a la versión final.

Para completar la validación, registrar los resultados de Build de la versión definitiva, medir el Heap libre y su mínimo durante una sesión con tráfico y medir el tiempo de ejecución del bucle mediante `micros()`, considerando su promedio y máximo bajo distintas condiciones. El campo `heap` representa memoria libre instantánea, no una medida directa de fragmentación. Los resultados finales deben incorporarse al reporte técnico; no se reportan cifras no medidas.

## 9. Solución de problemas

| Problema | Acción |
| --- | --- |
| `ConfigHardware.h: No such file or directory` | Verificar `include/ConfigHardware.h` y `-I include` en `build_flags`. |
| `Wrong boot mode detected` | Revisar el puerto y entrar al modo de descarga con BOOT/EN según la placa. |
| No aparece el puerto COM | Comprobar cable de datos y controladores USB de la placa. |
| Puerto ocupado | Cerrar otras instancias de la HMI y el monitor serial. |
| El RFID no detecta tarjetas | Revisar alimentación 3.3 V, bus SPI, especialmente MOSI GPIO23, y RST. |
| Servo invertido | Confirmar `angulo_abierto(0)` y `angulo_cerrado(90)` y revisar el mecanismo sin forzarlo. |
| `timed out` en HMI Wi-Fi | Confirmar conexión al punto de acceso, abrir la página y comprobar `/api/estado?boot=0&desde=0`. Revisar reinicios, alimentación, VPN y rutas de red. Si la API responde lentamente, revisar los tiempos de espera de `wifi.py`; ampliarlos no garantiza solucionar la causa. |
| PWM no disponible | Confirmar que el firmware con el parche fue cargado y que la HMI recibe `pwm_ok=1`. |

## 10. Organización del repositorio

La siguiente es la estructura objetivo para la entrega. Los nombres finales de reportes y diagramas deben comprobarse al colocar los archivos correspondientes; no duplicar `SistemaControl` entre `lib` y `src`.

```text
proyecto-integrador-esp32/
├── docs/
│   ├── reporte_etapa1.pdf
│   ├── reporte_etapa2.pdf
│   └── reporte_final_consolidado.pdf
├── diagrams/
│   ├── uml_clases_final.png
│   └── esquematico_pcb.png
├── include/
│   ├── ConfigHardware.h
│   └── ConfigWiFi.h
├── lib/
│   ├── NodoIoT/
│   ├── SensorBase/
│   ├── SensorRFID/
│   ├── SensorPuerta/
│   ├── ActuadorBase/
│   ├── ActuadorCerradura/
│   └── ActuadorAlarma/
├── src/
│   ├── main.cpp
│   ├── SistemaControl.h
│   ├── SistemaControl.cpp
│   ├── MonitorWiFi.h
│   ├── MonitorWiFi.cpp
│   └── PaginaMonitor.h
├── dashboard/
│   ├── main.py
│   ├── wifi.py
│   ├── simulador.py
│   ├── estadisticas.py
│   ├── test_estadisticas.py
│   ├── requirements.txt
│   └── README.md
├── test/
├── platformio.ini
└── README.md
```

## 11. Estado de entrega

El firmware modular, la HMI serial, la página web, la HMI inalámbrica y el simulador están implementados. La prueba de estadísticas ha sido validada en software. Quedan por documentar la integración física completa, la estabilidad de la comunicación Wi-Fi (se observaron desconexiones por timeout), la actualización PWM, las mediciones de rendimiento y las evidencias audiovisuales. Publicar la release `v1.0.0` después de integrar y validar la versión que se demostrará.

## 12. Referencias técnicas

- [Arduino — Referencia del lenguaje](https://docs.arduino.cc/language-reference/)
- [Espressif — Arduino ESP32](https://docs.espressif.com/projects/arduino-esp32/en/latest/)
- [PlatformIO — Documentación](https://docs.platformio.org/)
- [MFRC522 — Biblioteca RFID](https://github.com/miguelbalboa/rfid)
- [Python — Tkinter](https://docs.python.org/3/library/tkinter.html)
- [Python — threading](https://docs.python.org/3/library/threading.html)
- [Repositorio del equipo](https://github.com/Horacio0805/poo_Los_Compilados)
