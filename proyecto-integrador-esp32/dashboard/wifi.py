"""HMI Tkinter inalámbrico. Reutiliza la GUI y el análisis del dashboard USB."""
import json
import queue
import threading
from urllib.request import Request, build_opener, ProxyHandler
from urllib.error import HTTPError
import tkinter as tk
from tkinter import simpledialog
from main import DashboardHMI

DIRECCION = 'http://192.168.4.1'


class ComunicacionWiFi:
    def __init__(self, eventos):
        self.eventos = eventos
        self.detener = threading.Event()
        self.hilo = None
        self.ordenes = queue.Queue(maxsize=8)
        self.clave = ''
        self.opener = build_opener(ProxyHandler({}))

    def conectar(self, direccion):
        self.direccion = direccion.rstrip('/')
        self.detener = threading.Event()
        self.ordenes = queue.Queue(maxsize=8)
        self.hilo = threading.Thread(target=self.leer, daemon=True)
        self.hilo.start()

    def leer(self):
        detener = self.detener
        ordenes = self.ordenes
        direccion = self.direccion
        clave = self.clave
        boot = desde = 0
        while not detener.is_set():
            try:
                try:
                    comando = ordenes.get_nowait()
                except queue.Empty:
                    comando = None
                if comando:
                    solicitud = Request(direccion + '/api/comando',
                                        data=comando.encode('ascii'),
                                        headers={'X-HMI-Key': clave,
                                                 'Content-Type': 'text/plain'}, method='POST')
                    try:
                        with self.opener.open(solicitud, timeout=1.2) as r:
                            r.read()
                    except HTTPError as e:
                        if not detener.is_set():
                            self.eventos.put(('linea', 'ERROR de comando HTTP: ' + str(e.code)))
                url = f'{direccion}/api/estado?boot={boot}&desde={desde}'
                with self.opener.open(url, timeout=1.2) as r:
                    datos = json.load(r)
                if detener.is_set():
                    return
                if boot and boot != datos['boot']:
                    self.eventos.put(('linea', 'ESP32 reiniciado'))
                boot = datos['boot']
                if datos.get('perdidos'):
                    self.eventos.put(('linea', 'ALERTA: algunos eventos ya no estan disponibles'))
                for e in datos['eventos']:
                    self.eventos.put(('linea', e['texto']))
                desde = datos['ultimo']
                if datos['estado'] and datos.get('edad_ms', 999999) < 3000:
                    self.eventos.put(('linea', datos['estado']))
            except (OSError, ValueError, KeyError, TypeError) as e:
                if not detener.is_set():
                    self.eventos.put(('error', str(e)))
                return
            detener.wait(0.5)

    def enviar(self, comando):
        if not self.hilo or not self.hilo.is_alive():
            raise OSError('WiFi desconectado')
        try:
            self.ordenes.put_nowait(comando)
        except queue.Full:
            raise OSError('Cola de comandos llena')

    def desconectar(self):
        self.detener.set()
        if self.hilo and self.hilo.is_alive():
            self.hilo.join(timeout=0.15)
        self.hilo = None


class DashboardWiFi(DashboardHMI):
    def __init__(self, root):
        super().__init__(root)
        self.serial = ComunicacionWiFi(self.eventos)
        root.title('Los Compilados | HMI WiFi')
        for widget in self.combo.master.winfo_children():
            if isinstance(widget, tk.Label) and widget.cget('text') == 'Puerto COM':
                widget.configure(text='Direccion ESP32')
        self.combo.configure(width=24)

    def actualizar_puertos(self):
        self.combo['values'] = [DIRECCION]
        self.combo.set(DIRECCION)

    def conmutar(self):
        if not self.conectado:
            clave = simpledialog.askstring('Control WiFi', 'Clave de la red del ESP32:',
                                          show='*', parent=self.root)
            if clave is None:
                return
            self.serial.clave = clave
        super().conmutar()


if __name__ == '__main__':
    root = tk.Tk()
    DashboardWiFi(root)
    root.mainloop()
