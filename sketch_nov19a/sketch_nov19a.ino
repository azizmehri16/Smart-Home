#define BLYNK_TEMPLATE_ID "TMPL2QtvC06xp"
#define BLYNK_TEMPLATE_NAME "New Template"
#define BLYNK_AUTH_TOKEN "pEF8W0R8VdjvlpMavM-Fqo5QG37Bt1i9"

#include <SPI.h>
#include <ESP32Servo.h>
#include <WiFi.h>
#include <BlynkSimpleEsp32.h>
#include <DHT.h>

// ================= WIFI =================

char ssid[] = "CirkitWifi";
char pass[] = "";

// ================= PIN CONFIGURATION =================

#define DHT_PIN       4
#define DHT_TYPE      DHT22
#define PIR_PIN       27
#define GAS_PIN       34
#define BUZZER_PIN    22
#define LAMP_PIN      25
#define FAN_PIN       26
#define HOME_LAMP_PIN 5

// ================= RFID CONFIGURATION =================

#define RFID_SS_PIN  21
#define RFID_RST_PIN 17
#define SERVO_PIN    13

#define DOOR_LOCKED   0
#define DOOR_UNLOCKED 90

Servo doorServo;

unsigned long unlockTime = 0;
bool doorUnlocked = false;

// ================= RFID REGISTERS =================

#define CommandReg      0x01
#define ComIrqReg       0x04
#define ErrorReg        0x06
#define FIFODataReg     0x09
#define FIFOLevelReg    0x0A
#define BitFramingReg   0x0D
#define TxControlReg    0x14
#define TxASKReg        0x15
#define TModeReg        0x2A
#define TPrescalerReg   0x2B
#define TReloadRegH     0x2C
#define TReloadRegL     0x2D

#define PCD_Idle        0x00
#define PCD_CalcCRC     0x03
#define PCD_Transceive  0x0C
#define PCD_SoftReset   0x0F

#define PICC_REQA       0x26
#define PICC_ANTICOLL   0x93
#define PICC_SELECT     0x93
#define PICC_HALT       0x50

// ================= RFID SPI =================

void rfidWrite(byte reg, byte value) {

  SPI.beginTransaction(SPISettings(4000000, MSBFIRST, SPI_MODE0));

  digitalWrite(RFID_SS_PIN, LOW);

  SPI.transfer((reg << 1) & 0x7E);
  SPI.transfer(value);

  digitalWrite(RFID_SS_PIN, HIGH);

  SPI.endTransaction();
}

byte rfidRead(byte reg) {

  SPI.beginTransaction(SPISettings(4000000, MSBFIRST, SPI_MODE0));

  digitalWrite(RFID_SS_PIN, LOW);

  SPI.transfer(((reg << 1) & 0x7E) | 0x80);

  byte value = SPI.transfer(0x00);

  digitalWrite(RFID_SS_PIN, HIGH);

  SPI.endTransaction();

  return value;
}

// ================= RFID CRC =================

void calculateCRC(byte *data, byte length, byte *result) {

  unsigned int crc = 0x6363;

  for (byte i = 0; i < length; i++) {

    byte value = data[i] ^ (byte)(crc & 0xFF);

    value ^= value << 4;

    crc = (crc >> 8) ^
          ((unsigned int)value << 8) ^
          ((unsigned int)value << 3) ^
          (value >> 4);
  }

  result[0] = crc & 0xFF;
  result[1] = (crc >> 8) & 0xFF;
}

// ================= RFID INITIALIZATION =================

void initializeRFID() {

  pinMode(RFID_SS_PIN, OUTPUT);
  pinMode(RFID_RST_PIN, OUTPUT);

  digitalWrite(RFID_SS_PIN, HIGH);
  digitalWrite(RFID_RST_PIN, HIGH);

  delay(10);

  rfidWrite(CommandReg, PCD_SoftReset);

  delay(50);

  rfidWrite(TModeReg, 0x8D);
  rfidWrite(TPrescalerReg, 0x3E);

  rfidWrite(TReloadRegH, 0x00);
  rfidWrite(TReloadRegL, 0x1E);

  rfidWrite(TxASKReg, 0x40);
  rfidWrite(0x11, 0x3D);

  byte antenna = rfidRead(TxControlReg);

  if (!(antenna & 0x03)) {
    rfidWrite(TxControlReg, antenna | 0x03);
  }

  Serial.println("RC522 initialized!");
}

