#include <Arduino.h>
#include <Wire.h>

constexpr int rainPin = 35;
constexpr int soilPin = 34;
constexpr int sdaPin = 21;
constexpr int sclPin = 22;
constexpr int distanceTriggerPin = 25;
constexpr int distanceEchoPin = 26;
constexpr unsigned long distanceTimeoutUs = 26000;
constexpr uint8_t whoAmI = 0x75;
constexpr uint8_t powerManagement = 0x6B;
constexpr uint8_t accelerationData = 0x3B;
constexpr uint8_t filterConfiguration = 0x1A;
constexpr uint8_t gyroLowPass5Hz = 0x06;
constexpr uint8_t mpu6050Id = 0x68;
constexpr uint8_t mpu6500Id = 0x70;
constexpr uint8_t adxlDeviceId = 0x00;
constexpr uint8_t adxlPowerControl = 0x2D;
constexpr uint8_t adxlDataFormat = 0x31;
constexpr uint8_t adxlData = 0x32;
constexpr double adxlGPerCount = 0.0039;
constexpr unsigned int gyroSamples = 20;
constexpr unsigned int sampleIntervalMs = 25;
uint8_t motionAddress = 0;
uint8_t motionId = 0;
char motionStatus[56] = "No reply at 0x68 or 0x69";
uint8_t adxlAddress = 0;
char adxlStatus[56] = "No reply at 0x53 or 0x1D";

bool readRegisters(uint8_t address, uint8_t reg, uint8_t *data, size_t count) {
  Wire.beginTransmission(address);
  Wire.write(reg);
  if (Wire.endTransmission(false) != 0 || Wire.requestFrom(address, count) != count) {
    return false;
  }
  for (size_t index = 0; index < count; ++index) {
    data[index] = Wire.read();
  }
  return true;
}

bool writeRegister(uint8_t address, uint8_t reg, uint8_t value) {
  Wire.beginTransmission(address);
  Wire.write(reg);
  Wire.write(value);
  return Wire.endTransmission() == 0;
}

uint8_t findMotionSensor() {
  snprintf(motionStatus, sizeof(motionStatus), "No reply at 0x68 or 0x69");
  for (uint8_t address : {0x68, 0x69}) {
    uint8_t identity;
    if (!readRegisters(address, whoAmI, &identity, 1)) {
      continue;
    }
    if (identity != mpu6050Id && identity != mpu6500Id) {
      snprintf(motionStatus, sizeof(motionStatus), "Device at 0x%02X reports ID 0x%02X",
               address, identity);
      continue;
    }
    if (!writeRegister(address, powerManagement, 0x01)) {
      snprintf(motionStatus, sizeof(motionStatus), "Could not wake device at 0x%02X", address);
      continue;
    }
    Wire.beginTransmission(address);
    Wire.write(filterConfiguration);
    Wire.write(gyroLowPass5Hz);
    Wire.write(0x00);  // Adjacent gyro configuration: ±250 °/s, low-pass filter enabled.
    if (Wire.endTransmission() != 0) {
      snprintf(motionStatus, sizeof(motionStatus), "Could not set gyro filter at 0x%02X", address);
      continue;
    }
    delay(100);
    snprintf(motionStatus, sizeof(motionStatus), "Read failed at 0x%02X", address);
    motionId = identity;
    return address;
  }
  return 0;
}

int16_t signedSample(uint8_t high, uint8_t low) {
  return static_cast<int16_t>((static_cast<uint16_t>(high) << 8) | low);
}

bool readMotionWindow(uint8_t *motion, int32_t *gyroTotal) {
  for (unsigned int sample = 0; sample < gyroSamples; ++sample) {
    if (!readRegisters(motionAddress, accelerationData, motion, 14)) {
      return false;
    }
    for (size_t axis = 0; axis < 3; ++axis) {
      gyroTotal[axis] += signedSample(motion[8 + axis * 2], motion[9 + axis * 2]);
    }
    delay(sampleIntervalMs);
  }
  return true;
}

