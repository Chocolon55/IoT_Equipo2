// Fusión: LDR + LED rojo y Ultrasónico + LED RGB en un solo ESP8266
// Por Eduardo Salazar y Pablo Ribas

#include <ESP8266WiFi.h>
#include <ESP8266HTTPClient.h>

#define WIFI_SSID "Tec-IoT"
#define WIFI_PASSWORD "spotless.magnetic.bridge"
const char* IOT_TOKEN = "a9c277564a332cf24b45a0d81310f08dde38d2eb06763886";
const String API_BASE = "http://10.22.202.119:3080/iot/api/";
const unsigned long INTERVALO_MEDICIONES = 10000;
const int ID_LDR = 5;
const int ID_DISTANCIA = 6;
const int ID_LED_TAPA = 4;
const int ID_INDICADOR = 5;

bool enviar(const char* ruta, const String& datos) {
  if (WiFi.status() != WL_CONNECTED) return false;
  WiFiClient cliente;
  HTTPClient http;
  if (!http.begin(cliente, API_BASE + ruta)) {
    Serial.println("No se pudo iniciar la peticion HTTP.");
    return false;
  }
  http.setReuse(false);
  http.setTimeout(12000);
  http.addHeader("Content-Type", "application/json");
  http.addHeader("X-SensoGrid-Token", IOT_TOKEN);
  int codigo = http.POST(datos);
  Serial.print(ruta);
  Serial.print(" HTTP ");
  Serial.println(codigo);
  if (codigo < 0) Serial.println(http.errorToString(codigo));
  else if (codigo != 201) Serial.println(http.getString());
  http.end();
  return codigo == 201;
}

void medicion(int id, float valor) {
  enviar("insertMedicion", String("{\"id_sensor\":") + id + ",\"valor\":" + String(valor, 2) + "}");
}

bool evento(int id, const char* causa, const String& estado) {
  return enviar("insertEvento", String("{\"id_actuador\":") + id +
                ",\"causa\":\"" + causa + "\",\"estado_resultante\":\"" + estado + "\"}");
}

 // CONFIGURACION LDR, Eduardo Salazar

#define LDR A0
#define LED_LDR 2  // D4

const int limiteEncendido = 60;
const int limiteApagado = 40;

bool tapaAbierta = false;
bool primeraLectura = true;

// CONFIGURACION ULTRASONICO, Pablo Ribas

#define Trig 4     // D2
#define Echo 5     // D1

#define Lamp1 14   // D5 CERCA
#define Lamp2 12   // D6 MEDIO
#define Lamp3 13   // D7 LEJOS

void setup() {
  Serial.begin(115200);
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  Serial.print("Conectando a WiFi: ");
  Serial.println(WIFI_SSID);
  Serial.print("API: ");
  Serial.println(API_BASE);

  // LDR Eduardo Salazar
  pinMode(LED_LDR, OUTPUT);
  digitalWrite(LED_LDR, LOW);

  // Ultrasonico, Pablo Ribas
  pinMode(Trig, OUTPUT);
  pinMode(Echo, INPUT);
  digitalWrite(Trig, LOW);

  // LEDs del ultrasonico, Eduardo Salazar
  pinMode(Lamp1, OUTPUT);
  pinMode(Lamp2, OUTPUT);
  pinMode(Lamp3, OUTPUT);

  digitalWrite(Lamp1, LOW);
  digitalWrite(Lamp2, LOW);
  digitalWrite(Lamp3, LOW);

  delay(1000);

  Serial.println("Sistema SensoGrid iniciado");
}

