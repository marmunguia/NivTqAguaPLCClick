/*
 * EMISOR DE NIVEL DE AGUA - SITIO TANQUE
 * ESP32 + ADS1115 + sensor sumergible 4-20mA (0-5m) + LoRa Micoair LR900-F
 *
 * Lee la corriente del sensor a traves de una resistencia shunt de 150 ohms
 * con el ADS1115 (I2C), calcula el nivel en mm y transmite cada 10 s una
 * linea de texto por el radio LoRa (Serial2, modo transparente):
 *
 *     NV,<nivel_mm>,<porcentaje>,<corriente_mA>,<v_bateria>
 *     Ejemplo:  NV,2500,50.0,12.00,12.6
 *
 * Conexiones (ver telemetria_esp32_lora.txt):
 *   ADS1115: VDD->3V3, GND->GND, SDA->GPIO21, SCL->GPIO22, ADDR->GND
 *            A0 -> union cable negro del sensor / shunt 150R (a GND)
 *   LR900-F: 5V->DC-DC 5V, GND->GND, RX->GPIO17 (TX2), TX->GPIO16 (RX2)
 *   Divisor de bateria: +12V --[100k]--(GPIO34)--[22k]-- GND
 *
 * Libreria requerida: "Adafruit ADS1X15" (Gestor de librerias)
 */

#include <Adafruit_ADS1X15.h>

// ------------------- CONFIGURACION -------------------
#define MODO_BAJO_CONSUMO 0   // 0 = siempre encendido (recomendado al inicio)
                              // 1 = duerme y despierta cada INTERVALO_SUEno_S

const unsigned long INTERVALO_TX_MS = 10000; // transmitir cada 10 s
const int INTERVALO_SUENO_S = 60;            // (modo bajo consumo) dormir 60 s

const float SHUNT_OHMS   = 150.0;  // valor real del shunt (medir con multimetro)
const float CAL_MA_CERO  = 4.00;   // corriente con tanque vacio (calibrar)
const float CAL_MA_SPAN  = 16.00;  // 20mA - 4mA
const float NIVEL_MAX_MM = 5000.0; // sensor de 0-5 m

const int   PIN_VBAT     = 34;     // divisor 100k/22k desde bateria 12V
const float DIVISOR_VBAT = (100.0 + 22.0) / 22.0;  // = 5.545
const float VREF_ADC     = 3.30;   // ajustar si la lectura difiere del multimetro

const long  BAUD_RADIO   = 57600;  // igual que el LR900-F de fabrica
#define PIN_RADIO_RX 16            // RX2 del ESP32  <- TX del radio
#define PIN_RADIO_TX 17            // TX2 del ESP32  -> RX del radio
// ------------------------------------------------------

Adafruit_ADS1115 ads;
bool adsOk = false;

float leerCorriente_mA() {
  // Promedio de 10 lecturas para filtrar ruido
  long suma = 0;
  for (int i = 0; i < 10; i++) {
    suma += ads.readADC_SingleEnded(0);
    delay(10);
  }
  float cuentas = suma / 10.0;
  // GAIN_ONE: +/-4.096V -> 0.125 mV por cuenta
  float volts = cuentas * 0.125e-3;
  return (volts / SHUNT_OHMS) * 1000.0;  // mA
}

float leerVBat() {
  long suma = 0;
  for (int i = 0; i < 10; i++) {
    suma += analogRead(PIN_VBAT);
    delay(2);
  }
  float v = (suma / 10.0) / 4095.0 * VREF_ADC;
  return v * DIVISOR_VBAT;
}

void medirYTransmitir() {
  float mA = adsOk ? leerCorriente_mA() : -1.0;
  float vbat = leerVBat();

  if (mA < 3.5) {
    // Lazo abierto, sensor desconectado o ADS1115 ausente
    String msg = "NV,ERR,SENSOR," + String(mA, 2) + "," + String(vbat, 1);
    Serial2.println(msg);
    Serial.println(msg + "  <- FALLA: revisar sensor/lazo 4-20mA");
    return;
  }

  float nivel_mm = (mA - CAL_MA_CERO) / CAL_MA_SPAN * NIVEL_MAX_MM;
  nivel_mm = constrain(nivel_mm, 0.0, NIVEL_MAX_MM);
  float pct = nivel_mm / NIVEL_MAX_MM * 100.0;

  String msg = "NV," + String((int)nivel_mm) + "," + String(pct, 1) +
               "," + String(mA, 2) + "," + String(vbat, 1);
  Serial2.println(msg);   // -> radio LoRa -> sitio base
  Serial.println(msg);    // -> USB (depuracion)
}

void setup() {
  Serial.begin(115200);                                        // USB debug
  Serial2.begin(BAUD_RADIO, SERIAL_8N1, PIN_RADIO_RX, PIN_RADIO_TX); // radio
  analogReadResolution(12);
  pinMode(PIN_VBAT, INPUT);

  adsOk = ads.begin(0x48);  // ADDR a GND
  if (adsOk) {
    ads.setGain(GAIN_ONE);  // +/-4.096V (shunt entrega 0.6-3.0V)
  } else {
    Serial.println("ERROR: ADS1115 no responde. Revisar cableado I2C.");
  }

  Serial.println("Emisor de nivel iniciado.");

#if MODO_BAJO_CONSUMO
  // Despierta, espera estabilizacion del sensor, transmite 3 veces y duerme.
  delay(3000);
  for (int i = 0; i < 3; i++) {
    medirYTransmitir();
    delay(1000);
  }
  esp_sleep_enable_timer_wakeup((uint64_t)INTERVALO_SUENO_S * 1000000ULL);
  Serial.println("Durmiendo...");
  Serial.flush();
  esp_deep_sleep_start();   // al despertar vuelve a ejecutar setup()
#endif
}

void loop() {
#if !MODO_BAJO_CONSUMO
  static unsigned long tUltima = 0;
  if (millis() - tUltima >= INTERVALO_TX_MS) {
    tUltima = millis();
    medirYTransmitir();
  }
#endif
}