uint8_t findAdxl345() {
  snprintf(adxlStatus, sizeof(adxlStatus), "No reply at 0x53 or 0x1D");
  for (uint8_t address : {0x53, 0x1D}) {
    uint8_t identity;
    if (!readRegisters(address, adxlDeviceId, &identity, 1)) {
      continue;
    }
    if (identity != 0xE5) {
      snprintf(adxlStatus, sizeof(adxlStatus), "Device at 0x%02X reports ID 0x%02X",
               address, identity);
      continue;
    }
    // Full-resolution ±2 g, then enable measurement mode.
    if (!writeRegister(address, adxlDataFormat, 0x08) ||
        !writeRegister(address, adxlPowerControl, 0x08)) {
      snprintf(adxlStatus, sizeof(adxlStatus), "Could not configure device at 0x%02X", address);
      continue;
    }
    delay(12);
    snprintf(adxlStatus, sizeof(adxlStatus), "Read failed at 0x%02X", address);
    return address;
  }
  return 0;
}

unsigned long readEchoUs() {
  digitalWrite(distanceTriggerPin, LOW);
  delayMicroseconds(2);
  digitalWrite(distanceTriggerPin, HIGH);
  delayMicroseconds(20);  // Also meet the AJ-SR04M's trigger requirement.
  digitalWrite(distanceTriggerPin, LOW);

  return pulseIn(distanceEchoPin, HIGH, distanceTimeoutUs);
}

void setup() {
  Serial.begin(115200);
  analogReadResolution(12);
  analogSetPinAttenuation(rainPin, ADC_11db);
  analogSetPinAttenuation(soilPin, ADC_11db);
  Wire.begin(sdaPin, sclPin, 100000);
  pinMode(distanceTriggerPin, OUTPUT);
  digitalWrite(distanceTriggerPin, LOW);
  pinMode(distanceEchoPin, INPUT);
}

void loop() {
  const int rain = analogRead(rainPin);
  const int soil = analogRead(soilPin);

  Serial.print("Rain: ");
  Serial.print(rain);
  Serial.print("\tSoil moisture: ");
  Serial.print(soil);

  if (motionAddress == 0) {
    motionAddress = findMotionSensor();
  }
  uint8_t motion[14];
  int32_t gyroTotal[3] = {};
  if (motionAddress && readMotionWindow(motion, gyroTotal)) {
    constexpr double gyroScale = 131.0 * gyroSamples;
    Serial.printf("\tMPU: 0x%02X ID: 0x%02X\tAccel: %.3f,%.3f,%.3f\tGyro: %.2f,%.2f,%.2f",
                  motionAddress, motionId, signedSample(motion[0], motion[1]) / 16384.0,
                  signedSample(motion[2], motion[3]) / 16384.0,
                  signedSample(motion[4], motion[5]) / 16384.0,
                  gyroTotal[0] / gyroScale, gyroTotal[1] / gyroScale, gyroTotal[2] / gyroScale);
  } else {
    motionAddress = 0;
    Serial.printf("\tMPU: unavailable (%s)", motionStatus);
  }

  if (adxlAddress == 0) {
    adxlAddress = findAdxl345();
  }
  uint8_t adxl[6];
  if (adxlAddress && readRegisters(adxlAddress, adxlData, adxl, sizeof(adxl))) {
    Serial.printf("\tADXL: 0x%02X\tAccel: %.3f,%.3f,%.3f", adxlAddress,
                  signedSample(adxl[1], adxl[0]) * adxlGPerCount,
                  signedSample(adxl[3], adxl[2]) * adxlGPerCount,
                  signedSample(adxl[5], adxl[4]) * adxlGPerCount);
  } else {
    adxlAddress = 0;
    Serial.printf("\tADXL: unavailable (%s)", adxlStatus);
  }
  const unsigned long echoUs = readEchoUs();
  const float distance = echoUs * 0.01715f;
  if (distance >= 2 && distance <= 400) {
    Serial.printf("\tDistance cm: %.1f\n", distance);
  } else {
    Serial.printf("\tDistance cm: unavailable\tEcho us: %lu\n", echoUs);
  }
  if (motionAddress == 0) {
    delay(500);
  }
}
