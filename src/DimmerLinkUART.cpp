/**
 * DimmerLink V2.0 UART diagnostic for Arduino Mega 2560.
 *
 * Uses Serial1 at 115200 baud. Startup only queries the module;
 * the lamp output test starts only when T is entered in Serial Monitor.
 *
 * Wiring: Mega TX1 (pin 18) -> module RX, Mega RX1 (pin 19) <- module TX.
 * Connect grounds. Check the module's UART voltage specification and use
 * a suitable level shifter; do not assume the module accepts 5V logic.
 */

#include <Arduino.h>

namespace {

const unsigned long SERIAL_BAUD = 115200;
const unsigned long MODULE_TIMEOUT_MS = 300;
const unsigned long COMMAND_GAP_MS = 200;

const uint8_t CMD_START = 0x02;
const uint8_t CMD_SET = 0x53;
const uint8_t CMD_GET = 0x47;
const uint8_t CMD_GET_CURVE = 0x51;
const uint8_t CMD_FREQUENCY = 0x52;

const uint8_t RESP_OK = 0x00;

char commandBuffer[8];
uint8_t commandLength = 0;
bool commandOverflow = false;
bool moduleResponded = false;

void clearModuleInput() {
    while (Serial1.available() > 0) {
        Serial1.read();
    }
}

bool readResponse(uint8_t *response, uint8_t responseLength) {
    const unsigned long start = millis();
    uint8_t received = 0;

    while (millis() - start < MODULE_TIMEOUT_MS && received < responseLength) {
        while (Serial1.available() > 0 && received < responseLength) {
            response[received++] = static_cast<uint8_t>(Serial1.read());
        }
    }

    if (received != responseLength) {
        clearModuleInput();
        return false;
    }

    return true;
}

bool sendCommand(const uint8_t *command, uint8_t commandLength,
                 uint8_t *response, uint8_t responseLength) {
    clearModuleInput();
    Serial1.write(command, commandLength);
    Serial1.flush();

    if (!readResponse(response, responseLength)) {
        return false;
    }

    delay(COMMAND_GAP_MS);
    return true;
}

void printError(uint8_t code);

bool getLevel(uint8_t &level) {
    const uint8_t command[] = {CMD_START, CMD_GET, 0x00};
    uint8_t response[2] = {0, 0};

    if (!sendCommand(command, sizeof(command), response, sizeof(response))) {
        Serial.println(F("ERROR: no complete response to GET level."));
        return false;
    }

    if (response[0] != RESP_OK) {
        Serial.print(F("GET level failed: "));
        printError(response[0]);
        return false;
    }

    if (response[1] > 100) {
        Serial.print(F("ERROR: module returned invalid level "));
        Serial.println(response[1]);
        return false;
    }

    level = response[1];
    return true;
}

bool setLevel(uint8_t level) {
    if (level > 100) {
        Serial.println(F("ERROR: level must be in the range 0-100."));
        return false;
    }

    const uint8_t command[] = {CMD_START, CMD_SET, 0x00, level};
    uint8_t response = 0;

    if (!sendCommand(command, sizeof(command), &response, 1)) {
        Serial.println(F("ERROR: no response to SET level."));
        return false;
    }

    if (response != RESP_OK) {
        Serial.print(F("SET level failed: "));
        printError(response);
        return false;
    }

    return true;
}

void printError(uint8_t code) {
    Serial.print(F("error 0x"));
    if (code < 0x10) {
        Serial.print('0');
    }
    Serial.print(code, HEX);
    Serial.print(F(" - "));

    switch (code) {
        case 0xF9:
            Serial.println(F("invalid command format or unknown command"));
            break;
        case 0xFC:
            Serial.println(F("EEPROM write error / device not ready"));
            break;
        case 0xFD:
            Serial.println(F("invalid dimmer index"));
            break;
        case 0xFE:
            Serial.println(F("invalid parameter"));
            break;
        default:
            Serial.println(F("unknown response code"));
            break;
    }
}

bool queryFrequency() {
    const uint8_t command[] = {CMD_START, CMD_FREQUENCY};
    uint8_t response[2] = {0, 0};

    if (!sendCommand(command, sizeof(command), response, sizeof(response))) {
        Serial.println(F("Frequency query: no complete UART response."));
        return false;
    }

    if (response[0] != RESP_OK) {
        Serial.print(F("Frequency query failed: "));
        printError(response[0]);
        return false;
    }

    Serial.print(F("Frequency response: "));
    if (response[1] == 50 || response[1] == 60) {
        Serial.print(response[1]);
        Serial.println(F(" Hz"));
    } else {
        Serial.print(response[1]);
        Serial.println(F(" Hz (no valid mains frequency reported)"));
    }
    return true;
}

bool queryCurve() {
    const uint8_t command[] = {CMD_START, CMD_GET_CURVE, 0x00};
    uint8_t response[2] = {0, 0};

    if (!sendCommand(command, sizeof(command), response, sizeof(response))) {
        Serial.println(F("Curve query: no complete UART response."));
        return false;
    }

    if (response[0] != RESP_OK) {
        Serial.print(F("Curve query failed: "));
        printError(response[0]);
        return false;
    }

    Serial.print(F("Dimming curve: "));
    switch (response[1]) {
        case 0:
            Serial.println(F("LINEAR (0)"));
            break;
        case 1:
            Serial.println(F("RMS (1)"));
            break;
        case 2:
            Serial.println(F("LOG (2)"));
            break;
        default:
            Serial.print(F("unknown value "));
            Serial.println(response[1]);
            return false;
    }
    return true;
}

void runReadOnlyCheck() {
    uint8_t level = 0;
    const bool levelOk = getLevel(level);
    if (levelOk) {
        Serial.print(F("Current brightness: "));
        Serial.print(level);
        Serial.println(F("%"));
    }

    const bool curveOk = queryCurve();
    const bool frequencyOk = queryFrequency();
    moduleResponded = levelOk || curveOk || frequencyOk;

    if (moduleResponded) {
        Serial.println(F("UART communication is responding."));
        Serial.println(F("Enter T to run the output test, or R to repeat read-only checks."));
    } else {
        Serial.println(F("No valid UART response. Check power, wiring, logic levels, and 115200 8N1."));
    }
}

bool setAndVerifyLevel(uint8_t targetLevel) {
    if (!setLevel(targetLevel)) {
        return false;
    }

    uint8_t actualLevel = 0;
    if (!getLevel(actualLevel)) {
        return false;
    }

    Serial.print(F("  Requested "));
    Serial.print(targetLevel);
    Serial.print(F("%, read back "));
    Serial.print(actualLevel);
    Serial.println(F("%"));

    if (actualLevel != targetLevel) {
        Serial.println(F("ERROR: read-back level does not match."));
        return false;
    }

    return true;
}

void runOutputTest() {
    Serial.println();
    Serial.println(F("Output test: 0 -> 25 -> 50 -> 25 -> 0%. Maximum: 50%."));
    Serial.println(F("Ensure the AC load is safely wired before continuing."));

    const uint8_t levels[] = {0, 25, 50, 25, 0};
    const uint8_t levelCount = sizeof(levels) / sizeof(levels[0]);

    for (uint8_t i = 0; i < levelCount; ++i) {
        Serial.print(F("Setting "));
        Serial.print(levels[i]);
        Serial.println(F("%:"));

        if (!setAndVerifyLevel(levels[i])) {
            Serial.println(F("Test stopped. Attempting to set output to 0%."));
            if (setLevel(0)) {
                Serial.println(F("0% command acknowledged."));
            } else {
                Serial.println(F("ERROR: could not confirm the 0% command."));
            }
            return;
        }

        delay(1200);
    }

    Serial.println(F("Output test completed; level left at 0%."));
}

void handleCommand(char command) {
    switch (command) {
        case 'T':
        case 't':
            if (moduleResponded) {
                runOutputTest();
            } else {
                Serial.println(F("Test blocked: no valid module response yet. Enter R to retry."));
            }
            break;
        case 'R':
        case 'r':
            runReadOnlyCheck();
            break;
        default:
            Serial.println(F("Unknown command. Enter T for output test or R for read-only check."));
            break;
    }
}

void readSerialCommands() {
    while (Serial.available() > 0) {
        const char character = static_cast<char>(Serial.read());

        if (character == '\r' || character == '\n') {
            if (commandOverflow) {
                Serial.println(F("Command is too long."));
            } else if (commandLength == 1) {
                handleCommand(commandBuffer[0]);
            } else if (commandLength > 1) {
                Serial.println(F("Enter one letter: T or R."));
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
    Serial.begin(SERIAL_BAUD);
    Serial1.begin(SERIAL_BAUD, SERIAL_8N1);

    Serial.println();
    Serial.println(F("DimmerLink V2.0 UART diagnostic / Arduino Mega 2560"));
    Serial.println(F("Serial Monitor: 115200 baud."));
    Serial.println(F("Serial1: 115200 baud, 8N1; TX1=18, RX1=19."));
    Serial.println(F("Startup performs read-only checks; it does not change brightness."));
    Serial.println(F("Commands: T=output test (up to 50%), R=repeat read-only checks."));
    Serial.println();

    delay(200);
    runReadOnlyCheck();
}

void loop() {
    readSerialCommands();
}