// ================= RFID TRANSCEIVE =================

bool rfidTransceive(
  byte *sendData,
  byte sendLength,
  byte *receiveData,
  byte *receiveLength,
  byte framing = 0
) {

  rfidWrite(CommandReg, PCD_Idle);
  rfidWrite(ComIrqReg, 0x7F);
  rfidWrite(FIFOLevelReg, 0x80);

  for (byte i = 0; i < sendLength; i++) {
    rfidWrite(FIFODataReg, sendData[i]);
  }

  rfidWrite(BitFramingReg, framing);
  rfidWrite(CommandReg, PCD_Transceive);
  rfidWrite(BitFramingReg, framing | 0x80);

  bool completed = false;

  for (int i = 0; i < 2000; i++) {

    byte irq = rfidRead(ComIrqReg);

    if (irq & 0x30) {
      completed = true;
      break;
    }

    if (irq & 0x01) {
      break;
    }

    delayMicroseconds(50);
  }

  rfidWrite(BitFramingReg, framing);

  if (!completed) {
    rfidWrite(CommandReg, PCD_Idle);
    return false;
  }

  byte error = rfidRead(ErrorReg);

  if (error & 0x1B) {
    rfidWrite(CommandReg, PCD_Idle);
    return false;
  }

  byte count = rfidRead(FIFOLevelReg);

  if (count > 64) {
    return false;
  }

  for (byte i = 0; i < count; i++) {
    receiveData[i] = rfidRead(FIFODataReg);
  }

  *receiveLength = count;

  return true;
}

// ================= CARD DETECTION =================

bool checkNewCard() {

  byte request[] = { PICC_REQA };
  byte response[10];
  byte responseLength = 0;

  return rfidTransceive(
    request, 1, response, &responseLength, 0x07
  ) && responseLength == 2;
}

// ================= UID READING =================

bool readCardUID(byte *uid) {

  byte command[] = { PICC_ANTICOLL, 0x20 };

  byte response[10];
  byte responseLength = 0;

  if (!rfidTransceive(
    command, 2, response, &responseLength
  )) {
    return false;
  }

  if (responseLength != 5) {
    return false;
  }

  byte checksum = response[0] ^
                  response[1] ^
                  response[2] ^
                  response[3];

  if (checksum != response[4]) {
    return false;
  }

  if (response[0] == 0x88) {
    Serial.println("7-byte UID not supported.");
    return false;
  }

  for (byte i = 0; i < 4; i++) {
    uid[i] = response[i];
  }

  byte selectCommand[9];

  selectCommand[0] = PICC_SELECT;
  selectCommand[1] = 0x70;

  for (byte i = 0; i < 4; i++) {
    selectCommand[i + 2] = response[i];
  }

  selectCommand[6] = response[4];

  byte crc[2];

  calculateCRC(selectCommand, 7, crc);

  selectCommand[7] = crc[0];
  selectCommand[8] = crc[1];

  byte selectResponse[10];
  byte selectLength = 0;

  if (!rfidTransceive(
    selectCommand, 9, selectResponse, &selectLength
  )) {
    return false;
  }

  return selectLength >= 1;
}

// ================= CARD HALT =================

void haltRFIDCard() {

  byte haltCommand[] = {
    PICC_HALT, 0x00, 0x00, 0x00
  };

  byte crc[2];

  calculateCRC(haltCommand, 2, crc);

  haltCommand[2] = crc[0];
  haltCommand[3] = crc[1];

  byte response[10];
  byte responseLength = 0;

  rfidTransceive(
    haltCommand, 4, response, &responseLength
  );

  rfidWrite(CommandReg, PCD_Idle);
}

