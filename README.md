# Automated Satellite Antenna Tracker

ENGR 498 — Advanced Design with Microcontrollers, San Francisco State University, Fall 2026.

A dual-axis antenna tracker prototype combining Raspberry Pi 5 satellite predictions with STM32L476RG motor control and magnetic encoder readings.

## Architecture

N2YO API → Raspberry Pi (Python) → USART2 at 9600 baud → STM32 → TIM2/TIM17 stepper drivers. Two AS5600 encoders communicate over separate I2C buses. SQLite records predictions and acknowledgments; Flask displays recent telemetry.

## Raspberry Pi setup

```bash
cd src/RaspberryPi
python3 -m venv .venv
source .venv/bin/activate
pip install -r requirements.txt
cp .env.example .env
```

Set your own N2YO API key and observer coordinates in .env. Connect the STM32 through the ST-LINK virtual serial port (default /dev/ttyACM0). Run python init_db.py, then python tracker.py and python app.py in separate activated terminals. Open http://localhost:5000. The dashboard is a development server; do not expose it to the internet.

## STM32 firmware

The supplied C sources are in src/STM32/Src. Import them into the team's matching STM32CubeIDE project with its original headers, CMSIS, startup and linker files. These dependencies are not included in the supplied source snapshot.

## Evaluation and limitations

ISS position retrieval and serial command acknowledgments were demonstrated. ACK confirms receipt, not physical pointing accuracy. The uploaded firmware uses relative movement functions and fixed directions with mechanical limits; absolute pointing and continuous closed-loop tracking require further verification. Homing and motor movement require safe mechanical clearance and correct calibration.

## Project website

The static project page is in docs/index.html. The demonstration video should be placed at docs/demo.mp4.
