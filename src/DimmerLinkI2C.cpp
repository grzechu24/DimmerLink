/**
 * DimmerLink V2.0 diagnostic for Arduino Mega 2560.
 *
 * Scans legal I2C addresses, checks the documented DimmerLink registers,
 * and only changes the lamp level after the user enters T in Serial Monitor.
 *
 * I2C: Mega SDA=20, SCL=21. Use a bidirectional 5V/3.3V I2C level shifter.
 * DimmerLink logic supply and its I2C pull-ups are 3.3V, not 5V.
 */

#include <Arduino.h>
#include <Wire.h>

namespace {

const uint8_t FIRST_I2C_ADDRESS = 0x08;
const uint8_t LAST_I2C_ADDRESS = 0x77;

const uint8_t REG_STATUS = 0x00;
const uint8_t REG_ERROR = 0x02;
const uint8_t REG_VERSION = 0x03;
const uint8_t REG_LEVEL = 0x10;
const uint8_t REG_CURVE = 0x11;
const uint8_t REG_FREQUENCY = 0x20;
const uint8_t REG_I2C_ADDRESS = 0x30;

const uint8_t MAX_CANDIDATES = LAST_I2C_ADDRESS - FIRST_I2C_ADDRESS + 1;
uint8_t candidateAddresses[MAX_CANDIDATES];
uint8_t candidateCount = 0;
uint8_t selectedAddress = 0;
bool deviceSelected = false;

char commandBuffer[8];
uint8_t commandLength = 0;
bool commandOverflow = false;

struct DeviceInfo {
    uint8_t status;
    uint8_t error;
    uint8_t version;
    uint8_t level;
    uint8_t curve;
    uint8_t frequency;
    uint8_t address;
};

bool readRegister(uint8_t address, uint8_t reg, uint8_t &value) {
    Wire.beginTransmission(address);
    Wire.write(reg);
    if (Wire.endTransmission(false) != 0) {
        return false;
    }

    if (Wire.requestFrom(address, static_cast<uint8_t>(1)) != 1 ||
        !Wire.available()) {
        return false;
    }

    value = static_cast<uint8_t>(Wire.read());
    return true;
}

bool writeRegister(uint8_t address, uint8_t reg, uint8_t value) {
    Wire.beginTransmission(address);
    Wire.write(reg);
    Wire.write(value);
    return Wire.endTransmission() == 0;
}

bool isDimmerLink(uint8_t address, DeviceInfo &info) {
    if (!readRegister(address, REG_STATUS, info.status) ||
        !readRegister(address, REG_ERROR, info.error) ||
        !readRegister(address, REG_VERSION, info.version) ||
        !readRegister(address, REG_LEVEL, info.level) ||
        !readRegister(address, REG_CURVE, info.curve) ||
        !readRegister(address, REG_FREQUENCY, info.frequency) ||
        !readRegister(address, REG_I2C_ADDRESS, info.address)) {
        return false;
    }

    const bool validFrequency =
        info.frequency == 0 || info.frequency == 50 || info.frequency == 60;

    return info.address == address &&
           info.level <= 100 &&
           info.curve <= 2 &&
           validFrequency;
}

void printHexByte(uint8_t value) {
    if (value < 0x10) {
        Serial.print('0');
    }
    Serial.print(value, HEX);
}

void printDeviceInfo(const DeviceInfo &info) {
    Serial.print(F("  I2C address: 0x"));
    printHexByte(info.address);
    Serial.print(F(", status=0x"));
    printHexByte(info.status);
    Serial.print(F(", error=0x"));
    printHexByte(info.error);
    Serial.print(F(", firmware=0x"));
    printHexByte(info.version);
    Serial.print(F(", level="));
    Serial.print(info.level);
    Serial.print(F("%, curve="));
    Serial.print(info.curve);
    Serial.print(F(", AC="));
    if (info.frequency == 0) {
        Serial.println(F("no frequency detected (0 Hz)"));
    } else {
        Serial.print(info.frequency);
        Serial.println(F(" Hz"));
    }
}

bool probeAddress(uint8_t address) {
    Wire.beginTransmission(address);
    return Wire.endTransmission() == 0;
}

void scanBus() {
    candidateCount = 0;
    deviceSelected = false;
    Serial.println();
    Serial.println(F("Scanning I2C addresses 0x08-0x77..."));

    uint8_t ackCount = 0;
    for (uint8_t address = FIRST_I2C_ADDRESS;
         address <= LAST_I2C_ADDRESS;
         ++address) {
        if (!probeAddress(address)) {
            continue;
        }

        ++ackCount;
        Serial.print(F("  I2C ACK at address 0x"));
        printHexByte(address);
        Serial.println();

        DeviceInfo info;
        if (isDimmerLink(address, info)) {
            candidateAddresses[candidateCount++] = address;
            Serial.println(F("  DimmerLink register map match:"));
            printDeviceInfo(info);
        }
    }

    if (ackCount == 0) {
        Serial.println(F("No I2C devices responded."));
    } else if (candidateCount == 0) {
        Serial.println(F("I2C devices responded, but none matched the DimmerLink register map."));
    }

    if (candidateCount == 1) {
        selectedAddress = candidateAddresses[0];
        deviceSelected = true;
        Serial.println(F("DimmerLink detected. Enter T to run the output test."));
    } else if (candidateCount > 1) {
        Serial.println(F("Multiple devices matched this register map."));
        Serial.println(F("Disconnect other I2C devices and scan again (R)."));
    } else {
        Serial.println(F("If the module is in UART mode, enter U only after wiring UART."));
        Serial.println(F("Enter R to scan again."));
    }
}

bool setAndVerifyLevel(uint8_t level) {
    if (!writeRegister(selectedAddress, REG_LEVEL, level)) {
        Serial.println(F("ERROR: I2C level write failed."));
        return false;
    }

    delay(150);
    uint8_t actualLevel = 0;
    if (!readRegister(selectedAddress, REG_LEVEL, actualLevel)) {
        Serial.println(F("ERROR: could not read back the level."));
        return false;
    }

    Serial.print(F("  Requested "));
    Serial.print(level);
    Serial.print(F("%, read back "));
    Serial.print(actualLevel);
    Serial.println(F("%"));

    if (actualLevel != level) {
        Serial.println(F("ERROR: read-back level does not match the requested level."));
        return false;
    }
    return true;
}

void runOutputTest() {
    if (!deviceSelected) {
        Serial.println(F("Test blocked: exactly one confirmed DimmerLink was not detected."));
        return;
    }

    Serial.println();
    Serial.println(F("Output test: 0 -> 25 -> 50 -> 25 -> 0%. Maximum: 50%."));
    Serial.println(F("The level register is read back after each change."));

    const uint8_t levels[] = {0, 25, 50, 25, 0};
    const uint8_t levelCount = sizeof(levels) / sizeof(levels[0]);

    for (uint8_t i = 0; i < levelCount; ++i) {
        Serial.print(F("Setting "));
        Serial.print(levels[i]);
        Serial.println(F("%:"));

        if (!setAndVerifyLevel(levels[i])) {
            Serial.println(F("Attempting to set output to 0% after the error..."));
            if (writeRegister(selectedAddress, REG_LEVEL, 0)) {
                Serial.println(F("0% write sent."));
            } else {
                Serial.println(F("ERROR: failed to send the 0% write."));
            }
            return;
        }
        delay(1200);
    }

    Serial.println(F("Test completed; level left at 0%."));
}

void switchToI2C() {
    Serial.println();
    Serial.println(F("Sending UART command 02 5B (switch to I2C)..."));

    while (Serial1.available()) {
        Serial1.read();
    }

    const uint8_t command[] = {0x02, 0x5B};
    Serial1.write(command, sizeof(command));
    Serial1.flush();

    const unsigned long start = millis();
    while (millis() - start < 400 && !Serial1.available()) {
        delay(1);
    }

    if (Serial1.available()) {
        const uint8_t response = static_cast<uint8_t>(Serial1.read());
        if (response == 0x00) {
            Serial.println(F("Module acknowledged the command (00)."));
        } else {
            Serial.print(F("Module replied with 0x"));
            printHexByte(response);
            Serial.println(F("; this is not an OK acknowledgement."));
            return;
        }
    } else {
        Serial.println(F("No UART response; the resulting interface mode is uncertain."));
        Serial.println(F("Do not resend the command blindly."));
    }

    Serial.println(F("Power off the logic supply, disconnect UART, and connect the I2C bus."));
    Serial.println(F("On restart, the scan will check whether I2C mode was saved."));
}

void handleCommand(char command) {
    if (command == 'T' || command == 't') {
        runOutputTest();
    } else if (command == 'R' || command == 'r') {
        scanBus();
    } else if (command == 'U' || command == 'u') {
        Serial.println(F("WARNING: first wire UART: Mega TX1(18)->DimmerLink RX/SCL,"));
        Serial.println(F("Mega RX1(19)<-DimmerLink TX/SDA, common ground, and a level shifter."));
        Serial.println(F("Do not connect these signals to I2C pins 20/21 at the same time."));
        Serial.println(F("If UART is wired, enter U again to send the command."));
        static bool uartConfirmed = false;
        if (uartConfirmed) {
            switchToI2C();
            uartConfirmed = false;
        } else {
            uartConfirmed = true;
        }
    } else {
        Serial.println(F("Unknown command. Available: T=test, R=rescan, U=switch UART->I2C."));
    }
}

void readSerialCommands() {
    while (Serial.available()) {
        const char character = static_cast<char>(Serial.read());

        if (character == '\r' || character == '\n') {
            if (commandOverflow) {
                Serial.println(F("Command is too long."));
            } else if (commandLength == 1) {
                handleCommand(commandBuffer[0]);
            } else if (commandLength > 1) {
                Serial.println(F("Enter one letter: T, R, or U."));
            }
            commandLength = 0;
            commandOverflow = false;
        } else if (!commandOverflow) {
            if (commandLength < sizeof(commandBuffer) - 1) {
                commandBuffer[commandLength++] = character;
            } else {
                commandOverflow = true;
            }
        }
    }
}

}  // namespace

void setup() {
    Serial.begin(115200);
    Serial1.begin(115200);
    Wire.begin();
    Wire.setClock(100000);

    Serial.println();
    Serial.println(F("DimmerLink V2.0 diagnostic / Arduino Mega 2560"));
    Serial.println(F("Serial Monitor: 115200 baud."));
    Serial.println(F("Lamp test is manual; the output is not enabled at startup."));
    Serial.println(F("Commands: T=level test, R=rescan, U=switch UART to I2C."));

    scanBus();
}

void loop() {
    readSerialCommands();
}