// ================= THRESHOLDS =================

#define GAS_THRESHOLD 2000
#define TEMP_THRESHOLD 37.0

#define RELAY_ON  HIGH
#define RELAY_OFF LOW

// ================= OBJECTS =================

DHT dht(DHT_PIN, DHT_TYPE);
BlynkTimer timer;

// ================= VARIABLES =================

bool alarmState = false;
bool gasAlarm = false;
bool tempAlarm = false;
bool homeLampState = false;
bool motionDetected = false;
bool fanStatus = false;

// ================= LAMP CONTROL =================

BLYNK_WRITE(V5) {

  int command = param.asInt();

  homeLampState = (command == 1);

  digitalWrite(
    HOME_LAMP_PIN,
    homeLampState ? RELAY_ON : RELAY_OFF
  );

  Blynk.virtualWrite(V6, homeLampState ? 1 : 0);

  Serial.println(homeLampState ? "Home Lamp ON" : "Home Lamp OFF");
}

BLYNK_CONNECTED() {
  Blynk.syncVirtual(V5);
}

// ================= RFID BLYNK DISPLAY =================

void resetRFIDDisplay() {

  if (Blynk.connected()) {
    Blynk.virtualWrite(V9, 0);
  }
}

// ================= SENSOR FUNCTION =================

void readSensors() {

  int gasValue = analogRead(GAS_PIN);

  float temperature = dht.readTemperature();
  float humidity = dht.readHumidity();

  motionDetected = (digitalRead(PIR_PIN) == HIGH);

  gasAlarm = (gasValue > GAS_THRESHOLD);

  tempAlarm = false;

  if (!isnan(temperature)) {
    tempAlarm = (temperature >= TEMP_THRESHOLD);
  }

  fanStatus = gasAlarm;

  digitalWrite(FAN_PIN, fanStatus ? HIGH : LOW);

  alarmState = gasAlarm || tempAlarm || motionDetected;

  // Piezo speakers need an AC tone, not a steady HIGH level.
  if (alarmState) {
    tone(BUZZER_PIN, 2000);
  } else {
    noTone(BUZZER_PIN);
  }
  digitalWrite(LAMP_PIN, alarmState ? HIGH : LOW);

  Serial.println("\n======= SMART HOME =======");

  Serial.print("Temperature: ");
  Serial.println(isnan(temperature) ? -1 : temperature);

  Serial.print("Humidity: ");
  Serial.println(isnan(humidity) ? -1 : humidity);

  Serial.print("Gas level: ");
  Serial.println(gasValue);

  Serial.print("Gas alarm: ");
  Serial.println(gasAlarm ? "DANGER" : "NORMAL");

  Serial.print("Temperature alarm: ");
  Serial.println(tempAlarm ? "DANGER" : "NORMAL");

  Serial.print("Motion: ");
  Serial.println(motionDetected ? "DETECTED" : "NO MOTION");

  Serial.print("Fan: ");
  Serial.println(fanStatus ? "ON" : "OFF");

  Serial.print("Door: ");
  Serial.println(doorUnlocked ? "UNLOCKED" : "LOCKED");

  Serial.print("Home lamp: ");
  Serial.println(homeLampState ? "ON" : "OFF");

  Serial.println("==========================");

  if (Blynk.connected()) {

    if (!isnan(temperature)) {
      Blynk.virtualWrite(V0, temperature);
    }

    if (!isnan(humidity)) {
      Blynk.virtualWrite(V1, humidity);
    }

    Blynk.virtualWrite(V2, gasValue);
    Blynk.virtualWrite(V3, gasAlarm ? 1 : 0);
    Blynk.virtualWrite(V4, tempAlarm ? 1 : 0);
    Blynk.virtualWrite(V6, homeLampState ? 1 : 0);
    Blynk.virtualWrite(V7, motionDetected ? 1 : 0);
    Blynk.virtualWrite(V8, doorUnlocked ? 1 : 0);
    Blynk.virtualWrite(V10, fanStatus ? 1 : 0);
  }
}

