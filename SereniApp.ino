#include <WiFi.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>

// ============================================================================
//  CONFIGURACIÓN DE RED - WiFi de la escuela
// ============================================================================
const char* ssid = "LABORATORIO SISTEMAS_Wi-Fi5";
const char* password = "ISC1478520369.";

// ============================================================================
//  CONFIGURACIÓN DEL SERVIDOR - Túnel de Cloudflare
// ============================================================================
const char* serverURL = "https://pest-carrying-certificate-briefing.trycloudflare.com/api/pulse";

// ============================================================================
//  CONFIGURACIÓN DEL SENSOR (GPIO2 = D0 = A0)
// ============================================================================
const int SENSOR_PIN = 2;           // GPIO2 = pin analógico A0
const int INTERVALO_MUESTRA = 10;    // ms entre lecturas
const int INTERVALO_ENVIO = 5000;    // Enviar datos al servidor cada 5 segundos

// Umbrales de pulso
const int BPM_NORMAL_MIN = 60;
const int BPM_NORMAL_MAX = 100;

// ============================================================================
//  VARIABLES GLOBALES
// ============================================================================
int bpm = 0;
String estadoPulso = "normal";
unsigned long ultimoEnvio = 0;
unsigned long tiempoInicio = 0;

// Detección de picos (latidos)
int valorMax = 0;
int valorMin = 4095;
unsigned long tiempoUltimoPico = 0;
bool enPico = false;

// ============================================================================
//  SETUP - Configuración inicial
// ============================================================================
void setup() {
  Serial.begin(115200);
  delay(1000);
  
  Serial.println("");
  Serial.println("================================");
  Serial.println("     SERENIAPP - Sensor de Pulso");
  Serial.println("================================");
  Serial.println("");
  
  // Configurar el pin analógico
  pinMode(SENSOR_PIN, INPUT);
  analogReadResolution(12);        // ADC de 12 bits (0-4095)
  analogSetAttenuation(ADC_11db);  // Rango 0-3.3V
  
  // Conectar a WiFi con mejora de potencia
  conectarWiFi();
  
  tiempoInicio = millis();
  
  Serial.println("");
  Serial.println("✅ Coloca el dedo FIRMEMENTE sobre el sensor");
  Serial.println("   (sin presionar demasiado, mantén el dedo estable)");
  Serial.println("");
}

// ============================================================================
//  LOOP PRINCIPAL
// ============================================================================
void loop() {
  // Leer el sensor y calcular BPM
  leerSensorYBPM();
  
  // Enviar datos al servidor cada 5 segundos (solo si hay pulso válido)
  if (bpm > 0 && (millis() - ultimoEnvio >= INTERVALO_ENVIO)) {
    enviarAlServidor(bpm);
    ultimoEnvio = millis();
  }
  
  delay(INTERVALO_MUESTRA);
}

// ============================================================================
//  FUNCIÓN: Leer sensor y calcular BPM
// ============================================================================
void leerSensorYBPM() {
  int valorSensor = analogRead(SENSOR_PIN);
  unsigned long ahora = millis();
  
  // Actualizar máximos y mínimos dinámicamente
  if (valorSensor > valorMax) {
    valorMax = valorSensor;
  }
  if (valorSensor < valorMin) {
    valorMin = valorSensor;
  }
  
  // Calcular umbral dinámico (50% entre mínimo y máximo)
  int umbral = valorMin + (valorMax - valorMin) / 2;
  
  // Detectar flanco ascendente (latido)
  if (valorSensor > umbral && !enPico) {
    enPico = true;
    
    if (tiempoUltimoPico > 0) {
      unsigned long intervalo = ahora - tiempoUltimoPico;
      
      // Filtrar intervalos válidos (entre 300ms y 2000ms)
      if (intervalo >= 300 && intervalo <= 2000) {
        bpm = 60000 / intervalo;
        
        // Clasificar el pulso
        if (bpm < BPM_NORMAL_MIN) {
          estadoPulso = "bajo";
        } else if (bpm <= BPM_NORMAL_MAX) {
          estadoPulso = "normal";
        } else {
          estadoPulso = "elevado";
        }
        
        // Mostrar en monitor serie cada 5 segundos
        static unsigned long ultimaImpresion = 0;
        if (ahora - ultimaImpresion >= 5000) {
          Serial.print("💓 BPM: ");
          Serial.print(bpm);
          Serial.print(" | ");
          Serial.println(estadoPulso);
          ultimaImpresion = ahora;
        }
      }
    }
    tiempoUltimoPico = ahora;
  }
  else if (valorSensor < umbral) {
    enPico = false;
  }
  
  // Reiniciar máximos y mínimos cada 5 segundos (adaptación dinámica)
  if (ahora - tiempoInicio >= 5000) {
    valorMax = valorMax * 0.9;
    valorMin = valorMin * 1.1;
    
    // Limitar valores
    if (valorMax < 500) valorMax = 500;
    if (valorMin > 3500) valorMin = 3500;
    
    tiempoInicio = ahora;
  }
}

// ============================================================================
//  FUNCIÓN: Enviar datos al servidor
// ============================================================================
void enviarAlServidor(int bpm) {
  // Verificar conexión WiFi
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("⚠️ WiFi desconectado. Reconectando...");
    conectarWiFi();
    return;
  }
  
  HTTPClient http;
  http.begin(serverURL);
  http.addHeader("Content-Type", "application/json");
  
  // Crear JSON
  StaticJsonDocument<256> doc;
  doc["bpm"] = bpm;
  doc["userId"] = "default";
  doc["estado"] = estadoPulso;
  
  String jsonBody;
  serializeJson(doc, jsonBody);
  
  Serial.print("📤 Enviando: ");
  Serial.print(bpm);
  Serial.print(" BPM - ");
  Serial.println(estadoPulso);
  
  int httpCode = http.POST(jsonBody);
  
  if (httpCode == 200) {
    Serial.println("✅ Datos enviados correctamente al servidor");
    
    // Verificar respuesta
    String respuesta = http.getString();
    StaticJsonDocument<256> respDoc;
    deserializeJson(respDoc, respuesta);
    if (respDoc["proactive"] == true) {
      Serial.println("📨 Mensaje proactivo generado por el servidor!");
    }
  } else {
    Serial.print("❌ Error HTTP: ");
    Serial.println(httpCode);
  }
  
  http.end();
}

// ============================================================================
//  FUNCIÓN: Conectar a WiFi con mejora de potencia
// ============================================================================
void conectarWiFi() {
  Serial.print("📡 Conectando a WiFi: ");
  Serial.println(ssid);
  
  WiFi.mode(WIFI_STA);
  delay(100);
  
  // Ajustar potencia de transmisión para mejor señal
  WiFi.setTxPower(WIFI_POWER_8_5dBm);
  
  WiFi.begin(ssid, password);
  
  int intentos = 0;
  while (WiFi.status() != WL_CONNECTED && intentos < 25) {
    delay(500);
    Serial.print(".");
    intentos++;
  }
  
  Serial.println("");
  
  if (WiFi.status() == WL_CONNECTED) {
    Serial.println("✅ WiFi conectado exitosamente!");
    Serial.print("   IP: ");
    Serial.println(WiFi.localIP());
    Serial.print("   RSSI: ");
    Serial.print(WiFi.RSSI());
    Serial.println(" dBm");
  } else {
    Serial.println("❌ No se pudo conectar al WiFi");
    Serial.println("   Verifica el nombre de la red y contraseña");
  }
}