"""Generate a private header. Run from the ESP-IDF terminal before building."""
from pathlib import Path
from getpass import getpass

ssid = input("SSID (2.4 GHz): ").encode()
password = getpass("Wi-Fi password: ").encode()
if not (1 <= len(ssid) <= 32 and 8 <= len(password) <= 63):
    raise SystemExit("SSID 1-32 bytes, WPA password 8-63 bytes required")
path = Path(__file__).parent / "main" / "wifi_local.h"
path.write_text("".join("#define PHOTO_" + name + " {" +
                        ",".join(map(str, value)) + "}\n"
                        for name, value in [("SSID", ssid), ("PASS", password)]),
                encoding="ascii")
