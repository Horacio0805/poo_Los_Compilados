# Dashboard HMI — Los Compilados

Requiere Python 3.9 o posterior con Tkinter y el firmware de etapa 3 cargado.

Desde la carpeta del proyecto, en PowerShell:

```powershell
py -m pip install -r dashboard/requirements.txt
py dashboard/main.py
```

Cerrar el monitor serial de PlatformIO antes de conectar. Seleccionar el puerto COM del ESP32. La interfaz utiliza 115200 baudios y procesa las tramas ESTADO y los mensajes de eventos reales en un hilo secundario; la GUI se actualiza en el hilo principal con una cola y after().

Comandos admitidos por el firmware: ESTADO, NODOS, CERRAR y ALARMA_PRUEBA. El desbloqueo requiere RFID; no hay comando remoto de apertura ni ajuste de PWM en el firmware actual. La posición del servo mostrada es la ordenada, no una medición mecánica. El CSV guarda la bitácora de la sesión.
