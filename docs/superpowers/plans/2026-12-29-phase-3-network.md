# Phase 3: the network inside the simulator. Implementation Plan

**Goal:** boards exchange values through Wi-Fi, HTTP, MQTT and ESP-NOW, and a dashboard shows them and sends one back. Gauge: 38 of 44.

**Spec:** phase 3 of [the road map](../../roadmap.md). Done by one session, task after task, each with its tests and a commit of its own.

## Global constraints

- Nothing leaves the computer: no socket of the operating system, no Qt Network.
- `net/` is pure C++20 and knows no other library. `mcu` knows only an interface, `mcu::Radio`. `io` brings both together.
- The same circuit gives the same result, however the time is cut into slices. No waiting without an end, no endless memory.
- A failure tells its reason in the Board panel in plain words.
- No new dependency. No test is weakened.

## How it works

- **Time.** What a board does reaches another one after at least 1 ms (`net::kLeast`). `Boards::run` lets no board pass an event of the network that is not
  done yet. Boards stay 5 µs apart, whether they share a wire or not. Measured: four boards that never wait take 230 ms for each second, and 148 ms
  if they may be 1 ms apart. That third is not worth pins that change up to 1 ms too early or too late for the rest of the circuit.
- **`net::Network`** has routers, hosts (a board, a server, the computer with the dashboard and the browser), connections with bytes in order, ESP-NOW
  frames, and events in the order of time, host and number. A server is a `net::Service` that gets the bytes at the time they arrive.
- **Real protocols.** MQTT 3.1.1 and HTTP/1.1 go over the connections byte by byte. The Arduino libraries of our own write them, `net::Broker` and
  `net::WebServer` read them.
- **Parts** without pins: router (name, password, slider for the signal, internet for the time), MQTT broker and web server (name, switch), and for the
  dashboard value, gauge, switch, slider and curve, each with its topic. Texts lie in `Component::texts`, `formatVersion` 5.
- **App.** A dialog for the texts, a Network panel with all that was sent and a small browser.

## Tasks

- [x] **1. `net/`**: routers, joining (wrong password, unknown name, weak signal, router gone), addresses, connections, names, own access point, ESP-NOW, time server.
- [x] **2. Interpreter:** `mcu::Radio`, texts `R"x(...)x"`, `Serial.print` of an address and of a time; `WiFi.h`, `time.h`, `esp_now.h`, `ESPmDNS.h`.
- [x] **3. `io`:** `Component::texts`, the parts, boards with the network.
- [x] **4. HTTP:** `net::WebServer`, `HTTPClient.h`, `WebServer.h`, `ArduinoJson.h`.
- [x] **5. MQTT:** `net::Broker` with retained messages, QoS 0 and 1, last will, wildcards; `PubSubClient.h`; dashboard.
- [x] **6. App:** symbols, dialog, network tab, browser.
- [x] **7. Examples, speed, documents.** Gauge at 38.
- [x] **8. End.** All tests in Release and Debug.

## Review focus

- A program that never calls `handleClient()` or `loop()`: the other side gives up after its time, nothing hangs.
- The router, broker or page changes while boards run; the board is reset in the middle of a connection.
- Two boards with the same MQTT client id: the broker throws the older one out, as a real one does, and the reason is told.
- A message larger than the buffer of PubSubClient (256 bytes): `publish()` gives false, and the reason is told.
- A page or topic with letters outside of ASCII, or a request that never ends.
