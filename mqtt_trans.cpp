#include "HardwareSerial.h"
#include <stdint.h>
#include <AsyncMQTT_ESP32.h>

#include "mqtt_trans.h"

/*
  ! https://github.com/me-no-dev/ESPAsyncWebServer/issues/1455
  ! This issue is commonly reported with ESP32 platform version 3.1.0.
  ! Downgrading to version 3.0.7 has resolved the problem for many users.
*/

/*
  broker.emqx.io: EMQ的公共 MQTT 服务器, not ok. 应该是在max packet size上做了限制
  192.168.1.188： EMQX 开源版, ok
  192.168.1.105: 运行于本地主机上的NanoMQ, ok. 需要改为本机ip
*/
const char *mqtt_server = "192.168.3.133";
const int mqtt_port = 1883; // 非加密端口

const char *mqtt_topic = "audio/subscribe";

AsyncMqttClient mqtt_client;
TimerHandle_t mqtt_reconnect_timer;
TimerHandle_t wifi_reconnect_timer;

void connect_to_wifi()
{
  WiFi.begin(wifi_ssid, wifi_password);
  Serial.println("Connecting to Wi-Fi...");
}

void on_wifi_connect()
{
  Serial.println("Connected to Wi-Fi.");
  mqtt_client.connect();
}

void on_wifi_disconnect()
{
  Serial.println("Disconnected from Wi-Fi.");

  xTimerStop(mqtt_reconnect_timer, 0); // ensure we don't reconnect to MQTT while reconnecting to Wi-Fi
  xTimerStart(wifi_reconnect_timer, 0);
}

void connect_to_mqtt()
{
  Serial.println("Connecting to MQTT...");
  mqtt_client.connect();
}

void on_mqtt_connect(bool sessionPresent)
{
  Serial.println("Connected to MQTT.");

  // TODO: qos = 0
  mqtt_client.subscribe(mqtt_topic, 0);
}

void on_mqtt_disconnect(AsyncMqttClientDisconnectReason reason)
{
  Serial.println("Disconnected from MQTT.");
  if (WiFi.isConnected())
  {
    xTimerStart(mqtt_reconnect_timer, 0);
  }
}

void on_mqtt_message(char *topic, char *payload, AsyncMqttClientMessageProperties properties, size_t len, size_t index, size_t total)
{
  if (0 == b_speak_out)
    return;

  b_recv_over = 1;

  if (len == 0 || len % sizeof(int16_t) != 0)
    return;

  if (strcmp(topic, mqtt_topic) == 0)
  {
    int buffer_size = len / sizeof(int16_t);

    // 使用 std::vector 动态分配内存
    std::vector<int16_t> i2s_buffer_16(buffer_size);
    std::vector<int16_t> output_buffer(buffer_size * 2);

    // 将 payload 内容拷贝到 i2s_buffer_16 中
    memcpy(i2s_buffer_16.data(), payload, len);
    /*
    // 输出处理结果
    for (size_t i = 0; i < i2s_buffer_16.size(); ++i) {
        printf("%04X ", static_cast<int16_t>(i2s_buffer_16[i]));
    }
    Serial.println("\n");
    */
    for (int i = 0; i < buffer_size; i++)
    {
      output_buffer[2 * i] = i2s_buffer_16[i];     // 左通道
      output_buffer[2 * i + 1] = i2s_buffer_16[i]; // 右通道
    }

    local_i2s_write(output_buffer.data(), buffer_size);
  }
}

// udp初始化
void init_mqtt()
{
  String clientId = "esp32-";
  clientId += String(random(0xffff), HEX);

  mqtt_reconnect_timer = xTimerCreate("mqtt_timer", pdMS_TO_TICKS(2000), pdFALSE, (void *)0, reinterpret_cast<TimerCallbackFunction_t>(connect_to_mqtt));
  wifi_reconnect_timer = xTimerCreate("wifi_timer", pdMS_TO_TICKS(2000), pdFALSE, (void *)0, reinterpret_cast<TimerCallbackFunction_t>(connect_to_wifi));

  WiFi.onEvent([](WiFiEvent_t event)
               {
#if USING_CORE_ESP32_CORE_V200_PLUS
                 if (event == ARDUINO_EVENT_WIFI_STA_GOT_IP)
                 {
                   on_wifi_connect();
                 }
                 else if (event == ARDUINO_EVENT_WIFI_STA_DISCONNECTED)
                 {
                   on_wifi_disconnect();
                 }
#else
                 if (event == SYSTEM_EVENT_STA_GOT_IP)
                 {
                   on_wifi_connect();
                 }
                 else if (event == SYSTEM_EVENT_STA_DISCONNECTED)
                 {
                   on_wifi_disconnect();
                 }
#endif
               });

  mqtt_client.onConnect(on_mqtt_connect);
  mqtt_client.onDisconnect(on_mqtt_disconnect);
  mqtt_client.onMessage(on_mqtt_message);

  mqtt_client.setServer(mqtt_server, mqtt_port);

  connect_to_wifi();
}

void send_mqtt_data(int16_t *data, uint16_t len)
{
  /*
  for (size_t i = 0; i < len; ++i) {
      Serial.printf("%04X ", static_cast<int16_t>(data[i]));
  }
  Serial.println("\n");
  */
  if (mqtt_client.connected())
  {
    mqtt_client.publish(mqtt_topic, 0, false, (const char *)data, len * sizeof(int16_t));
  }
}