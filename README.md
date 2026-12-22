# ESP32 rain and soil moisture sensors

This sketch targets the [IOT-28502 38-pin ESP32 board](https://www.tomsonelectronics.com/products/esp32-38-pin-cp2102-wifi-bluetooth-iot-development-board).

## Wiring

Unplug USB while wiring. Connect each sensing probe to the two-pin connector on its own LM393 module. Use the printed pin labels to wire each module's four-pin header.

| LM393 module | VCC | GND | AO | DO |
| --- | --- | --- | --- | --- |
| SEN-06585 rain | ESP32 3V3 | ESP32 GND | ESP32 GPIO35 | Leave open |
| SEN-06599 soil moisture | ESP32 3V3 | ESP32 GND | ESP32 GPIO34 | Leave open |

GPIO34 and GPIO35 are ADC1 inputs. The labels may appear as `34` and `35` on the board. [Espressif pin reference](https://docs.espressif.com/projects/arduino-esp32/en/latest/boards/ESP32-DevKitC-1.html)

Connect the SEN-03080 motion module's VCC to 3V3, GND to GND, SDA to GPIO21 and SCL to GPIO22. The sketch checks I²C addresses 0x68 and 0x69 for an MPU-6050 or MPU-6500 and reports acceleration in g and rotation in degrees per second.

The gyro uses a 5 Hz low-pass filter. Each displayed rotation value averages 20 samples taken 25 ms apart, which smooths the display and reduces the visibility of brief movements. A stationary gyro can still show a small zero-rate offset.

The ADXL345 shares GPIO21 (SDA) and GPIO22 (SCL) with the MPU module. Connect VCC and CS to 3V3, GND and SDO to GND, and leave INT1 and INT2 open. The sketch checks 0x53 and 0x1D and displays the ADXL345's X, Y, and Z acceleration separately.

### HC-SR04 ultrasonic distance sensor

With USB disconnected, wire VCC to the ESP32 board's 5V pin, GND to GND, and TRIG to GPIO25. Route ECHO through a voltage divider. Put 1 kΩ between ECHO and GPIO26, and 1.8 kΩ between GPIO26 and GND. The junction at GPIO26 receives about 3.2 V from a 5 V echo. Keep the 5 V and 3V3 rails separate. [HC-SR04 pinout and voltage divider](https://learn.adafruit.com/ultrasonic-sonar-distance-sensors/pinouts)

The dashboard reports distance in centimeters when it receives an echo between 2 and 400 cm. Test against a flat target held in front of the sensor.

## Test

1. Connect the ESP32 with a USB data cable. Open `eyantraesp.ino` in Arduino IDE, select **ESP32 Dev Module** and the board's serial port, then upload.
2. Open Serial Monitor at **115200 baud**. The sketch prints both raw analog readings twice a second.
3. Note the dry readings. Add a few drops to the rain plate, then test the soil probe in dry and damp soil. Keep the LM393 control boards dry.

The ESP32 can reach the ADC's upper limit near 3.1 V at the selected attenuation. A reading of 4095 at the dry end can be normal. Use your own dry and wet readings as reference points. [Espressif ADC documentation](https://docs.espressif.com/projects/arduino-esp32/en/latest/api/adc.html)

## Live dashboard

With the sketch running on the ESP32, close Arduino Serial Monitor so the dashboard can read the port. From this folder, run `python3 dashboard.py` and open [the local dashboard](http://127.0.0.1:8765). If the board uses a different serial port, pass it with `--serial`. Keep the ESP32 connected over USB.
