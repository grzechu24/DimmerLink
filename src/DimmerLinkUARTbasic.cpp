#include <Arduino.h>
#define DIMMER_SERIAL Serial1

void setLevel(uint8_t level);
void checkConnection();

void setup() {
    Serial.begin(115200);
    DIMMER_SERIAL.begin(115200);
    checkConnection();
}
void loop() {
    setLevel(50);  // 50%
    delay(2000);
    setLevel(100); // 100%
    delay(2000);
}
void setLevel(uint8_t level) {
    uint8_t cmd[] = {0x02, 0x53, 0x00, level};
    DIMMER_SERIAL.write(cmd, 4);
    // Wait for response
    delay(10);
    if (DIMMER_SERIAL.available()) {
        uint8_t response = DIMMER_SERIAL.read();
        Serial.print(F("SET level response: "));
        Serial.println(response, HEX);
        // 0x00 = OK
    }
}
// Connection check — request mains frequency
void checkConnection() {
    uint8_t cmd[] = {0x02, 0x52};
    Serial1.write(cmd, 2);
    delay(50);
    if (Serial1.available() >= 2) {
        uint8_t status = Serial1.read();
        uint8_t freq = Serial1.read();
        if (status == 0x00) {
            Serial.print("OK! Mains frequency: ");
            Serial.print(freq);
            Serial.println(" Hz");
        }
    }
    else {
        Serial.println(F("ERROR: no response from module."));
    }
}