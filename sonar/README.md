# Front sonar reader

This ESP32-S3 reads two HC-SR04 modules. It uses its own USB serial connection to the [Pi](../pi/README.md). The [drive relay](../esp32/README.md) runs on a separate ESP32.

| ID looking forward | Trigger | Echo to S3 |
|---|---|---|
| 0 · left | GPIO 4 | GPIO 5 |
| 1 · right | GPIO 6 | GPIO 7 |

The build assumes an ESP32-S3-DevKitC-1 with a USB-to-UART bridge. Use the module's rated supply, common ground and a **3.3 V output buffer** on each Echo line that accepts both 3.3 V and 5 V inputs. Keep idle inputs low. Never put a 5 V Echo directly on the S3. [HC-SR04 logic levels](https://learn.adafruit.com/ultrasonic-sonar-distance-sensors/pinouts)

## PlatformIO

From the repository root, the first two commands run locally. The last one writes only to the explicitly selected reader.

```sh
pio test -d sonar -e native
pio run -d sonar -e sonar_s3
pio run -d sonar -e sonar_s3 -t upload --upload-port "${SONAR_PORT:?S3 reader port required}"
```

## What the Pi receives

The [serial format](../shared/serial_record.h) uses 115200 baud. After a role and session handshake, each `read` identifies one sensor. The reader spaces triggers at least 40 ms apart and at least 80 ms apart on the same module. It gives the entire transaction 45 ms from the trigger. A late echo can delay the next trigger.

| Reply | Meaning |
|---|---|
| `DISTANCE` | A pulse corresponding to 2 cm through 4 m at 343 m/s |
| `NO_ECHO` | A completed 37–39 ms pulse, the assumed no-return signature |
| `FAULT` | Busy at trigger, missing edge, expired deadline or another width |

The no-return signature and pin mapping are provisional for the purchased modules. An electrically valid pulse cannot prove a working transducer. The Pi checks each raw result immediately and also filters each sensor separately. To extend the reader, add an entry in [the pin table](src/main.cpp). The Pi currently requires exactly the front pair. More sensors also change placement, scheduling and timeout assumptions.
