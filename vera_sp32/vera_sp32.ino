#include <WiFi.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>

// ==================== TU CONFIGURACIÓN ====================
const char* ssid = "HONOR Magic7 Lite";
const char* password = "72225167";
const char* serverURL = "https://iotvera-production.up.railway.app/alerta";
// =========================================================

// Pines
const int sensorPin = 23;
const int buzzer    = 15;
const int ledPin    = 22;

// Variables globales
volatile bool inAlert = false;
volatile bool alertaEnviada = false;

// Timers no bloqueantes
unsigned long lastBlink = 0;
const unsigned long blinkInterval = 120;  // Más rápido y agresivo
unsigned long lastBeep = 0;
const unsigned long beepOn = 100;
const unsigned long beepOff = 150;

// Handle para la tarea de envío
TaskHandle_t tareaEnvioHandle = NULL;

void setup() {
  pinMode(sensorPin, INPUT);
  pinMode(buzzer, OUTPUT);
  pinMode(ledPin, OUTPUT);
  digitalWrite(ledPin, HIGH);

  Serial.begin(115200);
  Serial.println("Sistema Láser ARMADO - Iniciando...");

  // Conectar WiFi
  WiFi.begin(ssid, password);
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println("\nWiFi conectado!");
  Serial.print("IP: "); Serial.println(WiFi.localIP());

  // Crear tarea de envío en el núcleo 0 (WiFi funciona mejor aquí)
  xTaskCreatePinnedToCore(
    tareaEnviarAlerta,   // Función
    "EnviarAlerta",      // Nombre
    8192,                // Stack
    NULL,                // Parámetros
    1,                   // Prioridad
    &tareaEnvioHandle,   // Handle
    0                    // Núcleo 0 (mejor para WiFi)
  );

  Serial.println("Sistema listo - ¡Cualquier intruso será detectado al instante!");
}

void loop() {
  int estado = digitalRead(sensorPin);

  // === DETECCIÓN CON DEBOUNCE ===
  static int ultimoEstado = HIGH;
  static unsigned long ultimoCambio = 0;
  
  if (estado != ultimoEstado) {
    ultimoCambio = millis();
    ultimoEstado = estado;
  }
  if (millis() - ultimoCambio < 50) {
    controlarLED();
    return;
  }

  // === INTRUSO DETECTADO ===
  if (estado == HIGH) {
    inAlert = true;

    // Activar envío solo una vez por intrusión
    if (!alertaEnviada) {
      alertaEnviada = true;
      // Solo avisamos a la tarea, no bloqueamos aquí
      vTaskResume(tareaEnvioHandle);
    }

    sonarBuzzer();
    controlarLED();

  } else {
    inAlert = false;
    alertaEnviada = false;
    digitalWrite(buzzer, LOW);
    digitalWrite(ledPin, HIGH);  // LED siempre encendido cuando está seguro
  }

  delay(10); // Pequeño respiro para el núcleo 1
}

// === TAREA INDEPENDIENTE: ENVÍA ALERTA SIN BLOQUEAR NADA ===
void tareaEnviarAlerta(void *pvParameters) {
  for (;;) {
    vTaskSuspend(NULL); // Se queda dormida hasta que la activemos

    if (WiFi.status() == WL_CONNECTED) {
      HTTPClient http;
      http.begin(serverURL);
      http.addHeader("Content-Type", "application/json");

      DynamicJsonDocument doc(256);
      doc["mensaje"] = "¡INTRUSO DETECTADO! Láser cortado - Activando defensas";
      String payload;
      serializeJson(doc, payload);

      int codigo = http.POST(payload);
      if (codigo == 200) {
        Serial.println("ALERTA ENVIADA AL CUARTEL GENERAL");
      } else {
        Serial.printf("Fallo envío: %d\n", codigo);
      }
      http.end();
    }
  }
}

// === BUZZER NO BLOQUEANTE ===
void sonarBuzzer() {
  unsigned long ahora = millis();
  if (inAlert) {
    if (digitalRead(buzzer) == HIGH) {
      if (ahora - lastBeep >= beepOn) {
        digitalWrite(buzzer, LOW);
        lastBeep = ahora;
      }
    } else {
      if (ahora - lastBeep >= beepOff) {
        digitalWrite(buzzer, HIGH);
        lastBeep = ahora;
      }
    }
  }
}

// === LED PARPADEO NO BLOQUEANTE ===
void controlarLED() {
  if (inAlert) {
    unsigned long ahora = millis();
    if (ahora - lastBlink >= blinkInterval) {
      digitalWrite(ledPin, !digitalRead(ledPin));
      lastBlink = ahora;
    }
  } else {
    digitalWrite(ledPin, HIGH);
  }
}