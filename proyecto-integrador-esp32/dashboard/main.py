import csv
import queue
import threading
import time
from datetime import datetime
import tkinter as tk
from tkinter import ttk, messagebox, filedialog
from tkinter.scrolledtext import ScrolledText

import serial
from serial.tools import list_ports
from estadisticas import VentanaEstadisticas

BAUDIOS = 115200
CAMPOS = ('puerta', 'cerradura', 'alarma', 'intrusion', 'acceso',
          'servo_ok', 'angulo', 'verde', 'rojo', 'heap')


def interpretar_estado(linea):
    if not linea.startswith('ESTADO|'):
        return None
    try:
        datos = {k: int(v) for k, v in
                 (parte.split('=', 1) for parte in linea.split('|')[1:])}
        if not all(k in datos for k in CAMPOS):
            return None
        if any(datos[k] not in (0, 1) for k in CAMPOS if k not in ('angulo', 'heap')):
            return None
        if not 0 <= datos['angulo'] <= 180 or datos['heap'] < 0:
            return None
        if 'pwm' in datos and not 20 <= datos['pwm'] <= 100:
            return None
        if 'pwm_ok' in datos and datos['pwm_ok'] not in (0, 1):
            return None
        return datos
    except (ValueError, TypeError):
        return None


class ComunicacionSerial:
    def __init__(self, eventos):
        self.eventos = eventos
        self.puerto = None
        self.hilo = None
        self.detener = threading.Event()

    def conectar(self, nombre):
        self.puerto = serial.Serial(nombre, BAUDIOS, timeout=0.2, write_timeout=0.3)
        self.detener.clear()
        self.hilo = threading.Thread(target=self.leer, daemon=True)
        self.hilo.start()

    def leer(self):
        buffer = bytearray()
        try:
            while not self.detener.is_set():
                fragmento = self.puerto.read(self.puerto.in_waiting or 1)
                if not fragmento:
                    continue
                buffer.extend(fragmento)
                while b'\n' in buffer:
                    linea, _, resto = buffer.partition(b'\n')
                    buffer = bytearray(resto)
                    texto = linea.decode('utf-8', errors='replace').strip()
                    if texto:
                        self.eventos.put(('linea', texto))
                if len(buffer) > 4096:
                    buffer.clear()
        except (serial.SerialException, OSError) as e:
            if not self.detener.is_set():
                self.eventos.put(('error', str(e)))

    def enviar(self, comando):
        if not self.puerto or not self.puerto.is_open:
            raise serial.SerialException('Puerto desconectado')
        self.puerto.write((comando + '\n').encode('ascii'))

    def desconectar(self):
        self.detener.set()
        if self.hilo and self.hilo.is_alive():
            self.hilo.join(timeout=0.6)
        if self.puerto:
            self.puerto.close()
        self.puerto = None
        self.hilo = None


