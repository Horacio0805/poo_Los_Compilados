"""Estadísticas de los eventos registrados en la sesión del dashboard."""
import csv
from collections import Counter
import tkinter as tk
from tkinter import ttk, filedialog, messagebox

CATEGORIAS = ('Autorizado', 'Denegado', 'Intrusión', 'Otros')
COLORES = ('#63dfa1', '#e0bf75', '#ff8181', '#a5b3c5')


def clasificar(texto):
    # El firmware emite un segundo mensaje 'Acceso autorizado' al abrir
    # la puerta. Solo contamos el mensaje de decisión RFID en mayúsculas.
    simulado = texto.startswith('[SIMULADO] ')
    mensaje = texto.removeprefix('[SIMULADO] ').strip()
    if mensaje == 'ACCESO AUTORIZADO':
        categoria = 'Autorizado'
    elif mensaje == 'ACCESO DENEGADO':
        categoria = 'Denegado'
    elif mensaje in ('ALERTA DE SEGURIDAD', 'ALERTA: apertura no autorizada'):
        categoria = 'Intrusión'
    else:
        categoria = 'Otros'
    return categoria, 'Simulado' if simulado else 'No simulado'


class HistorialEventos:
    def __init__(self, registros):
        self.filas = []
        for fecha, texto in registros:
            categoria, origen = clasificar(texto)
            self.filas.append((fecha, categoria, origen, texto))

    def filtrar(self, categoria='Todas', origen='Todos', busqueda=''):
        consulta = busqueda.strip().casefold()
        return [fila for fila in self.filas
                if (categoria == 'Todas' or fila[1] == categoria)
                and (origen == 'Todos' or fila[2] == origen)
                and (not consulta or consulta in ' '.join(fila).casefold())]

    @staticmethod
    def contar(filas):
        conteo = Counter(fila[1] for fila in filas)
        return {categoria: conteo[categoria] for categoria in CATEGORIAS}

    @staticmethod
    def porcentaje_autorizado(conteo):
        total = conteo['Autorizado'] + conteo['Denegado']
        return 100 * conteo['Autorizado'] / total if total else None

    @staticmethod
    def exportar(ruta, filas):
        with open(ruta, 'w', newline='', encoding='utf-8-sig') as archivo:
            escritor = csv.writer(archivo)
            escritor.writerow(('fecha_hora', 'categoria', 'origen', 'evento'))
            escritor.writerows(filas)


