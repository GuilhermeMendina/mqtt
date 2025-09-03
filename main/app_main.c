#include <stdio.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/event_groups.h"
#include "esp_system.h"
#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_log.h"
#include "nvs_flash.h"
#include "esp_mac.h"
#include "mqtt_client.h"
#include "esp_tls.h"
#include "esp_crt_bundle.h"

static const char *TAG = "ESP32_MQTT_TLS";

/* Configurações WiFi */
#define WIFI_SSID "labchavi"
#define WIFI_PASS "labchavi"

/* Configurações MQTT TLS */
#define BROKER_URL "mqtts://mqtt.chavi.com.br:8883"
#define CLIENT_ID_PREFIX "ESP32_"
#define TOPIC "esp32/test"
#define MQTT_ARGUMENTS_LEN 10 // Defina o tamanho máximo da matriz de argumentos

// Event Group único para gerenciar as conexões
static EventGroupHandle_t app_event_group;
const int WIFI_CONNECTED_BIT = BIT0;
const int MQTT_CONNECTED_BIT = BIT1;

static esp_mqtt_client_handle_t client;
static char mac_str[18]; // Variável global para o MAC address

// Matriz de argumentos (convertida para C)
static char* mqtt_arguments[MQTT_ARGUMENTS_LEN];

// Certificado CA personalizado
static const char* ca_cert = \
"-----BEGIN CERTIFICATE-----\n" \
"MIIEkjCCA3qgAwIBAgIQCgFBQgAAAVOFc2oLheynCDANBgkqhkiG9w0BAQsFADA/\n" \
"MSQwIgYDVQQKExtEaWdpdGFsIFNpZ25hdHVyZSBUcnVzdCBDby4xFzAVBgNVBAMT\n" \
"DkRTVCBSb290IENBIFgzMB4XDTE2MDMxNzE2NDA0NloXDTIxMDMxNzE2NDA0Nlow\n" \
"SjELMAkGA1UEBhMCVVMxFjAUBgNVBAoTDUxldCdzIEVuY3J5cHQxIzAhBgNVBAMT\n" \
"GkxldCdzIEVuY3J5cHQgQXV0aG9yaXR5IFgzMIIBIjANBgkqhkiG9w0BAQEFAAOC\n" \
"AQ8AMIIBCgKCAQEAnNMM8FrlLke3cl03g7NoYzDq1zUmGSXhvb418XCSL7e4S0EF\n" \
"q6meNQhY7LEqxGiHC6PjdeTm86dicbp5gWAf15Gan/PQeGdxyGkOlZHP/uaZ6WA8\n" \
"SMx+yk13EiSdRxta67nsHjcAHJyse6cF6s5K671B5TaYucv9bTyWaN8jKkKQDIZ0\n" \
"Z8h/pZq4UmEUEz9l6YKHy9v6Dlb2honzhT+Xhq+w3Brvaw2VFn3EK6BlspkENnWA\n" \
"a6xK8xuQSXgvopZPKiAlKQTGdMDQMc2PMTiVFrqoM7hD8bEfwzB/onkxEz0tNvjj\n" \
"/PIzark5McWvxI0NHWQWM6r6hCm21AvA2H3DkwIDAQABo4IBfTCCAXkwEgYDVR0T\n" \
"AQH/BAgwBgEB/wIBADAOBgNVHQ8BAf8EBAMCAYYwfwYIKwYBBQUHAQEEczBxMDIG\n" \
"CCsGAQUFBzABhiZodHRwOi8vaXNyZy50cnVzdGlkLm9jc3AuaWRlbnRydXN0LmNv\n" \
"bTA7BggrBgEFBQcwAoYvaHR0cDovL2FwcHMuaWRlbnRydXN0LmNvbS9yb290cy9k\n" \
"c3Ryb290Y2F4My5wN2MwHwYDVR0jBBgwFoAUxKexpHsscfrb4UuQdf/EFWCFiRAw\n" \
"VAYDVR0gBE0wSzAIBgZngQwBAgEwPwYLKwYBBAGC3xMBAQEwMDAuBggrBgEFBQcC\n" \
"ARYiaHR0cDovL2Nwcy5yb290LXgxLmxldHNlbmNyeXB0Lm9yZzA8BgNVHR8ENTAz\n" \
"MDGgL6AthitodHRwOi8vY3JsLmlkZW50cnVzdC5jb20vRFNUUk9PVENBWDNDUkwu\n" \
"Y3JsMB0GA1UdDgQWBBSoSmpjBH3duubRObemRWXv86jsoTANBgkqhkiG9w0BAQsF\n" \
"AAOCAQEA3TPXEfNjWDjdGBX7CVW+dla5cEilaUcne8IkCJLxWh9KEik3JHRRHGJo\n" \
"uM2VcGfl96S8TihRzZvoroed6ti6WqEBmtzw3Wodatg+VyOeph4EYpr/1wXKtx8/\n" \
"wApIvJSwtmVi4MFU5aMqrSDE6ea73Mj2tcMyo5jMd6jmeWUHK8so/joWUoHOUgwu\n" \
"X4Po1QYz+3dszkDqMp4fklxBwXRsW10KXzPMTZ+sOPAveyxindmjkW8lGy+QsRlG\n" \
"PfZ+G6Z6h7mjem0Y+iWlkYcV4PIWL1iwBi8saCbGS5jN2p8M+X+Q7UNKEkROb3N6\n" \
"KOqkqm57TH2H3eDJAkSnh6/DNFu0Qg==\n" \
"-----END CERTIFICATE-----\n";

