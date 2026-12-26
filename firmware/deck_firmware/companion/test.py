
import requests
import time

URL = "http://172.20.10.11/api/status"

print("Testing ESP32 connection... Press Ctrl+C to stop.\n")

while True:
    try:
        response = requests.get(URL, timeout=3)
        print(time.strftime("%H:%M:%S"), "SUCCESS:", response.status_code)

    except requests.RequestException as error:
        print(time.strftime("%H:%M:%S"), "FAILED:", error)

    time.sleep(2)
