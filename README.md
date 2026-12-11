# PencilBridge

Use an iPad and Apple Pencil as a LAN input surface for Windows. No native iPad app, screen stream, or external runtime dependencies are required.

## Start

Requires Windows 10 1809 or later, CMake 3.24+, and a Visual Studio C++ toolchain. Use GNU Make and Ninja (or select a Visual Studio generator).

```powershell
make run
```

The host opens a normal Windows window and displays its LAN address, e.g. `http://192.168.1.42:8765`. Open it in iPad Safari and select a desktop target window or screen rectangle. Legacy `Build.ps1` and `Run.ps1` also work. See [BUILDING.md](BUILDING.md).

## Windows host

The address and live connection status remain at the top. **Copy address** copies the HTTP URL as text. Choose a window from the sorted target list, then use **Focus target** if you want to bring it forward. Select a window zone or screen rectangle for a smaller mapping; **Reset mapping** returns to the full selected window. The mapping line shows its current pixel dimensions.

Whiteboard and image markup have separate control rows. **Send image to iPad** is available when an image is on the Windows clipboard and the iPad is connected. The recent Activity log records connection, clipboard, and input messages without replacing the connection indicator. The host supports Tab/Shift+Tab and scales with Windows monitor DPI.

## Features

- Windows synthetic pen input: pressure, tilt, calibrated pressure curve, hover on compatible devices.
- Finger drawing, mouse, pinch/rotation and undo/redo shortcuts.
- Absolute window, selected zone, or desktop rectangle mapping. The dashed tablet area fits the target aspect ratio by default; enable **Stretch** to use the entire pad.
- Transparent whiteboard overlay with bounded stroke history, color, size, clearing and screenshot export.
- Image clipboard markup and return; automatic image forwarding is enabled by default and can be turned off in the host.
- Browser heartbeat, reconnect, congestion handling and RTT / host processing-time readouts. These are diagnostics, not a physical Pencil-to-screen latency measurement.

## LAN-only operation

The host serves HTTP and WebSocket on port 8765. There is **no authentication or encryption**. Any reachable device can take over the session and send input; the current client may receive clipboard images. Use a trusted private LAN only, restrict the firewall to that network, and do not forward the port or expose it publicly.

HTTPS previously existed for Safari's Screen Wake Lock API. It has been removed to simplify setup. The browser attempts a best-effort keep-awake fallback; it may not work on every Safari version. If needed, use iPad Auto-Lock settings. Old PencilBridge CA certificates/profiles are not automatically removed; uninstall them manually on Windows/iPad if they are no longer needed.

## Protocol

Client text frames: `device,phase,x,y,pressure,tiltX,tiltY,pointerId`. Devices: `p` pen, `t` touch mouse, `g` gesture. Phases: `d` down, `m` move, `u` up, `c` cancel, `h` pen hover, `l` hover leave. Coordinates and pressure are normalized. Commands use `cmd,...`; PNGs use binary messages. `ping,<timestamp>` returns `pong,<timestamp>,<last dispatch microseconds>`. Server state frames convey mapping dimensions and whiteboard mode.

Only one browser session controls the host at a time. The server bounds concurrent connections, message sizes, and pending outgoing clipboard images. Selected targets must remain visible; Windows input injection may be blocked by target elevation/UIPI. Screen streaming and per-app profiles are not implemented.

## Source layout

- `src/main.cpp`: native host, network/session handling, input and whiteboard UI.
- `src/input_protocol.*`: standalone input parser.
- `src/clipboard_codec.*`: scoped WIC/COM image conversion.
- `web/`: HTML, CSS, JavaScript embedded at CMake configure time; no runtime asset directory.
- `tests/input_protocol.cpp`: focused parser regression checks.