/* Obtém MAC address da ESP32 */
static void get_mac_address(void) {
    uint8_t mac[6];
    esp_read_mac(mac, ESP_MAC_WIFI_STA);
    sprintf(mac_str, "%02X:%02X:%02X:%02X:%02X:%02X", 
            mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]); // Corrigido: mac[2] estava duplicado
}

/* Event handler para WiFi */
static void wifi_event_handler(void* arg, esp_event_base_t event_base,
                              int32_t event_id, void* event_data) {
    if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_START) {
        esp_wifi_connect();
    } else if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_DISCONNECTED) {
        xEventGroupClearBits(app_event_group, WIFI_CONNECTED_BIT);
        esp_wifi_connect();
        ESP_LOGI(TAG, "Tentando reconectar ao WiFi...");
    } else if (event_base == IP_EVENT && event_id == IP_EVENT_STA_GOT_IP) {
        ip_event_got_ip_t* event = (ip_event_got_ip_t*) event_data;
        ESP_LOGI(TAG, "Conectado com IP: " IPSTR, IP2STR(&event->ip_info.ip));
        xEventGroupSetBits(app_event_group, WIFI_CONNECTED_BIT);
    }
}

/* Inicializa WiFi */
static void wifi_init_sta(void) {
    app_event_group = xEventGroupCreate();

    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    esp_netif_create_default_wifi_sta();

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));

    esp_event_handler_instance_t instance_any_id;
    esp_event_handler_instance_t instance_got_ip;
    ESP_ERROR_CHECK(esp_event_handler_instance_register(WIFI_EVENT,
                                                        ESP_EVENT_ANY_ID,
                                                        &wifi_event_handler,
                                                        NULL,
                                                        &instance_any_id));
    ESP_ERROR_CHECK(esp_event_handler_instance_register(IP_EVENT,
                                                        IP_EVENT_STA_GOT_IP,
                                                        &wifi_event_handler,
                                                        NULL,
                                                        &instance_got_ip));

    wifi_config_t wifi_config = {
        .sta = {
            .ssid = WIFI_SSID,
            .password = WIFI_PASS,
            .threshold.authmode = WIFI_AUTH_WPA2_PSK,
        },
    };

    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &wifi_config));
    ESP_ERROR_CHECK(esp_wifi_start());

    ESP_LOGI(TAG, "WiFi inicializado. Conectando...");
}

