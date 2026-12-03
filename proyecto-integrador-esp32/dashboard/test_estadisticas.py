import csv
from pathlib import Path
import tempfile
import unittest

from estadisticas import HistorialEventos, clasificar


class TestEstadisticas(unittest.TestCase):
    def setUp(self):
        self.historial = HistorialEventos([
            ('2026-12-02 16:00:00', 'ACCESO AUTORIZADO'),
            ('2026-12-02 16:00:01', 'Acceso autorizado'),
            ('2026-12-02 16:00:02', 'ACCESO DENEGADO'),
            ('2026-12-02 16:00:03', 'ALERTA DE SEGURIDAD'),
            ('2026-12-02 16:00:04', 'PUERTA ABIERTA SIN RFID'),
            ('2026-12-02 16:00:05', '[SIMULADO] ACCESO AUTORIZADO'),
            ('2026-12-02 16:00:06', '[SIMULADO] ALERTA: apertura no autorizada'),
        ])

    def test_no_duplica_autorizacion(self):
        self.assertEqual(clasificar('Acceso autorizado')[0], 'Otros')
        self.assertEqual(clasificar('ACCESO AUTORIZADO')[0], 'Autorizado')

    def test_conteo(self):
        resultado = self.historial.contar(self.historial.filas)
        self.assertEqual(resultado, {'Autorizado': 2, 'Denegado': 1, 'Intrusión': 2, 'Otros': 2})

    def test_origen(self):
        self.assertEqual(len(self.historial.filtrar(origen='Simulado')), 2)
        self.assertEqual(len(self.historial.filtrar(origen='No simulado')), 5)

    def test_filtro_combinado(self):
        filas = self.historial.filtrar('Intrusión', 'Simulado', 'APERTURA')
        self.assertEqual(len(filas), 1)
        self.assertEqual(filas[0][2], 'Simulado')

    def test_sin_decisiones(self):
        conteo = self.historial.contar([])
        self.assertIsNone(self.historial.porcentaje_autorizado(conteo))

    def test_tasa(self):
        filas = self.historial.filtrar(origen='No simulado')
        self.assertEqual(self.historial.porcentaje_autorizado(self.historial.contar(filas)), 50.0)

    def test_exportar(self):
        filas = self.historial.filtrar(categoria='Denegado')
        with tempfile.TemporaryDirectory() as carpeta:
            ruta = Path(carpeta) / 'historial.csv'
            self.historial.exportar(ruta, filas)
            with ruta.open(encoding='utf-8-sig', newline='') as archivo:
                resultado = list(csv.reader(archivo))
            self.assertEqual(resultado[0], ['fecha_hora', 'categoria', 'origen', 'evento'])
            self.assertEqual(resultado[1], list(filas[0]))


if __name__ == '__main__':
    unittest.main()