class DashboardHMI:
    FONDO = '#10151d'
    PANEL = '#1b2430'
    ORO = '#e0bf75'
    TEXTO = '#e7edf5'
    VERDE = '#63dfa1'
    ROJO = '#ff8181'
    GRIS = '#a5b3c5'

    def __init__(self, root):
        self.root = root
        self.eventos = queue.Queue()
        self.serial = ComunicacionSerial(self.eventos)
        self.registros = []
        self.conectado = False
        self.ultimo_estado = None
        self.ultima_tarjeta = 'Sin lectura'
        self.estado = {}
        self.labels = {}
        root.title('Los Compilados | Control de acceso RFID')
        root.geometry('1050x750')
        root.minsize(760, 640)
        root.configure(bg=self.FONDO)
        root.protocol('WM_DELETE_WINDOW', self.salir)
        self.construir()
        self.actualizar_puertos()
        self.root.after(80, self.procesar_eventos)

    def construir(self):
        r = self.root
        encabezado = tk.Frame(r, bg=self.FONDO)
        encabezado.pack(fill='x', padx=22, pady=(17, 9))
        tk.Label(encabezado, text='CONTROL DE ACCESO RFID', font=('Segoe UI', 23, 'bold'),
                 fg=self.ORO, bg=self.FONDO).pack(anchor='w')
        tk.Label(encabezado, text='LOS COMPILADOS  /  ESP32 HMI  /  ETAPA 3',
                 fg=self.GRIS, bg=self.FONDO, font=('Segoe UI', 10)).pack(anchor='w')
        barra = tk.Frame(r, bg=self.PANEL, padx=12, pady=10)
        barra.pack(fill='x', padx=22, pady=6)
        tk.Label(barra, text='Puerto COM', bg=self.PANEL, fg=self.TEXTO).pack(side='left')
        self.combo = ttk.Combobox(barra, state='readonly', width=13)
        self.combo.pack(side='left', padx=8)
        ttk.Button(barra, text='Actualizar', command=self.actualizar_puertos).pack(side='left', padx=3)
        self.boton_conexion = ttk.Button(barra, text='Conectar', command=self.conmutar)
        self.boton_conexion.pack(side='left', padx=3)
        self.conexion = tk.Label(barra, text='DESCONECTADO', fg=self.GRIS, bg=self.PANEL,
                                font=('Segoe UI', 10, 'bold'))
        self.conexion.pack(side='right')
        grilla = tk.Frame(r, bg=self.FONDO)
        grilla.pack(fill='x', padx=18, pady=5)
        for i in range(4):
            grilla.columnconfigure(i, weight=1, uniform='tarjetas')
        tarjetas = [('puerta', 'Sensor de puerta'), ('cerradura', 'Cerradura'),
                    ('alarma', 'Buzzer'), ('intrusion', 'Intrusión'),
                    ('acceso', 'Autorización'), ('rfid', 'Última tarjeta RFID'),
                    ('angulo', 'Ángulo ordenado'), ('heap', 'Heap libre')]
        for i, (clave, titulo) in enumerate(tarjetas):
            panel = tk.Frame(grilla, bg=self.PANEL, padx=11, pady=11)
            panel.grid(row=i // 4, column=i % 4, sticky='nsew', padx=4, pady=4)
            tk.Label(panel, text=titulo, bg=self.PANEL, fg=self.GRIS,
                     font=('Segoe UI', 10)).pack(anchor='w')
            self.labels[clave] = tk.Label(panel, text='—', bg=self.PANEL, fg=self.TEXTO,
                                         font=('Segoe UI', 12, 'bold'), wraplength=165)
            self.labels[clave].pack(anchor='w', pady=(7, 0))
        controles = tk.Frame(r, bg=self.PANEL, padx=12, pady=10)
        controles.pack(fill='x', padx=22, pady=6)
        tk.Label(controles, text='CONTROL Y DIAGNÓSTICO', bg=self.PANEL, fg=self.ORO,
                 font=('Segoe UI', 10, 'bold')).pack(anchor='w')
        fila = tk.Frame(controles, bg=self.PANEL)
        fila.pack(fill='x', pady=(7, 0))
        self.botones = []
        for titulo, comando in [('Solicitar estado', 'ESTADO'), ('Consultar nodos', 'NODOS'),
                                ('Cerrar cerradura', 'CERRAR'), ('Probar buzzer', 'ALARMA_PRUEBA')]:
            boton = ttk.Button(fila, text=titulo, command=lambda c=comando: self.enviar(c), state='disabled')
            boton.pack(side='left', padx=(0, 8))
            self.botones.append(boton)
        self.leds = tk.Label(controles, text='LED verde: —    LED rojo: —    Servo: —',
                             fg=self.GRIS, bg=self.PANEL)
        self.leds.pack(anchor='w', pady=(8, 0))
        pwm_fila = tk.Frame(controles, bg=self.PANEL)
        pwm_fila.pack(fill='x', pady=(4, 0))
        tk.Label(pwm_fila, text='PWM LED verde (%)', bg=self.PANEL,
                 fg=self.TEXTO).pack(side='left')
        self.valor_pwm = tk.IntVar(value=100)
        self.slider_pwm = tk.Scale(pwm_fila, from_=20, to=100,
                                  orient='horizontal', resolution=5,
                                  variable=self.valor_pwm, length=200,
                                  bg=self.PANEL, fg=self.TEXTO,
                                  highlightthickness=0, state='disabled')
        self.slider_pwm.pack(side='left', padx=8)
        self.boton_pwm = ttk.Button(pwm_fila, text='Aplicar PWM',
                                    command=self.aplicar_pwm, state='disabled')
        self.boton_pwm.pack(side='left', padx=8)
        self.pwm_estado = tk.Label(pwm_fila, text='PWM confirmado: —',
                                   bg=self.PANEL, fg=self.GRIS)
        self.pwm_estado.pack(side='left', padx=8)
        bitacora = tk.Frame(r, bg=self.PANEL, padx=12, pady=10)
        bitacora.pack(fill='both', expand=True, padx=22, pady=(6, 16))
        superior = tk.Frame(bitacora, bg=self.PANEL)
        superior.pack(fill='x')
        tk.Label(superior, text='BITÁCORA DE EVENTOS', bg=self.PANEL, fg=self.ORO,
                 font=('Segoe UI', 11, 'bold')).pack(side='left')
        ttk.Button(superior, text='Exportar CSV', command=self.exportar).pack(side='right')
        ttk.Button(
            superior,
            text='Estadisticas',
            command=lambda: VentanaEstadisticas(self)
        ).pack(side='right', padx=8)
        self.log = ScrolledText(bitacora, height=8, bg='#0a0f15', fg=self.TEXTO,
                                insertbackground=self.TEXTO, font=('Consolas', 10), state='disabled')
        self.log.pack(fill='both', expand=True, pady=(8, 0))
        self.log.tag_configure('alerta', foreground=self.ROJO)
        self.log.tag_configure('ok', foreground=self.VERDE)
        self.log.tag_configure('normal', foreground=self.TEXTO)

    def actualizar_puertos(self):
        puertos = [p.device for p in list_ports.comports()]
        actual = self.combo.get()
        self.combo['values'] = puertos
        self.combo.set(actual if actual in puertos else (puertos[0] if puertos else ''))

    def registrar(self, texto):
        fecha = datetime.now().isoformat(sep=' ', timespec='seconds')
        self.registros.append((fecha, texto))
        if len(self.registros) > 10000:
            del self.registros[:1000]
        mayus = texto.upper()
        tag = 'alerta' if any(x in mayus for x in ('ALERTA', 'DENEGADO', 'RECHAZADO', 'ERROR')) else ('ok' if 'AUTORIZADO' in mayus or 'EJECUTADO' in mayus else 'normal')
        self.log.configure(state='normal')
        self.log.insert('end', f'[{fecha}] {texto}\n', tag)
        if int(self.log.index('end-1c').split('.')[0]) > 2000:
            self.log.delete('1.0', '201.0')
        self.log.see('end')
        self.log.configure(state='disabled')

    def controles_activos(self, activo):
        for boton in self.botones:
            boton.configure(state='normal' if activo else 'disabled')
        disponible = activo and self.estado.get('pwm_ok') == 1
        estado = 'normal' if disponible else 'disabled'
        self.slider_pwm.configure(state=estado)
        self.boton_pwm.configure(state=estado)

    def aplicar_pwm(self):
        if self.estado.get('pwm_ok') == 1:
            self.enviar(f'PWM={self.valor_pwm.get()}')

    def conmutar(self):
        if self.conectado:
            self.desconectar()
            return
        if not self.combo.get():
            messagebox.showwarning('Puerto', 'Selecciona un puerto COM.')
            return
        try:
            self.serial.conectar(self.combo.get())
        except (serial.SerialException, OSError) as e:
            messagebox.showerror('Conexión', str(e))
            return
        self.conectado = True
        self.ultimo_estado = None
        self.ultima_tarjeta = 'Sin lectura'
        self.combo.configure(state='disabled')
        self.boton_conexion.configure(text='Desconectar')
        self.conexion.configure(text='ESPERANDO DATOS', fg=self.ORO)
        self.registrar('Puerto abierto: ' + self.combo.get())

    def desconectar(self):
        self.conectado = False
        self.serial.desconectar()
        while not self.eventos.empty():
            try:
                self.eventos.get_nowait()
            except queue.Empty:
                break
        self.combo.configure(state='readonly')
        self.boton_conexion.configure(text='Conectar')
        self.conexion.configure(text='DESCONECTADO', fg=self.GRIS)
        self.controles_activos(False)
        self.ultimo_estado = None
        self.estado.clear()
        self.limpiar_estado()
        self.registrar('Puerto desconectado')

    def limpiar_estado(self):
        for label in self.labels.values():
            label.configure(text='—', fg=self.GRIS)
        self.leds.configure(text='LED verde: —    LED rojo: —    Servo: —')
        self.pwm_estado.configure(text='PWM confirmado: —')

    def enviar(self, comando):
        if not self.conectado or self.ultimo_estado is None or time.monotonic() - self.ultimo_estado > 3:
            return
        try:
            self.serial.enviar(comando)
            self.registrar('Comando enviado: ' + comando)
        except (serial.SerialException, OSError) as e:
            self.registrar('ERROR al enviar: ' + str(e))
            self.desconectar()

    def pintar(self, clave, texto, color):
        self.labels[clave].configure(text=texto, fg=color)

    def mostrar_estado(self, d):
        self.ultimo_estado = time.monotonic()
        self.estado = d
        self.conexion.configure(text='CONECTADO / EN VIVO', fg=self.VERDE)
        self.controles_activos(True)
        confirmado = str(d['pwm']) + '%' if d.get('pwm_ok') == 1 and 'pwm' in d else 'No disponible'
        self.pwm_estado.configure(text='PWM confirmado: ' + confirmado)
        self.pintar('puerta', 'ABIERTA' if d['puerta'] else 'CERRADA', self.ORO if d['puerta'] else self.VERDE)
        self.pintar('cerradura', ('DESBLOQUEADA' if d['cerradura'] else 'BLOQUEADA') if d['servo_ok'] else 'NO DISPONIBLE', self.ORO if d['servo_ok'] else self.ROJO)
        self.pintar('alarma', 'ACTIVO' if d['alarma'] else 'APAGADO', self.ROJO if d['alarma'] else self.VERDE)
        self.pintar('intrusion', 'DETECTADA' if d['intrusion'] else 'SIN ALERTA', self.ROJO if d['intrusion'] else self.VERDE)
        self.pintar('acceso', 'VIGENTE' if d['acceso'] else 'EN ESPERA', self.VERDE if d['acceso'] else self.GRIS)
        self.pintar('rfid', self.ultima_tarjeta, self.TEXTO)
        self.pintar('angulo', f"{d['angulo']}°" if d['servo_ok'] else '—', self.TEXTO)
        self.pintar('heap', f"{d['heap']:,} bytes", self.TEXTO)
        self.leds.configure(text=f"LED verde: {'ON' if d['verde'] else 'OFF'}    LED rojo: {'ON' if d['rojo'] else 'OFF'}    Servo: {'Inicializado' if d['servo_ok'] else 'Error'}")
        if d['puerta'] or d['intrusion'] or not d['servo_ok']:
            self.botones[2].configure(state='disabled')
        if d['alarma'] or d['intrusion']:
            self.botones[3].configure(state='disabled')

    def procesar_eventos(self):
        for _ in range(150):
            try:
                tipo, texto = self.eventos.get_nowait()
            except queue.Empty:
                break
            if not self.conectado:
                continue
            if tipo == 'error':
                self.registrar('ERROR de comunicación: ' + texto)
                self.desconectar()
                break
            if texto.startswith('ESTADO|'):
                datos = interpretar_estado(texto)
                if datos is not None:
                    self.mostrar_estado(datos)
                else:
                    self.registrar('Trama de estado inválida')
            elif not texto.startswith('==='):
                if texto.startswith('Tarjeta detectada:'):
                    self.ultima_tarjeta = texto.split(':', 1)[1].strip()
                    self.pintar('rfid', self.ultima_tarjeta, self.TEXTO)
                self.registrar(texto.removeprefix('EVENTO|'))
        if self.conectado and self.ultimo_estado is not None and time.monotonic() - self.ultimo_estado > 3:
            self.conexion.configure(text='SIN TELEMETRÍA RECIENTE', fg=self.ROJO)
            self.controles_activos(False)
            self.limpiar_estado()
        self.root.after(80, self.procesar_eventos)

    def exportar(self):
        ruta = filedialog.asksaveasfilename(defaultextension='.csv', filetypes=[('CSV', '*.csv')])
        if ruta:
            try:
                with open(ruta, 'w', newline='', encoding='utf-8-sig') as archivo:
                    escritor = csv.writer(archivo)
                    escritor.writerow(['fecha_hora', 'evento'])
                    escritor.writerows(self.registros)
            except OSError as e:
                messagebox.showerror('Exportación', str(e))

    def salir(self):
        self.serial.desconectar()
        self.root.destroy()


if __name__ == '__main__':
    ventana = tk.Tk()
    DashboardHMI(ventana)
    ventana.mainloop()
