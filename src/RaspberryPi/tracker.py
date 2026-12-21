import os
import time
import requests
import serial

from dotenv import load_dotenv

from database import (
    init_db,
    create_session,
    end_session,
    log_telemetry
)


load_dotenv()

N2YO_API_KEY = os.getenv("N2YO_API_KEY")
OBSERVER_LAT = os.getenv("OBSERVER_LAT")
OBSERVER_LON = os.getenv("OBSERVER_LON")
OBSERVER_ALT = os.getenv("OBSERVER_ALT")

SATELLITE_ID = int(os.getenv("SATELLITE_ID", "25544"))

SERIAL_PORT = "/dev/ttyACM0"
BAUD_RATE = 9600

BATCH_SECONDS = 60
MIN_TRACK_ELEVATION = 0.0


def get_positions():
    url = (
        f"https://api.n2yo.com/rest/v1/satellite/positions/"
        f"{SATELLITE_ID}/"
        f"{OBSERVER_LAT}/"
        f"{OBSERVER_LON}/"
        f"{OBSERVER_ALT}/"
        f"{BATCH_SECONDS}/"
        f"&apiKey={N2YO_API_KEY}"
    )

    response = requests.get(url, timeout=30)
    response.raise_for_status()

    data = response.json()

    if "positions" not in data:
        raise RuntimeError("N2YO did not return positions.")

    satellite_name = data["info"]["satname"]

    return satellite_name, data["positions"]


def send_target_to_stm32(ser, azimuth, elevation):
    az_scaled = int(round(azimuth * 100))
    el_scaled = int(round(elevation * 100))

    command = f"TARGET,{az_scaled},{el_scaled}\r\n"

    ser.reset_input_buffer()
    ser.write(command.encode())
    ser.flush()

    time.sleep(0.05)

    response = ser.read_all().decode(errors="replace")

    if "ACK" in response:
        status = "ACK"

    elif "OUT_OF_RANGE" in response:
        status = "OUT_OF_RANGE"

    elif "ERROR" in response:
        status = "ERROR"

    else:
        status = "NO_RESPONSE"

    return command.strip(), status, response


def main():
    print()
    print("========================================")
    print("       N2YO LIVE ANTENNA TRACKER")
    print("========================================")

    init_db()

    ser = None
    session_id = None

    try:
        ser = serial.Serial(
            SERIAL_PORT,
            BAUD_RATE,
            timeout=0.1
        )

        time.sleep(1)
        ser.reset_input_buffer()

        satellite_name, positions = get_positions()

        session_id = create_session(
            SATELLITE_ID,
            satellite_name
        )

        print("Satellite:", satellite_name)
        print("Session ID:", session_id)

        last_timestamp = 0

        while True:
            start = time.time()
            print("Fetching API data...", flush=True)

            satellite_name, positions = get_positions()

            print(f"API response time: {time.time() - start:.2f}s")
            print(f"Positions recieved: {len(positions)}")
            print(f"First timestamp: {positions[0]['timestamp']}")
            print(f"Last timestamp: {positions[-1]['timestamp']}")
            print(f"Current time: {time.time():.0f}")

            for position in positions:
                timestamp = int(position["timestamp"])

                if timestamp <= last_timestamp:
                    continue

                delay = timestamp - time.time()

                if delay > 0:
                    time.sleep(delay)

                last_timestamp = timestamp
                print(f"Tracking lag: {time.time() - timestamp:.2f}s")
                azimuth = float(position["azimuth"])
                elevation = float(position["elevation"])

                # Satellite is below horizon
                if elevation < MIN_TRACK_ELEVATION:
                    status = "BELOW_HORIZON"

                    log_telemetry(
                        session_id,
                        timestamp,
                        azimuth,
                        elevation,
                        None,
                        status,
                        None
                    )

                    print(
                        f"AZ {azimuth:.2f} "
                        f"EL {elevation:.2f} "
                        f"{status}"
                    )

                    continue

                # Satellite is above horizon
                command, status, response = send_target_to_stm32(
                    ser,
                    azimuth,
                    elevation
                )

                log_telemetry(
                    session_id,
                    timestamp,
                    azimuth,
                    elevation,
                    command,
                    status,
                    response
                )

                print(
                    f"AZ {azimuth:.2f}  "
                    f"EL {elevation:.2f}  "
                    f"{command}  "
                    f"{status}"
                )

    except KeyboardInterrupt:
        print()
        print("Tracking stopped.")

    except requests.RequestException as e:
        print("N2YO error:")
        print(e)

    except serial.SerialException as e:
        print("Serial error:")
        print(e)

    except Exception as e:
        print("Error:")
        print(e)

    finally:
        if session_id is not None:
            end_session(session_id)

        if ser is not None:
            ser.close()


if __name__ == "__main__":
    main()
