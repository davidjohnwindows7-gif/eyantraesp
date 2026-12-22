"""Serve live ESP32 sensor readings over localhost."""

import argparse
import json
import os
from pathlib import Path
import re
import select
import termios
from threading import Thread
import time
import tty
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

READING = re.compile(rb"Rain: (\d+)\s+Soil moisture: (\d+)")
MOTION = re.compile(
    rb"MPU: (0x[\dA-Fa-f]{2})(?: ID: (0x[\dA-Fa-f]{2}))?\s+Accel: ([-\d.,]+)\s+Gyro: ([-\d.,]+)"
)
MOTION_ERROR = re.compile(rb"MPU: unavailable \(([^)]+)\)")
ADXL = re.compile(rb"ADXL: (0x[\dA-Fa-f]{2})\s+Accel: ([-\d.,]+)")
ADXL_ERROR = re.compile(rb"ADXL: unavailable \(([^)]+)\)")
DISTANCE = re.compile(rb"Distance cm: (\d+\.\d+)")
ECHO = re.compile(rb"Echo us: (\d+)")
PAGE = Path(__file__).with_name("dashboard.html")
latest = {"status": "Waiting for the ESP32"}


def read_serial(port):
    global latest
    sequence = 0
    while True:
        try:
            fd = os.open(port, os.O_RDONLY | os.O_NOCTTY | os.O_NONBLOCK)
            try:
                tty.setraw(fd)
                config = termios.tcgetattr(fd)
                config[2] = termios.CLOCAL | termios.CREAD | termios.CS8
                config[4] = config[5] = termios.B115200
                termios.tcsetattr(fd, termios.TCSANOW, config)
                termios.tcflush(fd, termios.TCIFLUSH)
                pending = b""
                while True:
                    if not select.select([fd], [], [], 3)[0]:
                        latest = {"status": "Waiting for sensor readings"}
                        continue
                    chunk = os.read(fd, 4096)
                    if not chunk:
                        raise OSError("Serial connection closed")
                    lines = (pending + chunk).split(b"\n")
                    pending = lines.pop()[-256:]
                    for line in lines:
                        match = READING.search(line)
                        if match:
                            rain, soil = map(int, match.groups())
                            sequence += 1
                            reading = {
                                "rain": rain, "soil": soil, "sequence": sequence,
                                "receivedAt": time.time(),
                            }
                            motion = MOTION.search(line)
                            if motion:
                                address, identity, acceleration, gyroscope = motion.groups()
                                reading["motion"] = {
                                    "address": address.decode(),
                                    "model": "MPU-6500" if identity == b"0x70" else "MPU-6050",
                                    "acceleration": [float(axis) for axis in acceleration.split(b",")],
                                    "gyroscope": [float(axis) for axis in gyroscope.split(b",")],
                                }
                            else:
                                motion_error = MOTION_ERROR.search(line)
                                if motion_error:
                                    reading["motionStatus"] = motion_error[1].decode()
                            adxl = ADXL.search(line)
                            if adxl:
                                reading["adxl"] = {
                                    "address": adxl[1].decode(),
                                    "acceleration": [float(axis) for axis in adxl[2].split(b",")],
                                }
                            else:
                                adxl_error = ADXL_ERROR.search(line)
                                if adxl_error:
                                    reading["adxlStatus"] = adxl_error[1].decode()
                            distance = DISTANCE.search(line)
                            if distance:
                                reading["distanceCm"] = float(distance[1])
                            echo = ECHO.search(line)
                            if echo:
                                reading["echoUs"] = int(echo[1])
                            latest = reading
            finally:
                os.close(fd)
        except OSError as error:
            latest = {"status": error.strerror or str(error)}
            time.sleep(2)


class DashboardHandler(BaseHTTPRequestHandler):
    def do_GET(self):
        if self.path == "/":
            content = PAGE.read_bytes()
            content_type = "text/html; charset=utf-8"
        elif self.path == "/readings":
            content = json.dumps(latest).encode()
            content_type = "application/json"
        else:
            self.send_error(404)
            return
        self.send_response(200)
        self.send_header("Content-Type", content_type)
        self.send_header("Cache-Control", "no-store")
        self.send_header("Content-Length", str(len(content)))
        self.end_headers()
        self.wfile.write(content)

    def log_message(self, format, *args):
        pass


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--serial", default="/dev/ttyUSB0")
    parser.add_argument("--port", type=int, default=8765)
    options = parser.parse_args()
    with ThreadingHTTPServer(("127.0.0.1", options.port), DashboardHandler) as server:
        Thread(target=read_serial, args=(options.serial,), daemon=True).start()
        print(f"ESP32 dashboard at http://127.0.0.1:{options.port}", flush=True)
        server.serve_forever()
