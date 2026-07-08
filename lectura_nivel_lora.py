#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
Lectura remota de nivel de agua vía enlace LoRa (Micoair LR900-F).

El radio LR900-F conectado por USB-C a esta PC crea un puerto COM
virtual (chip CP2102). A través del enlace LoRa transparente, este
script actúa como maestro Modbus RTU y consulta al PLC CLICK
C0-02DD2-D (esclavo nodo 1) los registros DS1-DS6.

Requisitos:
    pip install pymodbus pyserial

Uso:
    1. Editar PUERTO según tu sistema:
       - Windows: "COM3", "COM4", ... (ver Administrador de dispositivos,
         "Silicon Labs CP210x USB to UART Bridge")
       - Linux:   "/dev/ttyUSB0"
    2. python lectura_nivel_lora.py

El nivel se muestra en pantalla cada INTERVALO segundos y se guarda
en nivel_log.csv (fecha, nivel_mm, nivel_m, crudo_adc).
"""

import csv
import datetime
import time

from pymodbus.client import ModbusSerialClient

# ------------------- CONFIGURACIÓN -------------------
PUERTO = "COM3"        # Puerto COM del radio LR900-F (base)
BAUDIOS = 57600        # Igual que el radio y el Puerto 2 del CLICK
ESCLAVO = 1            # Node Address del PLC CLICK
INTERVALO = 10         # Segundos entre lecturas
TIMEOUT = 3            # Segundos de espera (el LoRa agrega retardo)
ARCHIVO_LOG = "nivel_log.csv"

# Registros CLICK (DS1 = holding register 0)
REG_INICIO = 0         # DS1
NUM_REGS = 6           # DS1..DS6
# ------------------------------------------------------


def main():
    cliente = ModbusSerialClient(
        port=PUERTO,
        baudrate=BAUDIOS,
        bytesize=8,
        parity="N",
        stopbits=1,
        timeout=TIMEOUT,
        retries=2,
    )

    if not cliente.connect():
        print(f"ERROR: no se pudo abrir el puerto {PUERTO}.")
        print("Verifica el cable USB del radio y el número de puerto COM.")
        return

    print(f"Conectado a {PUERTO} @ {BAUDIOS} bps. Sondeando cada "
          f"{INTERVALO} s (Ctrl+C para salir).\n")

    while True:
        try:
            resp = cliente.read_holding_registers(
                address=REG_INICIO, count=NUM_REGS, slave=ESCLAVO
            )
            ahora = datetime.datetime.now()

            if resp.isError():
                print(f"[{ahora:%H:%M:%S}] Sin respuesta del PLC "
                      "(¿enlace LoRa caído? ¿PLC apagado?)")
            else:
                ds = resp.registers  # [DS1..DS6]
                crudo = ds[0]
                nivel_mm = ds[1]
                nivel_m = nivel_mm / 1000.0
                porcentaje = nivel_mm / 5000.0 * 100.0

                barra = "#" * int(porcentaje / 5)
                print(f"[{ahora:%H:%M:%S}] Nivel: {nivel_m:5.3f} m "
                      f"({porcentaje:5.1f}%) |{barra:<20}| "
                      f"ADC={crudo}")

                if nivel_mm >= ds[2]:
                    print("   *** ALARMA: NIVEL ALTO ***")
                if nivel_mm <= ds[3]:
                    print("   *** ALARMA: NIVEL BAJO ***")

                with open(ARCHIVO_LOG, "a", newline="") as f:
                    w = csv.writer(f)
                    if f.tell() == 0:
                        w.writerow(["fecha", "nivel_mm", "nivel_m",
                                    "crudo_adc"])
                    w.writerow([ahora.isoformat(timespec="seconds"),
                                nivel_mm, f"{nivel_m:.3f}", crudo])

        except KeyboardInterrupt:
            print("\nFinalizado por el usuario.")
            break
        except Exception as e:
            print(f"Error de comunicación: {e}")

        time.sleep(INTERVALO)

    cliente.close()


if __name__ == "__main__":
    main()
