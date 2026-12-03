#include <Arduino.h>
#include <PubSubClient.h>
#include <WiFi.h>
#include <cstring>

#include "config.h"
#include "secrets.h"

#ifndef MQTT_USER
#define MQTT_USER ""
#endif

#ifndef MQTT_PASSWORD
#define MQTT_PASSWORD ""
#endif

namespace {

WiFiClient wifiClient;
PubSubClient mqttClient(wifiClient);

bool wifiEstavaConectado = false;
bool mqttEstavaConectado = false;

unsigned long ultimaTentativaWiFiMs = 0;
unsigned long ultimaTentativaMqttMs = 0;
unsigned long ultimoPingMqttMs = 0;

/**
 * @brief Verifica se uma string de credencial esta vazia ou com valor de exemplo.
 */
bool campoVazioOuExemplo(const char* valor, const char* exemplo) {
  return (valor == nullptr) || (std::strlen(valor) == 0) ||
         (exemplo != nullptr && std::strcmp(valor, exemplo) == 0);
}

/**
 * @brief Verifica se as credenciais Wi-Fi em secrets.h estao vazias ou com valores de exemplo.
 */
bool credenciaisWiFiPendentes() {
  return campoVazioOuExemplo(WIFI_SSID, "SEU_SSID_HOTSPOT") ||
         campoVazioOuExemplo(WIFI_PASSWORD, "SUA_SENHA_HOTSPOT");
}

/**
 * @brief Indica se a autenticacao MQTT deve ser usada com base em MQTT_USER.
 */
bool usarAutenticacaoMQTT() {
  return !campoVazioOuExemplo(MQTT_USER, "SEU_USUARIO_MQTT");
}

/**
 * @brief Traduz o codigo de erro de estado do PubSubClient para uma mensagem legivel.
 */
const char* descreverEstadoMQTT(int state) {
  switch (state) {
    case MQTT_CONNECTION_TIMEOUT:
      return "Timeout de conexao (MQTT_CONNECTION_TIMEOUT)";
    case MQTT_CONNECTION_LOST:
      return "Conexao perdida com o broker (MQTT_CONNECTION_LOST)";
    case MQTT_CONNECT_FAILED:
      return "Falha de rede/socket ao alcancar o broker (MQTT_CONNECT_FAILED)";
    case MQTT_DISCONNECTED:
      return "Cliente desconectado (MQTT_DISCONNECTED)";
    case MQTT_CONNECTED:
      return "Conectado (MQTT_CONNECTED)";
    case MQTT_CONNECT_BAD_PROTOCOL:
      return "Versao de protocolo rejeitada (MQTT_CONNECT_BAD_PROTOCOL)";
    case MQTT_CONNECT_BAD_CLIENT_ID:
      return "Client ID rejeitado (MQTT_CONNECT_BAD_CLIENT_ID)";
    case MQTT_CONNECT_UNAVAILABLE:
      return "Broker indisponivel no momento (MQTT_CONNECT_UNAVAILABLE)";
    case MQTT_CONNECT_BAD_CREDENTIALS:
      return "Usuario ou senha MQTT invalidos (MQTT_CONNECT_BAD_CREDENTIALS)";
    case MQTT_CONNECT_UNAUTHORIZED:
      return "Cliente nao autorizado pelo broker (MQTT_CONNECT_UNAUTHORIZED)";
    default:
      return "Estado desconhecido";
  }
}

/**
 * @brief Inicia a tentativa de conexao ao hotspot Wi-Fi sem imprimir credenciais.
 */
void iniciarWiFi() {
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  ultimaTentativaWiFiMs = millis();

  Serial.print("[WIFI] Conectando ao hotspot \"");
  Serial.print(WIFI_SSID);
  Serial.println("\"...");
}

/**
 * @brief Gerencia o estado da conexao Wi-Fi e realiza reconexao nao bloqueante.
 * @return true quando conectado ao Wi-Fi.
 */
bool gerenciarWiFi() {
  const bool conectado = (WiFi.status() == WL_CONNECTED);

  if (conectado) {
    if (!wifiEstavaConectado) {
      wifiEstavaConectado = true;
      Serial.println("[WIFI] Conectado!");
      Serial.print("[WIFI] Endereco IP: ");
      Serial.println(WiFi.localIP());
      Serial.print("[WIFI] RSSI: ");
      Serial.print(WiFi.RSSI());
      Serial.println(" dBm");
    }
    return true;
  }

  if (wifiEstavaConectado) {
    wifiEstavaConectado = false;
    mqttEstavaConectado = false;
    Serial.println("[WIFI] Conexao perdida com o hotspot. Tentando recuperar...");
  }

  const unsigned long agora = millis();
  if (agora - ultimaTentativaWiFiMs >= WIFI_RETRY_INTERVAL_MS) {
    ultimaTentativaWiFiMs = agora;
    Serial.println("[WIFI] Ainda sem conexao. Reiniciando tentativa no hotspot...");
    WiFi.disconnect(false, false);
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  }

  return false;
}

/**
 * @brief Configura parametros basicos do cliente PubSubClient.
 */
void configurarMQTT() {
  mqttClient.setServer(MQTT_BROKER_IP, MQTT_BROKER_PORT);
  mqttClient.setKeepAlive(MQTT_KEEPALIVE_SEC);
  mqttClient.setSocketTimeout(MQTT_SOCKET_TIMEOUT_SEC);
}

/**
 * @brief Publica uma mensagem de ping (QoS 0) no topico configurado para validar o broker.
 */
void publicarPingBroker() {
  char payload[128];
  const unsigned long uptimeMs = millis();

  const int tamanho = snprintf(
      payload,
      sizeof(payload),
      "{\"device_id\":\"%s\",\"event_type\":\"ping\",\"payload\":{\"uptime_ms\":%lu}}",
      DEVICE_ID,
      uptimeMs);

  if (tamanho <= 0 || static_cast<size_t>(tamanho) >= sizeof(payload)) {
    Serial.println("[MQTT] Erro: falha ao montar payload JSON de ping.");
    return;
  }

  Serial.println("[MQTT] Enviando ping para o broker...");
  const bool enviado = mqttClient.publish(MQTT_TOPIC, payload);

  if (enviado) {
    // PubSubClient publica com QoS 0: sucesso indica apenas despacho na rede local.
    Serial.print("[MQTT] Ping enviado (QoS 0) no topico: ");
    Serial.println(MQTT_TOPIC);
    Serial.print("[MQTT] Payload: ");
    Serial.println(payload);
  } else {
    Serial.print("[MQTT] Falha ao enviar ping. Estado do cliente: ");
    Serial.print(mqttClient.state());
    Serial.print(" - ");
    Serial.println(descreverEstadoMQTT(mqttClient.state()));
  }
}

/**
 * @brief Tenta conectar ao broker Mosquitto (com ou sem autenticacao) sem bloquear com delays longos.
 */
void tentarConectarMQTT() {
  const bool comAutenticacao = usarAutenticacaoMQTT();

  Serial.print("[MQTT] Conectando ao broker ");
  Serial.print(MQTT_BROKER_IP);
  Serial.print(":");
  Serial.print(MQTT_BROKER_PORT);
  Serial.print(" como ");
  Serial.print(MQTT_CLIENT_ID);
  Serial.println(comAutenticacao ? " (com autenticacao)..." : " (sem autenticacao)...");

  bool conectado = false;
  if (comAutenticacao) {
    const char* senhaMqtt =
        campoVazioOuExemplo(MQTT_PASSWORD, "SUA_SENHA_MQTT") ? nullptr : MQTT_PASSWORD;
    conectado = mqttClient.connect(MQTT_CLIENT_ID, MQTT_USER, senhaMqtt);
  } else {
    conectado = mqttClient.connect(MQTT_CLIENT_ID);
  }

  if (conectado) {
    mqttEstavaConectado = true;
    Serial.println(comAutenticacao ? "[MQTT] Conexao estabelecida e autenticada!"
                                   : "[MQTT] Conexao estabelecida (modo anonimo)!");
    ultimoPingMqttMs = millis();
    publicarPingBroker();
  } else {
    mqttEstavaConectado = false;
    const int estado = mqttClient.state();
    Serial.print("[MQTT] Falha na conexao. Codigo ");
    Serial.print(estado);
    Serial.print(" - ");
    Serial.println(descreverEstadoMQTT(estado));
  }
}

/**
 * @brief Mantem a sessao MQTT ativa e executa reconexao controlada por millis().
 * @return true quando conectado ao broker.
 */
bool gerenciarMQTT() {
  if (mqttClient.connected()) {
    mqttClient.loop();
    return true;
  }

  if (mqttEstavaConectado) {
    mqttEstavaConectado = false;
    Serial.print("[MQTT] Conexao perdida com o broker. Codigo ");
    Serial.print(mqttClient.state());
    Serial.print(" - ");
    Serial.println(descreverEstadoMQTT(mqttClient.state()));
  }

  const unsigned long agora = millis();
  if (agora - ultimaTentativaMqttMs >= MQTT_RETRY_INTERVAL_MS) {
    ultimaTentativaMqttMs = agora;
    tentarConectarMQTT();
  }

  return mqttClient.connected();
}

/**
 * @brief Envia pings periodicos ao broker enquanto a conexao MQTT estiver ativa.
 */
void gerenciarPingBroker() {
  const unsigned long agora = millis();
  if (agora - ultimoPingMqttMs >= MQTT_PING_INTERVAL_MS) {
    ultimoPingMqttMs = agora;
    publicarPingBroker();
  }
}

} // namespace

