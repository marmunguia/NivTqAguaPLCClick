/*
 * RECEPTOR DE NIVEL DE AGUA - SITIO BASE (a 5 km del tanque)
 * ESP32 + pantalla OLED SSD1306 0.96" + LoRa Micoair LR900-F
 *
 * Recibe por el radio LoRa (Serial2) las lineas enviadas por el emisor:
 *     NV,<nivel_mm>,<porcentaje>,<corriente_mA>,<v_bateria>
 * y muestra en la pantalla: nivel en metros, porcentaje con barra
 * grafica, voltaje de la bateria del sitio remoto y estado del enlace.
 * Si no llegan datos en 60 s muestra "SIN SENAL".
 *
 * Conexiones (ver telemetria_esp32_lora.txt):
 *   OLED:    VDD->3V3, GND->GND, SDA->GPIO21, SCL->GPIO22
 *   LR900-F: 5V->5V, GND->GND, RX->GPIO17 (TX2), TX->GPIO16 (RX2)
 *   Buzzer (opcional): GPIO25 -> (+) buzzer activo, (-) -> GND
 *
 * Librerias requeridas: "Adafruit SSD1306" y "Adafruit GFX"
 */

#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>

// ------------------- CONFIGURACION -------------------
const long BAUD_RADIO = 57600;   // igual que el radio
#define PIN_RADIO_RX 16
#define PIN_RADIO_TX 17
#define PIN_BUZZER   25          // 0 = sin buzzer

const unsigned long TIMEOUT_SENAL_MS = 60000; // "SIN SENAL" tras 60 s
const int ALARMA_BAJO_MM = 500;   // pita si nivel <= 0.5 m
const int ALARMA_ALTO_MM = 4500;  // pita si nivel >= 4.5 m
// ------------------------------------------------------

Adafruit_SSD1306 oled(128, 64, &Wire, -1);

int   nivel_mm = -1;      // -1 = aun sin datos
float pct = 0, mA = 0, vbat = 0;
bool  fallaSensor = false;
unsigned long tUltimoDato = 0;
String buffer = "";

void procesarLinea(String linea) {
  linea.trim();
  if (!linea.startsWith("NV,")) return;

  if (linea.startsWith("NV,ERR")) {   // NV,ERR,SENSOR,<mA>,<vbat>
    fallaSensor = true;
    int p = linea.lastIndexOf(',');
    vbat = linea.substring(p + 1).toFloat();
    tUltimoDato = millis();
    return;
  }

  // NV,<mm>,<pct>,<mA>,<vbat>
  int c1 = linea.indexOf(',');
  int c2 = linea.indexOf(',', c1 + 1);
  int c3 = linea.indexOf(',', c2 + 1);
  int c4 = linea.indexOf(',', c3 + 1);
  if (c4 < 0) return;

  nivel_mm = linea.substring(c1 + 1, c2).toInt();
  pct      = linea.substring(c2 + 1, c3).toFloat();
  mA       = linea.substring(c3 + 1, c4).toFloat();
  vbat     = linea.substring(c4 + 1).toFloat();
  fallaSensor = false;
  tUltimoDato = millis();

  Serial.println(linea);  // eco por USB para depurar/registrar en PC
}

void dibujarPantalla() {
  bool sinSenal = (millis() - tUltimoDato > TIMEOUT_SENAL_MS) || nivel_mm < 0;

  oled.clearDisplay();
  oled.setTextColor(SSD1306_WHITE);

  oled.setTextSize(1);
  oled.setCursor(0, 0);
  oled.print("NIVEL TANQUE");
  oled.setCursor(86, 0);
  oled.print(vbat, 1);
  oled.print("V");

  if (sinSenal) {
    oled.setTextSize(2);
    oled.setCursor(10, 24);
    oled.print("SIN SENAL");
  } else if (fallaSensor) {
    oled.setTextSize(2);
    oled.setCursor(0, 24);
    oled.print("FALLA");
    oled.setCursor(0, 44);
    oled.print("SENSOR");
  } else {
    oled.setTextSize(3);
    oled.setCursor(0, 16);
    oled.print(nivel_mm / 1000.0, 2);
    oled.setTextSize(2);
    oled.print("m");

    // Barra de nivel
    int ancho = (int)(pct / 100.0 * 126.0);
    oled.drawRect(0, 46, 128, 12, SSD1306_WHITE);
    oled.fillRect(1, 47, ancho, 10, SSD1306_WHITE);

    oled.setTextSize(1);
    oled.setCursor(52, 36);
    oled.print(pct, 0);
    oled.print("%");
  }
  oled.display();

  // Alarma sonora
  if (PIN_BUZZER > 0) {
    bool alarma = !sinSenal && !fallaSensor && nivel_mm >= 0 &&
                  (nivel_mm <= ALARMA_BAJO_MM || nivel_mm >= ALARMA_ALTO_MM);
    digitalWrite(PIN_BUZZER, alarma && (millis() / 500) % 2 ? HIGH : LOW);
  }
}

void setup() {
  Serial.begin(115200);
  Serial2.begin(BAUD_RADIO, SERIAL_8N1, PIN_RADIO_RX, PIN_RADIO_TX);
  if (PIN_BUZZER > 0) pinMode(PIN_BUZZER, OUTPUT);

  if (!oled.begin(SSD1306_SWITCHCAPVCC, 0x3C)) {
    Serial.println("ERROR: OLED no responde. Revisar cableado I2C.");
  }
  oled.clearDisplay();
  oled.setTextColor(SSD1306_WHITE);
  oled.setTextSize(1);
  oled.setCursor(0, 0);
  oled.print("Esperando datos...");
  oled.display();

  Serial.println("Receptor de nivel iniciado.");
}

void loop() {
  while (Serial2.available()) {
    char c = (char)Serial2.read();
    if (c == '\n') {
      procesarLinea(buffer);
      buffer = "";
    } else if (buffer.length() < 120) {
      buffer += c;
    }
  }

  static unsigned long tPantalla = 0;
  if (millis() - tPantalla >= 500) {
    tPantalla = millis();
    dibujarPantalla();
  }
}
