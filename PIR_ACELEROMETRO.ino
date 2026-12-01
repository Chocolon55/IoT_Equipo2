// Fusión: PIR + Relé  y  Acelerómetro (ADXL) + LED RGB en un solo ESP8266
// Por Vicente Roldán y Diego López


#include <ESP8266WiFi.h>
#include <WiFiClient.h>
#include <ESP8266HTTPClient.h>


const int RelePin = 12;   // D7 (GPIO13) -> IN del relé
const int PIRPin  = 13;   // D6 (GPIO12) -> OUT del PIR

const int pinRojo  = 4;   // D2
const int pinVerde =5;  // D1
const int pinAzul  = 16;   // D0
const int pinAcelerometro = A0;

#define WIFI_SSID "Tec-IoT"
#define WIFI_PASSWORD "spotless.magnetic.bridge"
// API
const char* IOT_TOKEN = "a9c277564a332cf24b45a0d81310f08dde38d2eb06763886";
String URL_BASE          = "http://10.22.202.119:3080/iot/api/";
String URL_POST_MEDICION = URL_BASE + "insertMedicion";
String URL_POST_EVENTO   = URL_BASE + "insertEvento";
String URL_GET_ESTADO    = URL_BASE + "getEstadoActuador/";

const int ID_SENSOR_PIR   = 1;
const int ID_ACTUADOR_REL = 1;
const int ID_SENSOR_ADXL  = 2;
const int ID_ACTUADOR_LED = 2;

HTTPClient httpClient;
WiFiClient wClient;

// PIR / Relé
int  estadoAnterior = LOW;
int  estadoCandidatoPIR = LOW;
unsigned long desdeCambioPIR = 0;
const unsigned long CONFIRMACION_PIR_MS = 2000;
bool releActivo     = false;
bool ultimoEnvioOK  = true;
unsigned long ultimoGET = 0;
const unsigned long INTERVALO_GET = 10000;

// Acelerómetro / LED
int  lecturaReposo = 0;
const int umbralCaida = 100;
bool estadoCaidaPrevio = false;
int  contadorCaidas = 0;

void setup() {
  Serial.begin(115200);

  // PIR y relé
  pinMode(PIRPin, INPUT);
  pinMode(RelePin, INPUT);   // relé apagado (pin flotante)

  // LED RGB
  pinMode(pinRojo, OUTPUT);
  pinMode(pinVerde, OUTPUT);
  pinMode(pinAzul, OUTPUT);
  setColorRGB(0, 0, 0);

  conectarWiFi();
  calibrarAcelerometro();

  Serial.println("Evento_Num,Tiempo_Seg,Lectura_A0,Diferencia,Estado");
}

void loop() {
  // Reconectar Wi-Fi si se cayó (sin bloquear los sensores)
  if (WiFi.status() != WL_CONNECTED) {
    WiFi.reconnect();
  }

  tareaPIR();
  tareaAcelerometro();
  tareaGETEstado();

  delay(100);
}

// PIR y RELÉ, Diego López

void tareaPIR() {
  int movimiento = digitalRead(PIRPin);
  unsigned long ahora = millis();

  if (movimiento != estadoCandidatoPIR) {
    estadoCandidatoPIR = movimiento;
    desdeCambioPIR = ahora;
  }

  // Confirma que la señal se mantenga estable antes de actuar y registrar.
  if (movimiento != estadoAnterior &&
      ahora - desdeCambioPIR >= CONFIRMACION_PIR_MS) {
    estadoAnterior = movimiento;

    Serial.println("-----------------------------------");
    Serial.print("PIR: ");
    Serial.println(movimiento);

    if (movimiento == HIGH) encenderRele();
    else                    apagarRele();

    bool okMedicion = postMedicion(ID_SENSOR_PIR, movimiento);

    bool okEvento;
    if (movimiento == HIGH) {
      okEvento = postEvento(ID_ACTUADOR_REL, "Movimiento detectado", "ACTIVO");
    } else {
      okEvento = postEvento(ID_ACTUADOR_REL, "Sin movimiento", "INACTIVO");
    }

    ultimoEnvioOK = (okMedicion && okEvento);
    if (!ultimoEnvioOK) {
      Serial.println("No se pudo guardar la informacion del PIR en la API");
    }
  }
}

// ACELERÓMETRO -> LED RGB, Vicente Roldán
void tareaAcelerometro() {
  int lecturaActual = analogRead(pinAcelerometro);
  int diferencia = abs(lecturaActual - lecturaReposo);
  float tiempoSegundos = millis() / 1000.0;

  if (diferencia >= umbralCaida) {
    setColorRGB(255, 0, 0);

    if (!estadoCaidaPrevio) {
      estadoCaidaPrevio = true;
      contadorCaidas++;

      Serial.print(contadorCaidas); Serial.print(",");
      Serial.print(tiempoSegundos); Serial.print(",");
      Serial.print(lecturaActual);  Serial.print(",");
      Serial.print(diferencia);     Serial.print(",");
      Serial.println("ALERTA_CAIDA");

      postMedicion(ID_SENSOR_ADXL, lecturaActual);
      postEvento(ID_ACTUADOR_LED, "Caida detectada", "ROJO");
    }
  } else {
    setColorRGB(0, 255, 0);

    if (estadoCaidaPrevio) {
      estadoCaidaPrevio = false;
      Serial.println("-,-,-,-,ESTABILIZADO");
      postEvento(ID_ACTUADOR_LED, "Estabilizado", "VERDE");
    }
  }
}