void setup() {
  Serial.begin(SERIAL_BAUD_RATE);
  delay(500);

  Serial.println();
  Serial.println("========================================");
  Serial.println("      ESP32 - TESTE WIFI & PING MQTT    ");
  Serial.println("========================================");
  Serial.print("[CFG] Broker alvo: ");
  Serial.print(MQTT_BROKER_IP);
  Serial.print(":");
  Serial.println(MQTT_BROKER_PORT);
  Serial.print("[CFG] Client ID: ");
  Serial.println(MQTT_CLIENT_ID);
  Serial.print("[CFG] Topico: ");
  Serial.println(MQTT_TOPIC);
  Serial.println();

  if (credenciaisWiFiPendentes()) {
    Serial.println("[AVISO] Preencha WIFI_SSID e WIFI_PASSWORD em include/secrets.h.");
  }

  if (!usarAutenticacaoMQTT()) {
    Serial.println("[CFG] Autenticacao MQTT: desabilitada (MQTT_USER vazio ou nao definido).");
  } else {
    Serial.println("[CFG] Autenticacao MQTT: habilitada.");
  }

  configurarMQTT();
  iniciarWiFi();

  // Permite primeira tentativa imediata de MQTT assim que o Wi-Fi conectar
  ultimaTentativaMqttMs = millis() - MQTT_RETRY_INTERVAL_MS;
}

void loop() {
  if (!gerenciarWiFi()) {
    return;
  }

  if (!gerenciarMQTT()) {
    return;
  }

  gerenciarPingBroker();
}
