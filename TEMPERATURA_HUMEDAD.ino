// Sensor de humedad y temperatura + Ventilador
// Por Patricio Savloff
const char* IOT_TOKEN = "a9c277564a332cf24b45a0d81310f08dde38d2eb06763886";
#include <DHT.h>
#include <ESP8266WiFi.h>
#include <ESP8266HTTPClient.h>


// Sensor DHT11
#define DHTPIN 4       // D2 del NodeMCU
#define DHTTYPE DHT11

DHT dht(DHTPIN, DHTTYPE);

// Relevador conectado a D1
#define RELEPIN 5      // GPIO5

// Relevador activo en LOW
#define RELE_ENCENDIDO LOW
#define RELE_APAGADO HIGH

// CONFIGURACION WI-FI Y API REST

const char* ssid = "Tec-IoT";
const char* password = "spotless.magnetic.bridge";

const char* apiMediciones =
  "http://10.22.202.119:3080/iot/api/insertMedicion";

const char* apiEventos =
  "http://10.22.202.119:3080/iot/api/insertEvento";

// IDs registrados en la base de datos
const int idTemperatura = 3;
const int idHumedad = 4;
const int idVentilador = 3;


// CONTROL DEL VENTILADOR

float tempEncendido = 24.0;
float tempApagado = 23.0;

bool ventiladorEncendido = false;

// Estado que la API confirmo haber registrado
bool estadoRegistrado = false;

// Indica si ya sincronizamos el estado inicial
bool estadoSincronizado = false;


// ENVIO DE MEDICIONES A POSTGRESQL

void enviarMedicion(int idSensor, float valor) {

  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("Error: Wi-Fi desconectado.");
    return;
  }

  WiFiClient client;
  HTTPClient http;

  if (!http.begin(client, apiMediciones)) {
    Serial.println("Error al iniciar HTTP.");
    return;
  }

  http.addHeader("Content-Type", "application/json");
  http.addHeader("X-SensoGrid-Token", IOT_TOKEN);
  http.setReuse(false);
  http.setTimeout(12000);

  String datos = "{\"id_sensor\":";
  datos += String(idSensor);
  datos += ",\"valor\":";
  datos += String(valor, 2);
  datos += "}";

  int codigoHTTP = http.POST(datos);

  if (codigoHTTP > 0) {
    Serial.print("Codigo HTTP: ");
    Serial.println(codigoHTTP);

    Serial.print("Respuesta API: ");
    Serial.println(http.getString());
  } else {
    Serial.print("Error de comunicacion: ");
    Serial.println(http.errorToString(codigoHTTP));
  }

  http.end();
}

// REGISTRAR EVENTO

bool enviarEvento(bool encendido, float temperatura) {

  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("No se puede registrar evento: sin Wi-Fi.");
    return false;
  }

  WiFiClient client;
  HTTPClient http;

  if (!http.begin(client, apiEventos)) {
    Serial.println("Error al iniciar HTTP del evento.");
    return false;
  }

  http.addHeader("Content-Type", "application/json");
  http.addHeader("X-SensoGrid-Token", IOT_TOKEN);
  http.setReuse(false);
  http.setTimeout(12000);

  // Determinar el estado a registrar
  String estado = encendido ? "ACTIVO" : "INACTIVO";

  // Describir la causa del cambio
  String causa = "Control automatico por temperatura: ";
  causa += String(temperatura, 2);
  causa += " C";

  // Construir JSON
  String datos = "{\"id_actuador\":";
  datos += String(idVentilador);
  datos += ",\"estado_resultante\":\"";
  datos += estado;
  datos += "\",\"causa\":\"";
  datos += causa;
  datos += "\"}";

  Serial.println("Registrando evento del ventilador...");

  int codigoHTTP = http.POST(datos);

  bool exito = (codigoHTTP == 200 || codigoHTTP == 201);

  if (codigoHTTP > 0) {
    Serial.print("Codigo HTTP evento: ");
    Serial.println(codigoHTTP);

    Serial.print("Respuesta evento: ");
    Serial.println(http.getString());
  } else {
    Serial.print("Error al enviar evento: ");
    Serial.println(http.errorToString(codigoHTTP));
  }

  http.end();

  return exito;
}

// CONFIGURACION INICIAL

void setup() {

  Serial.begin(9600);
  dht.begin();

  // Mantener el relevador apagado inicialmente
  digitalWrite(RELEPIN, RELE_APAGADO);
  pinMode(RELEPIN, OUTPUT);

  delay(2000);

  // Conectar a Wi-Fi
  WiFi.mode(WIFI_STA);
  WiFi.begin(ssid, password);

  Serial.print("Conectando a Wi-Fi");

  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }

  Serial.println();
  Serial.println("Wi-Fi conectado.");

  Serial.print("IP del NodeMCU: ");
  Serial.println(WiFi.localIP());

  Serial.println("Sistema SensoGrid iniciado.");
}

// CICLO PRINCIPAL

void loop() {

  // Leer DHT11
  float temperatura = dht.readTemperature();
  float humedad = dht.readHumidity();

  // Validar lecturas
  if (isnan(temperatura) || isnan(humedad)) {
    Serial.println("Error al leer el DHT11.");

    ventiladorEncendido = false;
    digitalWrite(RELEPIN, RELE_APAGADO);

    // Intentar registrar el estado seguro
    if (enviarEvento(false, 0.0)) {
      estadoRegistrado = false;
      estadoSincronizado = true;
    } else {
      estadoSincronizado = false;
    }

    delay(2000);
    return;
  }

  // CONTROL FISICO DEL VENTILADOR

  if (temperatura >= tempEncendido) {
    ventiladorEncendido = true;
  }
  else if (temperatura <= tempApagado) {
    ventiladorEncendido = false;
  }

  // Enviar orden al relevador
  digitalWrite(
    RELEPIN,
    ventiladorEncendido ? RELE_ENCENDIDO : RELE_APAGADO
  );

  // MOSTRAR LECTURAS

  Serial.println("---------------------------");

  Serial.print("Temperatura: ");
  Serial.print(temperatura);
  Serial.println(" C");

  Serial.print("Humedad: ");
  Serial.print(humedad);
  Serial.println(" %");

  Serial.print("Ventilador (orden enviada): ");
  Serial.println(
    ventiladorEncendido ? "ENCENDIDO" : "APAGADO"
  );

  // Publicar ambas lecturas cada 30 s
  const unsigned long INTERVALO_DHT_MS = 30000;
  static bool primerEnvio = true;
  static unsigned long ultimoEnvioDHT = 0;
  unsigned long ahora = millis();

  if (primerEnvio || ahora - ultimoEnvioDHT >= INTERVALO_DHT_MS) {
    primerEnvio = false;
    ultimoEnvioDHT = ahora;

    Serial.println("Enviando temperatura...");
    enviarMedicion(idTemperatura, temperatura);

    Serial.println("Enviando humedad...");
    enviarMedicion(idHumedad, humedad);
  }

  // REGISTRAR CAMBIOS DEL VENTILADOR

  // Enviar solamente si es la primera vez
  // o si el estado cambio desde el ultimo registro confirmado por la API.
  if (!estadoSincronizado ||
      ventiladorEncendido != estadoRegistrado) {

    if (enviarEvento(ventiladorEncendido, temperatura)) {

      estadoRegistrado = ventiladorEncendido;
      estadoSincronizado = true;

      Serial.println("Estado sincronizado con PostgreSQL.");

    } else {

      Serial.println("Evento pendiente de sincronizar.");
    }
  }

  delay(2000);
}