void calibrarAcelerometro() {
  long suma = 0;
  for (int i = 0; i < 10; i++) {
    suma += analogRead(pinAcelerometro);
    delay(50);
  }
  lecturaReposo = suma / 10;
  Serial.print("Lectura en reposo: ");
  Serial.println(lecturaReposo);
}


void setColorRGB(int r, int g, int b) {
  digitalWrite(pinRojo,  r > 0 ? HIGH : LOW);
  digitalWrite(pinVerde, g > 0 ? HIGH : LOW);
  digitalWrite(pinAzul,  b > 0 ? HIGH : LOW);
}

 // GET periódico del estado del relé
void tareaGETEstado() {
  if (millis() - ultimoGET >= INTERVALO_GET) {
    ultimoGET = millis();
    if (ultimoEnvioOK) {
      logGETestado();
    }
  }
}

//  Wi-Fi
void conectarWiFi() {
  WiFi.mode(WIFI_STA);
  WiFi.disconnect();
  delay(100);

  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  Serial.print("Conectando a red WiFi \"");
  Serial.print(WIFI_SSID);
  Serial.print("\"");

  int intentos = 0;
  while (WiFi.status() != WL_CONNECTED && intentos < 40) {
    delay(500);
    Serial.print(".");
    intentos++;
  }

  if (WiFi.status() == WL_CONNECTED) {
    Serial.print("\nConectado! IP: ");
    Serial.println(WiFi.localIP());
  } else {
    Serial.println("\nNo se pudo conectar. Se reintentara.");
  }
}

//  Control del relé
void encenderRele() {
  pinMode(RelePin, OUTPUT);
  digitalWrite(RelePin, LOW);   // foco encendido
  releActivo = true;
  Serial.println("Rele: ACTIVO (foco encendido)");
}

void apagarRele() {
  pinMode(RelePin, INPUT);      // foco apagado
  releActivo = false;
  Serial.println("Rele: INACTIVO (foco apagado)");
}

//  API REST
bool respuestaCorrecta(int httpResponseCode, String respuesta) {
  if (httpResponseCode < 200 || httpResponseCode >= 300) return false;
  return respuesta.indexOf("\"status\":true") >= 0;
}

// Función genérica de POST (
bool enviarPost(String url, String jsonData) {
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("Sin Wi-Fi, no se envio.");
    return false;
  }

  Serial.println("POST " + url);
  Serial.println("Body: " + jsonData);

  httpClient.begin(wClient, url);
  httpClient.addHeader("X-SensoGrid-Token", IOT_TOKEN);
  httpClient.addHeader("Content-Type", "application/json");
  int httpResponseCode = httpClient.POST(jsonData);
  String respuesta = httpClient.getString();
  httpClient.end();

  Serial.print("Response Code: ");
  Serial.println(httpResponseCode);
  Serial.println(respuesta);

  return respuestaCorrecta(httpResponseCode, respuesta);
}

// Body: {"valor":X,"id_sensor":N}
bool postMedicion(int idSensor, int valor) {
  String json = "{\"valor\":" + String(valor) + ",\"id_sensor\":" + String(idSensor) + "}";
  bool ok = enviarPost(URL_POST_MEDICION, json);
  Serial.println(ok ? "Medicion guardada." : "ERROR al guardar la medicion.");
  return ok;
}

// Body: {"causa":"...","estado_resultante":"...","id_actuador":N}
bool postEvento(int idActuador, String causa, String estado) {
  String json = "{\"causa\":\"" + causa + "\",\"estado_resultante\":\"" + estado +
                "\",\"id_actuador\":" + String(idActuador) + "}";
  bool ok = enviarPost(URL_POST_EVENTO, json);
  Serial.println(ok ? "Evento guardado." : "ERROR al guardar el evento.");
  return ok;
}

// GET: consulta el estado que debe tener el relé desde la API
void logGETestado() {
  if (WiFi.status() != WL_CONNECTED) return;

  String data = URL_GET_ESTADO + String(ID_ACTUADOR_REL);
  Serial.println("GET " + data);

  httpClient.begin(wClient, data);
  httpClient.addHeader("X-SensoGrid-Token", IOT_TOKEN);
  int httpResponseCode = httpClient.GET();

  if (httpResponseCode > 0) {
    String respuesta = httpClient.getString();
    Serial.print("Response Code: ");
    Serial.println(httpResponseCode);
    Serial.println(respuesta);

    if (respuestaCorrecta(httpResponseCode, respuesta)) {
      int inicio = respuesta.indexOf("\"estado\":\"");
      if (inicio >= 0) {
        inicio += 10;
        int fin = respuesta.indexOf("\"", inicio);
        String estado = respuesta.substring(inicio, fin);

        if (estado == "ACTIVO" && !releActivo) {
          Serial.println("Comando de la API: encender rele");
          encenderRele();
        } else if (estado == "INACTIVO" && releActivo) {
          Serial.println("Comando de la API: apagar rele");
          apagarRele();
        }
      }
    }
  } else {
    Serial.print("Error en GET: ");
    Serial.println(httpClient.errorToString(httpResponseCode));
  }
  httpClient.end();
}