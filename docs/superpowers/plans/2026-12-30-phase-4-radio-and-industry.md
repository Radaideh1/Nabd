# Phase 4: radio and industrial links (I9)

Spec: `docs/roadmap.md`, "Radio and industrial links". Done when a sensor node
reaches a gateway through LoRa and the gateway passes the values on through MQTT.
Gauge programs: 25 (MFRC522), 26 (LoRa), 27 (TinyGPSPlus), 35 (BLE), 39 (IRremote).

Tasks, one commit each, test first:

1. LoRa: `net::Air` (distance, sensitivity, collisions, a fixed series of losses),
   modules SX1276 and SX1262 (`devices/src/lora.cpp`), `LoRa.h` and `RadioLib.h`.
2. RFID (MFRC522), GNSS (NEO-6M, a position to choose), infrared remote and receiver.
3. BLE between boards and to a phone in the simulator, over `net/`.
4. RS-485 with Modbus, and CAN (MCP2515 and TWAI).
5. Ethernet (W5500).
6. Symbols, examples (with the LoRa gateway), benchmark, documents.

Rules: libraries without Qt below `app`; our own libraries with the API of the
usual ones; a message that says why something does not arrive; the same circuit
gives the same result.