void loop() {

  // LECTURA DEL LDR, Eduardo Salazar

  int luz = analogRead(LDR);

  if (primeraLectura == true) {
    if (luz >= 50) {
      tapaAbierta = true;
    } else {
      tapaAbierta = false;
    }

    primeraLectura = false;
  } else {

    if (luz >= limiteEncendido) {
      tapaAbierta = true;
    }

    if (luz <= limiteApagado) {
      tapaAbierta = false;
    }
  }

  // CONTROL DEL LED LDR, Eduardo Salazar

  if (tapaAbierta == true) {
    digitalWrite(LED_LDR, HIGH);
    Serial.println("Tapa abierta");
    Serial.println("LED LDR: ENCENDIDO");
  } else {
    digitalWrite(LED_LDR, LOW);
    Serial.println("Tapa cerrada");
    Serial.println("LED LDR: APAGADO");
  }

  Serial.print("Lectura LDR: ");
  Serial.println(luz);

  Serial.println("--------------------");

  // LECTURA DEL ULTRASONICO, Pablo Ribas

  digitalWrite(Trig, LOW);
  delayMicroseconds(2);

  digitalWrite(Trig, HIGH);
  delayMicroseconds(10);

  digitalWrite(Trig, LOW);

  long tiempo = pulseIn(Echo, HIGH, 30000);

  float distancia = tiempo * 0.0343 / 2;

  const char* estadoDistancia = nullptr;

  // VALIDAR DISTANCIA, Pablo Ribas

  if (tiempo == 0 || distancia < 2 || distancia > 400) {

    Serial.println("Error al leer ultrasonico");

  } else {

    Serial.print("Distancia: ");
    Serial.print(distancia);
    Serial.println(" cm");

    // CERCA
    if (distancia < 10) {
      digitalWrite(Lamp1, HIGH);
      digitalWrite(Lamp2, LOW);
      digitalWrite(Lamp3, LOW);

      estadoDistancia = "CERCA";
      Serial.println("Estado: CERCA");
    }

    // MEDIO
    else if (distancia < 30) {
      digitalWrite(Lamp1, LOW);
      digitalWrite(Lamp2, HIGH);
      digitalWrite(Lamp3, LOW);

      estadoDistancia = "MEDIO";
      Serial.println("Estado: MEDIO");
    }

    // LEJOS
    else {
      digitalWrite(Lamp1, LOW);
      digitalWrite(Lamp2, LOW);
      digitalWrite(Lamp3, HIGH);

      estadoDistancia = "LEJOS";
      Serial.println("Estado: LEJOS");
    }
  }

  Serial.println("--------------------");

  static bool primeraPublicacion = true;
  static unsigned long ultimaPublicacion = 0;
  static String tapaRegistrada;
  static String distanciaRegistrada;
  static int estadoWifiAnterior = -1;
  const wl_status_t estadoWifi = WiFi.status();
  if (estadoWifi != estadoWifiAnterior) {
    estadoWifiAnterior = estadoWifi;
    if (estadoWifi == WL_CONNECTED) {
      Serial.print("WiFi conectado. IP del NodeMCU: ");
      Serial.println(WiFi.localIP());
    } else {
      Serial.print("WiFi sin conexion. Estado: ");
      Serial.println(estadoWifi);
    }
  }

  if (estadoWifi == WL_CONNECTED) {
    const unsigned long ahora = millis();
    if (primeraPublicacion || ahora - ultimaPublicacion >= INTERVALO_MEDICIONES) {
      primeraPublicacion = false;
      ultimaPublicacion = ahora;
      medicion(ID_LDR, luz);
      if (estadoDistancia) medicion(ID_DISTANCIA, distancia);
    }
    const String estadoTapa = tapaAbierta ? "ENCENDIDO" : "APAGADO";
    if (tapaRegistrada != estadoTapa &&
        evento(ID_LED_TAPA, tapaAbierta ? "Tapa abierta" : "Tapa cerrada", estadoTapa)) {
      tapaRegistrada = estadoTapa;
    }
    if (estadoDistancia && distanciaRegistrada != estadoDistancia &&
        evento(ID_INDICADOR, "Distancia a la estanteria", estadoDistancia)) {
      distanciaRegistrada = estadoDistancia;
    }
  }

  delay(1000);
}
