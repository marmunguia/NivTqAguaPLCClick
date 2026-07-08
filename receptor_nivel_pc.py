#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
Receptor de nivel de agua en PC (versión ESP32) — sitio base.

El radio LR900-F conectado por USB-C crea un puerto COM virtual
(chip CP2102). El ESP32 del tanque envía cada 10 s una línea:

    NV,<nivel_mm>,<porcentaje>,<corriente_mA>,<v_bateria>
    Ejemplo:  NV,2500,50.0,12.00,12.6

Este script la muestra en pantalla y la guarda en nivel_log.csv.

Requisitos:  pip install pyserial
Uso:         editar PUERTO y ejecutar  python receptor_nivel_pc.py
"""

import csv
import datetime

import serial

# ------------------- CONFIGURACIÓN -------------------
PUERTO = "COM3"        # Windows: COMx | Linux: /dev/ttyUSB0
BAUDIOS = 57600        # igual que el radio LR900-F
ARCHIVO_LOG = "nivel_log.csv"
ALARMA_BAJO_MM = 500   # avisar si nivel <= 0.5 m
ALARMA_ALTO_MM = 4500  # avisar si nivel >= 4.5 m
# ------------------------------------------------------


def main():
    try:
        puerto = serial.Serial(PUERTO, BAUDIOS, timeout=15)
    except serial.SerialException as e:
        print(f"ERROR: no se pudo abrir {PUERTO}: {e}")
        print("Verifica el cable USB del radio y el número de puerto COM.")
        return

    print(f"Escuchando {PUERTO} @ {BAUDIOS} bps (Ctrl+C para salir)...\n")

    while True:
        try:
            linea = puerto.readline().decode(errors="ignore").strip()
            ahora = datetime.datetime.now()

            if not linea:
                print(f"[{ahora:%H:%M:%S}] ... sin datos (¿enlace caído?)")
                continue
            if not linea.startswith("NV,"):
                continue

            partes = linea.split(",")
            if partes[1] == "ERR":
                print(f"[{ahora:%H:%M:%S}] *** FALLA DE SENSOR en el "
                      f"tanque *** ({linea})")
                continue

            nivel_mm = int(partes[1])
            pct = float(partes[2])
            ma = float(partes[3])
            vbat = float(partes[4])
            nivel_m = nivel_mm / 1000.0

            barra = "#" * int(pct / 5)
            print(f"[{ahora:%H:%M:%S}] Nivel: {nivel_m:5.3f} m "
                  f"({pct:5.1f}%) |{barra:<20}| "
                  f"{ma:5.2f} mA  Bat:{vbat:4.1f} V")

            if nivel_mm <= ALARMA_BAJO_MM:
                print("   *** ALARMA: NIVEL BAJO ***")
            if nivel_mm >= ALARMA_ALTO_MM:
                print("   *** ALARMA: NIVEL ALTO ***")
            if vbat < 11.8:
                print("   *** AVISO: batería baja en el sitio remoto ***")

            with open(ARCHIVO_LOG, "a", newline="") as f:
                w = csv.writer(f)
                if f.tell() == 0:
                    w.writerow(["fecha", "nivel_mm", "nivel_m",
                                "porcentaje", "corriente_mA", "vbat"])
                w.writerow([ahora.isoformat(timespec="seconds"),
                            nivel_mm, f"{nivel_m:.3f}", pct, ma, vbat])

        except KeyboardInterrupt:
            print("\nFinalizado por el usuario.")
            break
        except (ValueError, IndexError):
            print(f"Línea no válida: {linea!r}")

    puerto.close()


if __name__ == "__main__":
    main()