/* Event handler para MQTT */
static void mqtt_event_handler(void *handler_args, esp_event_base_t base, 
                              int32_t event_id, void *event_data) {
    esp_mqtt_event_handle_t event = event_data;
    
    switch ((esp_mqtt_event_id_t)event_id) {
        case MQTT_EVENT_CONNECTED:
            ESP_LOGI(TAG, "MQTT conectado com sucesso!");
            xEventGroupSetBits(app_event_group, MQTT_CONNECTED_BIT);
            
            // Se inscreve no tópico
            esp_mqtt_client_subscribe(client, TOPIC, 0);
            ESP_LOGI(TAG, "Inscrito no tópico: %s", TOPIC);
            break;
            
        case MQTT_EVENT_DISCONNECTED:
            ESP_LOGI(TAG, "MQTT desconectado");
            xEventGroupClearBits(app_event_group, MQTT_CONNECTED_BIT);
            break;
            
        case MQTT_EVENT_SUBSCRIBED:
            ESP_LOGI(TAG, "Inscrito no tópico com ID: %d", event->msg_id);
            break;
            
        case MQTT_EVENT_DATA:
            ESP_LOGI(TAG, "Mensagem recebida:");
            ESP_LOGI(TAG, "Tópico: %.*s", event->topic_len, event->topic);
            ESP_LOGI(TAG, "Dados: %.*s", event->data_len, event->data);
            
            // Processar argumentos se necessário
            // process_mqtt_arguments(event->data, event->data_len);
            break;
            
        case MQTT_EVENT_ERROR:
            ESP_LOGI(TAG, "Erro MQTT: %d", event->error_handle->error_type);
            if (event->error_handle->error_type == MQTT_ERROR_TYPE_TCP_TRANSPORT) {
                ESP_LOGI(TAG, "Erro de transporte: %s", 
                        esp_err_to_name(event->error_handle->esp_transport_sock_errno));
            }
            break;
            
        case MQTT_EVENT_BEFORE_CONNECT:
            ESP_LOGI(TAG, "Iniciando conexão MQTT...");
            break;
            
        default:
            break;
    }
}

/* Função para inicializar a matriz de argumentos */
static void init_mqtt_arguments(void) {
    for (int i = 0; i < MQTT_ARGUMENTS_LEN; i++) {
        mqtt_arguments[i] = NULL;
    }
    
    // Exemplo de como preencher alguns argumentos
    mqtt_arguments[0] = "arg1=value1";
    mqtt_arguments[1] = "arg2=value2";
    // Adicione mais argumentos conforme necessário
}

/* Função para processar argumentos recebidos via MQTT */
static void process_mqtt_arguments(const char* data, int data_len) {
    char message[256];
    strncpy(message, data, data_len);
    message[data_len] = '\0';
    
    ESP_LOGI(TAG, "Processando argumentos: %s", message);
    
    // Aqui você pode implementar a lógica para processar os argumentos
    // e atualizar a matriz mqtt_arguments conforme necessário
}

/* Inicializa cliente MQTT com TLS e certificado personalizado */
static void mqtt_app_start(void) {
    char client_id[30];
    get_mac_address();
    snprintf(client_id, sizeof(client_id), "%s%s", CLIENT_ID_PREFIX, mac_str);

    esp_mqtt_client_config_t mqtt_cfg = {
        .broker.address.uri = BROKER_URL,
        .credentials.client_id = client_id,
        .network.disable_auto_reconnect = false,
        .session.keepalive = 60,
        .network.timeout_ms = 10000,
        .network.reconnect_timeout_ms = 5000,
    };

    // Configurações específicas para TLS com certificado personalizado
    mqtt_cfg.broker.verification.certificate = ca_cert;
    mqtt_cfg.broker.verification.use_global_ca_store = false; // Usa certificado personalizado
    mqtt_cfg.broker.verification.skip_cert_common_name_check = false;

    ESP_LOGI(TAG, "Client ID: %s", client_id);
    ESP_LOGI(TAG, "Conectando ao broker: %s", BROKER_URL);
    ESP_LOGI(TAG, "Usando certificado CA personalizado");

    client = esp_mqtt_client_init(&mqtt_cfg);
    esp_mqtt_client_register_event(client, ESP_EVENT_ANY_ID, mqtt_event_handler, NULL);
    esp_mqtt_client_start(client);
}