class VentanaEstadisticas:
    def __init__(self, dashboard):
        self.dashboard = dashboard
        self.ventana = tk.Toplevel(dashboard.root)
        self.ventana.title('Los Compilados | Estadísticas e historial')
        self.ventana.geometry('920x620')
        self.ventana.minsize(680, 480)
        self.ventana.configure(bg=dashboard.FONDO)
        self.categoria = tk.StringVar(value='Todas')
        self.origen = tk.StringVar(value='Todos')
        self.busqueda = tk.StringVar()
        self.valores = {}
        self.filas = []
        self.ultima_consulta = None
        self.tarea = None
        self.construir()
        self.ventana.protocol('WM_DELETE_WINDOW', self.cerrar)
        self.actualizar()

    def etiqueta(self, padre, texto, color=None, tamano=10, negrita=False):
        return tk.Label(padre, text=texto, bg=padre.cget('bg'),
                        fg=color or self.dashboard.TEXTO,
                        font=('Segoe UI', tamano, 'bold' if negrita else 'normal'))

    def construir(self):
        d = self.dashboard
        r = self.ventana
        self.etiqueta(r, 'ESTADÍSTICAS DE ACCESO', d.ORO, 20, True).pack(
            anchor='w', padx=18, pady=(14, 2))
        self.etiqueta(r, 'Eventos conservados en memoria durante la sesión; no es un registro permanente.',
                      d.GRIS).pack(anchor='w', padx=18)
        filtros = tk.Frame(r, bg=d.PANEL, padx=10, pady=9)
        filtros.pack(fill='x', padx=18, pady=10)
        for titulo, variable, opciones in (
            ('Categoría', self.categoria, ('Todas',) + CATEGORIAS),
            ('Origen', self.origen, ('Todos', 'Simulado', 'No simulado')),
        ):
            self.etiqueta(filtros, titulo).pack(side='left', padx=(0, 4))
            combo = ttk.Combobox(filtros, textvariable=variable,
                                 values=opciones, state='readonly', width=13)
            combo.pack(side='left', padx=(0, 10))
        ttk.Entry(filtros, textvariable=self.busqueda, width=17).pack(
            side='left', fill='x', expand=True, padx=4)
        ttk.Button(filtros, text='Limpiar filtros', command=self.limpiar_filtros).pack(side='right')
        tarjetas = tk.Frame(r, bg=d.FONDO)
        tarjetas.pack(fill='x', padx=18)
        for i, (nombre, color) in enumerate(zip(CATEGORIAS, COLORES)):
            tarjetas.columnconfigure(i, weight=1, uniform='stats')
            marco = tk.Frame(tarjetas, bg=d.PANEL, padx=10, pady=8)
            marco.grid(row=0, column=i, sticky='nsew', padx=3)
            self.etiqueta(marco, nombre, d.GRIS).pack(anchor='w')
            self.valores[nombre] = self.etiqueta(marco, '0', color, 18, True)
            self.valores[nombre].pack(anchor='w')
        self.resumen = self.etiqueta(r, '', d.GRIS)
        self.resumen.pack(anchor='w', padx=20, pady=6)
        self.grafica = tk.Canvas(r, bg=d.PANEL, height=105, highlightthickness=0)
        self.grafica.pack(fill='x', padx=18)
        self.grafica.bind('<Configure>', lambda _: self.dibujar())
        marco = tk.Frame(r, bg=d.PANEL)
        marco.pack(fill='both', expand=True, padx=18, pady=9)
        self.tabla = ttk.Treeview(marco, show='headings', columns=('fecha', 'categoria', 'origen', 'evento'))
        for clave, titulo, ancho in (
            ('fecha', 'Fecha y hora', 155), ('categoria', 'Categoría', 100),
            ('origen', 'Origen', 100), ('evento', 'Evento', 420),
        ):
            self.tabla.heading(clave, text=titulo)
            self.tabla.column(clave, width=ancho, minwidth=70, stretch=clave == 'evento')
        scroll = ttk.Scrollbar(marco, orient='vertical', command=self.tabla.yview)
        horizontal = ttk.Scrollbar(marco, orient='horizontal', command=self.tabla.xview)
        self.tabla.configure(yscrollcommand=scroll.set, xscrollcommand=horizontal.set)
        scroll.pack(side='right', fill='y')
        horizontal.pack(side='bottom', fill='x')
        self.tabla.pack(fill='both', expand=True)
        pie = tk.Frame(r, bg=d.FONDO)
        pie.pack(fill='x', padx=18, pady=(0, 12))
        self.etiqueta(pie, 'Actualización automática cada segundo', d.GRIS).pack(side='left')
        ttk.Button(pie, text='Exportar selección CSV', command=self.exportar).pack(side='right')

    def limpiar_filtros(self):
        self.categoria.set('Todas')
        self.origen.set('Todos')
        self.busqueda.set('')

    def actualizar(self):
        # Todos los widgets se actualizan en el hilo principal de Tkinter.
        registros = self.dashboard.registros
        consulta = (len(registros), registros[0] if registros else None,
                    registros[-1] if registros else None, self.categoria.get(),
                    self.origen.get(), self.busqueda.get())
        if consulta != self.ultima_consulta:
            self.ultima_consulta = consulta
            historial = HistorialEventos(registros)
            self.filas = historial.filtrar(self.categoria.get(), self.origen.get(), self.busqueda.get())
            conteo = historial.contar(self.filas)
            for clave, valor in conteo.items():
                self.valores[clave].configure(text=str(valor))
            porcentaje = historial.porcentaje_autorizado(conteo)
            tasa = f'{porcentaje:.1f} %' if porcentaje is not None else 'Sin decisiones RFID'
            self.resumen.configure(text=f'{len(self.filas)} eventos filtrados | Tasa de autorización: {tasa}')
            self.tabla.delete(*self.tabla.get_children())
            # Mostrar los 500 más recientes; CSV conserva todo el filtro.
            for fila in reversed(self.filas[-500:]):
                self.tabla.insert('', 'end', values=fila)
            self.dibujar()
        self.tarea = self.ventana.after(1000, self.actualizar)

    def dibujar(self):
        c = self.grafica
        c.delete('all')
        conteo = HistorialEventos.contar(self.filas)
        maximo = max(1, *conteo.values())
        ancho = max(1, c.winfo_width() - 175)
        for i, (nombre, color) in enumerate(zip(CATEGORIAS, COLORES)):
            y = 14 + i * 23
            valor = conteo[nombre]
            c.create_text(10, y, anchor='w', text=nombre, fill=self.dashboard.TEXTO)
            if valor:
                c.create_rectangle(100, y-7, 100+ancho*valor/maximo, y+7, fill=color, outline='')
            c.create_text(108+ancho*valor/maximo, y, anchor='w', text=str(valor), fill=color)

    def exportar(self):
        ruta = filedialog.asksaveasfilename(parent=self.ventana, defaultextension='.csv',
                                           filetypes=[('CSV', '*.csv')])
        if ruta:
            try:
                HistorialEventos.exportar(ruta, self.filas)
            except OSError as error:
                messagebox.showerror('Exportación', str(error), parent=self.ventana)

    def cerrar(self):
        if self.tarea is not None:
            self.ventana.after_cancel(self.tarea)
        self.ventana.destroy()
