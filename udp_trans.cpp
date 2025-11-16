#include <stdint.h>
#include <WiFi.h>
#include <AsyncUDP.h>

#include "udp_trans.h"

AsyncUDP recv_udp;  //声明UDP对象，服务端开启，监听
AsyncUDP send_udp;  //声明UDP对象，客户端开启，接收数据

AsyncUDP ack_udp;

uint16_t sequenceNumber = 0;
const uint16_t ACK_TIMEOUT = 2000; // milliseconds
bool ackReceived = false;

unsigned int data_port = 8192;  // Local UDP port to listen on
unsigned int ack_port = 8392;   // Local UDP port to ack

//udp初始化
void init_udp() {
    WiFi.disconnect(true);
    
    WiFi.mode(WIFI_STA);
    WiFi.begin(wifi_ssid, wifi_password);

    while (WiFi.status() != WL_CONNECTED) {
        delay(1000);
        Serial.println("Connecting to WiFi...");
    }

    Serial.println("Connected to WiFi");

    if ( recv_udp.listen(data_port) ) {
        Serial.print("UDP Listening on IP: ");
        Serial.println(WiFi.localIP());
        recv_udp.onPacket([](AsyncUDPPacket packet) {
            
            //Serial.print("Packet received: ");
            //Serial.write(packet.data(), packet.length());
            //Serial.println();
            
            uint8_t *data = packet.data();
            int data_len = packet.length();

            if(0 == b_speak_out)
                return;  
        
            b_recv_over = 1;

            int i = 0;
#if SEND_WITH_ACK
            uint16_t sequenceNumber = (data[0] << 8) | data[1];

            Serial.print("Packet received: ");
            Serial.println(sequenceNumber);

            // Send ACK
            uint8_t ackData[2];

            ackData[0] = (sequenceNumber >> 8) & 0xFF;
            ackData[1] = sequenceNumber & 0xFF;
            
            //send_udp.broadcastTo(ackData, sizeof(ackData), ack_port);
            AsyncUDPMessage message;
            
            message.write(ackData, sizeof(ackData)); // 发送字节数组
            send_udp.sendTo(message, packet.remoteIP(), ack_port);

            i = 2;  //data[0], data[1]两个字节组成sequenceNumber，所以从data[2]开始才是音频数据
#endif
            
#if USE_16BIT_DATA == 0
            //接收到8bit数据后转换为16bit，补充左右声道，写入到I2S
            for (; i<data_len; i++)
            {
                recive_16bit[i] = (data[i] - 128) << 5;

                output_16bit[i * 2 ] = recive_16bit[i] * MAX98357_VOLUME;
                output_16bit[i * 2 + 1] = recive_16bit[i] * MAX98357_VOLUME;
            }

            local_i2s_write(output_16bit, data_len);
#elif USE_16BIT_DATA == 1
            //接收到的数据即为16bit
            for (; i<data_len/sizeof(int16_t); i++)
            {
                /*
                  提供两种将8bit转换成16bit的方法：
                  1: *((int16_t *) &data[i])
                  2:  (int16_t) (data[i*2+1] << 8 | data[i*2])
                */
                recive_16bit[i] = *((int16_t *) &data[i*2]);

                output_16bit[i * 2 ] = recive_16bit[i] * MAX98357_VOLUME;
                output_16bit[i * 2 + 1] = recive_16bit[i] * MAX98357_VOLUME;
            }

            local_i2s_write(output_16bit, data_len/sizeof(int16_t));
#endif
            
        });

    } 
    else {
        Serial.println("Failed to listen on UDP");
    }

#if SEND_WITH_ACK
    if (ack_udp.listen(ack_port)) {
        ack_udp.onPacket([](AsyncUDPPacket packet) {
            if (packet.length() >= 2) {
                uint16_t ackNumber = (packet.data()[0] << 8) | packet.data()[1];
                if (ackNumber == sequenceNumber) {
                    ackReceived = true;
                    Serial.printf("ACK %d received\n", ackNumber);
                }
            }
        });
      }
#endif
    if (send_udp.connect(IPAddress(255, 255, 255, 255), data_port)) 
        Serial.println("UDP connected for broadcasting");
    else
        Serial.println("Failed to connect for broadcasting");
}

#if SEND_WITH_ACK
void send_udp_data(uint8_t *data, uint16_t len) {
    uint8_t send_data[len + 2];

    send_data[0] = (sequenceNumber >> 8) & 0xFF; // High byte of sequence number
    send_data[1] = sequenceNumber & 0xFF;        // Low byte of sequence number

    Serial.print("Packet send: ");
    Serial.println(sequenceNumber);
    
    memcpy(send_data + 2, data, len);

    ackReceived = false;

    int retry_times = 0;

    while (retry_times++ < SEND_RETRY_TIMES)
    {
        send_udp.broadcastTo(send_data, len + 2, data_port);

        uint32_t startTime = millis();
        while (!ackReceived && (millis() - startTime < ACK_TIMEOUT))
            delay(10); // Wait for ACK
        
        if (ackReceived) {
            sequenceNumber++;
            break;
        } else {
            delay(10);
        }
    }
}
#else
void send_udp_data(uint8_t *data, uint16_t len) {
    send_udp.broadcastTo(data, len, data_port);
}
#endif