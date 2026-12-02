import tkinter as tk
from tkinter import ttk
from main import DashboardHMI


class SimuladorHMI(DashboardHMI):

    def __init__(self, root):
        super().__init__(root)

        root.title("Los Compilados | Simulador HMI")

        self.boton_conexion.configure(state="disabled")
        self.combo.configure(state="disabled")

        panel = tk.Frame(root, bg=self.PANEL)
        panel.pack(
            side="top",
            fill="x",
            padx=22,
            pady=8,
            before=root.pack_slaves()[0]
)

        escenarios = [
            ("Estado normal", self.normal),
            ("Acceso autorizado", self.autorizado),
            ("Acceso denegado", self.denegado),
            ("Intrusion", self.intrusion)
        ]

        for texto, accion in escenarios:
            ttk.Button(
                panel,
                text=texto,
                command=accion
            ).pack(side="left", padx=5, pady=8)

        self.normal()

    def simular(self, evento, **cambios):

        datos = {
            "puerta": 0,
            "cerradura": 0,
            "alarma": 0,
            "intrusion": 0,
            "acceso": 0,
            "servo_ok": 1,
            "angulo": 0,
            "verde": 0,
            "rojo": 1,
            "heap": 250000
        }

        datos.update(cambios)

        self.mostrar_estado(datos)

        self.conexion.configure(
            text="MODO SIMULACION",
            fg=self.ORO
        )

        self.controles_activos(False)
        self.registrar("[SIMULADO] " + evento)

    def normal(self):
        self.ultima_tarjeta = "Sin lectura"
        self.simular("Sistema en estado normal")

    def autorizado(self):
        self.ultima_tarjeta = "TARJETA DEMO A"

        self.simular(
            "ACCESO AUTORIZADO",
            acceso=1,
            cerradura=1,
            angulo=90,
            verde=1,
            rojo=0
        )

    def denegado(self):
        self.ultima_tarjeta = "TARJETA DEMO B"

        self.simular(
            "ACCESO DENEGADO",
            alarma=1
        )

    def intrusion(self):
        self.simular(
            "ALERTA: apertura no autorizada",
            puerta=1,
            alarma=1,
            intrusion=1
        )


if __name__ == "__main__":
    ventana = tk.Tk()
    SimuladorHMI(ventana)
    ventana.mainloop()