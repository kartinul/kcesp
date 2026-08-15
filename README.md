# kcesp

SHORT FOR kettle cooker esp :)

wanna wirelessly control ur kettle from ur phone or laptop? even better automatically cook maggie eggs and shi in it (so it doesnt overheat)? use this


## how to run

1. install the esp32 boards in arduino IDE board manager
2. install the `ArduinoJson` library and the `LittleFS` plugin directly from the arduino library manager
3. rename `secrets.example.h` to `secrets.h` and fill stuff here
4. flash the `.ino` code to ur esp32 using arduino IDE
5. hit `ctrl + shift + p` and search `upload LittleFS upload` to upload the `data/` folder to the esp32 (that's where the website HTML and JSON's stored)
6. ur done enjoy ur noodles

## Accessing the Web Server
once the ESP's running, go to `http://kettle.local/` to access ur website or esp's local ipv4

## Hardware Controls

the boot button can be used to check what wifi it's connected to (READ `secrets.example.h`)


**On startup** or **On BOOT button press**:
  - **1 Blink:** Dynamic Fallback Network (the website)
  - **2 Blinks:** Primary Hotspot Network (`secrets.h`)
  - **3 Blinks:** Hardcoded Fallback Network (`secrets.h`)

- **Long Press:** blinks quickly thrice, resetting the dynamic fallback network
