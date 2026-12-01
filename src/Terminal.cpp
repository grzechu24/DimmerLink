#include <Arduino.h>

namespace {

const unsigned long SERIAL_BAUD = 115200;
const unsigned long RX_LINE_IDLE_MS = 20;
const size_t INPUT_BUFFER_SIZE = 96;

char inputBuffer[INPUT_BUFFER_SIZE];
size_t inputLength = 0;
bool inputOverflow = false;
size_t receivedOnLine = 0;
unsigned long lastReceiveTime = 0;

int hexValue(char character) {
  if (character >= '0' && character <= '9') {
    return character - '0';
  }
  if (character >= 'a' && character <= 'f') {
    return character - 'a' + 10;
  }
  if (character >= 'A' && character <= 'F') {
    return character - 'A' + 10;
  }
  return -1;
}

bool isSeparator(char character) {
  return character == ' ' || character == '\t' || character == ',';
}

bool isValidHexLine(const char *line) {
  bool hasByte = false;

  while (*line != '\0') {
    while (isSeparator(*line)) {
      ++line;
    }
    if (*line == '\0') {
      break;
    }

    if (line[0] == '0' && (line[1] == 'x' || line[1] == 'X')) {
      line += 2;
    }

    size_t digits = 0;
    while (hexValue(*line) >= 0) {
      if (++digits > 2) {
        return false;
      }
      ++line;
    }
    if (digits == 0 || (*line != '\0' && !isSeparator(*line))) {
      return false;
    }
    hasByte = true;
  }

  return hasByte;
}

void sendHexLine(const char *line) {
  while (*line != '\0') {
    while (isSeparator(*line)) {
      ++line;
    }
    if (*line == '\0') {
      break;
    }

    if (line[0] == '0' && (line[1] == 'x' || line[1] == 'X')) {
      line += 2;
    }

    int value = 0;
    while (hexValue(*line) >= 0) {
      value = value * 16 + hexValue(*line);
      ++line;
    }
    Serial1.write(static_cast<uint8_t>(value));
  }
}

void processInputLine() {
  if (inputOverflow) {
    Serial.println(F("Error: input line too long."));
  } else if (inputLength > 0) {
    inputBuffer[inputLength] = '\0';
    if (isValidHexLine(inputBuffer)) {
      sendHexLine(inputBuffer);
    } else {
      Serial.println(F("Error: enter hex bytes, e.g. 01 0A FF."));
    }
  }

  inputLength = 0;
  inputOverflow = false;
}

void readConsole() {
  while (Serial.available() > 0) {
    const char character = static_cast<char>(Serial.read());

    if (character == '\r' || character == '\n') {
      processInputLine();
    } else if (!inputOverflow) {
      if (inputLength < INPUT_BUFFER_SIZE - 1) {
        inputBuffer[inputLength++] = character;
      } else {
        inputOverflow = true;
      }
    }
  }
}

void readModule() {
  while (Serial1.available() > 0) {
    const uint8_t value = static_cast<uint8_t>(Serial1.read());
    if (value < 0x10) {
      Serial.print('0');
    }
    Serial.print(value, HEX);
    Serial.print(' ');

    ++receivedOnLine;
    lastReceiveTime = millis();
    if (receivedOnLine == 16) {
      Serial.println();
      receivedOnLine = 0;
    }
  }

  if (receivedOnLine > 0 && millis() - lastReceiveTime >= RX_LINE_IDLE_MS) {
    Serial.println();
    receivedOnLine = 0;
  }
}

}  // namespace

void setup() {
  Serial.begin(SERIAL_BAUD);
  Serial1.begin(SERIAL_BAUD, SERIAL_8N1);
  Serial.println(F("Hex bridge ready. Enter bytes like: 01 0A FF"));
}

void loop() {
  readConsole();
  readModule();
}
