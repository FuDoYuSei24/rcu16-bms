#include <Arduino.h>
#include "uart_battery.h"

#define SERIAL_TX 32
#define SERIAL_RX 35

void setup() {
    Serial.begin(115200);
    Serial1.begin(9600, SERIAL_8N1, SERIAL_RX, SERIAL_TX, false, 20000UL);
}

void loop() {
    static uint32_t last_read_ms = 0;
    uint8_t buffer[256];

    if (millis() - last_read_ms >= 1000) {
        battery_msg_read_status();
        last_read_ms = millis();
    }

    int recv_len = Serial1.available();
    if (recv_len > 0) {
        if (recv_len > (int)sizeof(buffer)) {
            recv_len = sizeof(buffer);
        }
        Serial1.readBytes(buffer, recv_len);
        battery_msg_receive((char *)buffer, recv_len);
    }
}
