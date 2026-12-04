#ifndef CONFIG_H
#define CONFIG_H

#include <stdint.h>

// ============================================================================
// Configuracoes centralizadas de rede e MQTT
// ============================================================================

// Endereco IP da VM Ubuntu Server com Mosquitto (provisorio - confirmar antes
// do teste)
static const char *const MQTT_BROKER_IP = "10.129.226.20";
static const uint16_t MQTT_BROKER_PORT = 1883;

// Identificacao do dispositivo e topicos de publicacao
static const char *const DEVICE_ID = "rfid-01";
static const char *const MQTT_CLIENT_ID = "esp32-rfid-01";
static const char *const MQTT_TOPIC = "producao/dispositivos/rfid-01/eventos";
static const char *const MQTT_TOPIC_RFID = "senai/adriel/rfid";

// Monitor serial
static const unsigned long SERIAL_BAUD_RATE = 115200UL;

// Intervalos nao bloqueantes controlados por millis()
static const unsigned long WIFI_RETRY_INTERVAL_MS = 10000UL;
static const unsigned long MQTT_RETRY_INTERVAL_MS = 5000UL;
static const unsigned long MQTT_PING_INTERVAL_MS = 5000UL;

// Timeouts de socket e keepalive do PubSubClient (em segundos)
static const uint16_t MQTT_KEEPALIVE_SEC = 15U;
static const uint16_t MQTT_SOCKET_TIMEOUT_SEC = 5U;

// ============================================================================
// Configuracoes do leitor RFID RC522 (SPI)
// ============================================================================
#define SCK_PIN 18
#define MISO_PIN 19
#define MOSI_PIN 23
#define SS_PIN 5
#define RST_PIN 22

// Controle nao bloqueante de leitura, ausencia do cartao e fila offline
static const unsigned long RFID_POLL_INTERVAL_MS = 50UL;
static const unsigned long RFID_CARD_ABSENCE_MS = 800UL;
static const unsigned int RFID_QUEUE_CAPACITY = 16U;
static const unsigned int RFID_UID_MAX_LEN = 32U;

#endif // CONFIG_H