// ================= RFID DOOR ACCESS =================

void checkRFID() {

  if (!checkNewCard()) {
    return;
  }

  byte uid[4];

  if (!readCardUID(uid)) {
    haltRFIDCard();
    return;
  }

  String cardUID = "";

  for (byte i = 0; i < 4; i++) {

    if (uid[i] < 0x10) {
      cardUID += "0";
    }

    cardUID += String(uid[i], HEX);
  }

  cardUID.toUpperCase();

  Serial.print("Card UID: ");
  Serial.println(cardUID);

  const String authorizedCard = "A3417C1E";

  bool accessGranted = (cardUID == authorizedCard);

  if (accessGranted) {

    Serial.println("ACCESS GRANTED!");

    doorServo.write(DOOR_UNLOCKED);

    doorUnlocked = true;

    unlockTime = millis();

  } else {

    Serial.println("ACCESS DENIED!");
  }

  if (Blynk.connected()) {

    Blynk.virtualWrite(V9, accessGranted ? 1 : 0);

    timer.setTimeout(3000L, resetRFIDDisplay);
  }

  haltRFIDCard();
}

// ================= SETUP =================

void setup() {

  Serial.begin(115200);

  Serial.println("Starting ESP32 Smart Home...");

  pinMode(BUZZER_PIN, OUTPUT);
  pinMode(LAMP_PIN, OUTPUT);
  pinMode(FAN_PIN, OUTPUT);
  pinMode(HOME_LAMP_PIN, OUTPUT);
  pinMode(PIR_PIN, INPUT);

  digitalWrite(BUZZER_PIN, LOW);
  digitalWrite(LAMP_PIN, LOW);
  digitalWrite(FAN_PIN, LOW);
  digitalWrite(HOME_LAMP_PIN, RELAY_OFF);

  analogReadResolution(12);

  dht.begin();

  // ================= WIFI =================

  Serial.println("Connecting to CirkitWifi...");

  WiFi.begin(ssid, pass);

  unsigned long startAttempt = millis();

  while (
    WiFi.status() != WL_CONNECTED &&
    millis() - startAttempt < 15000
  ) {

    delay(500);
    Serial.print(".");
  }

  if (WiFi.status() == WL_CONNECTED) {

    Serial.println("\nWiFi connected!");

    Serial.println(WiFi.localIP());

    Blynk.config(BLYNK_AUTH_TOKEN);

    if (Blynk.connect(5000)) {
      Serial.println("Blynk Cloud connected!");
    } else {
      Serial.println("Blynk connection failed.");
    }

  } else {

    Serial.println("\nWiFi connection failed!");
  }

  timer.setInterval(2000L, readSensors);

  // ================= RFID SETUP =================

  SPI.begin(18, 19, 23, RFID_SS_PIN);

  initializeRFID();

  // ================= SERVO SETUP =================

  doorServo.setPeriodHertz(50);

  doorServo.attach(SERVO_PIN, 500, 2400);

  doorServo.write(DOOR_LOCKED);

  doorUnlocked = false;

  Serial.println("RFID system ready!");

  Serial.println("Smart Home system ready!");
}

// ================= LOOP =================

void loop() {

  Blynk.run();

  timer.run();

  static unsigned long lastReconnect = 0;

  if (
    WiFi.status() == WL_CONNECTED &&
    !Blynk.connected() &&
    millis() - lastReconnect >= 10000
  ) {

    lastReconnect = millis();

    Serial.println("Reconnecting to Blynk...");

    Blynk.connect(1000);
  }

  checkRFID();

  if (
    doorUnlocked &&
    millis() - unlockTime >= 5000
  ) {

    doorServo.write(DOOR_LOCKED);

    doorUnlocked = false;

    Serial.println("Door locked automatically!");

    if (Blynk.connected()) {
      Blynk.virtualWrite(V8, 0);
    }
  }
}