/* Tarefa para publicar mensagens periodicamente */
static void mqtt_publish_task(void *pvParameters) {
    int msg_count = 0;
    char message[200];
    
    // Aguarda conexão WiFi e MQTT
    EventBits_t bits = xEventGroupWaitBits(app_event_group,
                                         WIFI_CONNECTED_BIT | MQTT_CONNECTED_BIT,
                                         pdFALSE, pdTRUE, portMAX_DELAY);
    
    if ((bits & (WIFI_CONNECTED_BIT | MQTT_CONNECTED_BIT)) == 
        (WIFI_CONNECTED_BIT | MQTT_CONNECTED_BIT)) {
        
        ESP_LOGI(TAG, "Ambas as conexões estabelecidas. Iniciando publicação...");
    }

    while (1) {
        bits = xEventGroupGetBits(app_event_group);
        
        if ((bits & (WIFI_CONNECTED_BIT | MQTT_CONNECTED_BIT)) == 
            (WIFI_CONNECTED_BIT | MQTT_CONNECTED_BIT)) {
            
            // Inclui argumentos na mensagem
            snprintf(message, sizeof(message), 
                    "{\"device\":\"esp32\",\"mac\":\"%s\",\"count\":%d,\"args\":[",
                    mac_str, msg_count++);
            
            // Adiciona argumentos à mensagem JSON
            int arg_len = strlen(message);
            for (int i = 0; i < MQTT_ARGUMENTS_LEN; i++) {
                if (mqtt_arguments[i] != NULL) {
                    int remaining = sizeof(message) - arg_len;
                    if (remaining > 10) { // Espaço mínimo para adicionar mais um argumento
                        if (i > 0) {
                            strncat(message, ",", remaining);
                            arg_len++;
                        }
                        strncat(message, "\"", remaining);
                        strncat(message, mqtt_arguments[i], remaining);
                        strncat(message, "\"", remaining);
                        arg_len += strlen(mqtt_arguments[i]) + 2;
                    }
                }
            }
            
            strncat(message, "]}", sizeof(message) - strlen(message) - 1);
            
            int msg_id = esp_mqtt_client_publish(client, TOPIC, message, 0, 1, 0);
            if (msg_id > 0) {
                ESP_LOGI(TAG, "Publicado: %s (ID: %d)", message, msg_id);
            } else {
                ESP_LOGE(TAG, "Falha ao publicar mensagem");
            }
        } else {
            ESP_LOGW(TAG, "Aguardando conexões... WiFi: %d, MQTT: %d", 
                    (bits & WIFI_CONNECTED_BIT) != 0, 
                    (bits & MQTT_CONNECTED_BIT) != 0);
        }
        
        vTaskDelay(10000 / portTICK_PERIOD_MS); // Publica a cada 10 segundos
    }
}

void app_main(void) {
    // Inicializa NVS
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    ESP_ERROR_CHECK(ret);

    ESP_LOGI(TAG, "Iniciando aplicação MQTT TLS...");
    ESP_LOGI(TAG, "Broker: %s", BROKER_URL);

    // Inicializa a matriz de argumentos
    init_mqtt_arguments();

    // Inicializa WiFi
    wifi_init_sta();

    // Inicializa MQTT com certificado personalizado
    mqtt_app_start();

    // Cria tarefa para publicar mensagens
    xTaskCreate(&mqtt_publish_task, "mqtt_publish_task", 4096, NULL, 5, NULL);

    ESP_LOGI(TAG, "Aplicação iniciada. Aguardando conexões...");
}