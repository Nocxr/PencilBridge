# PencilBridge

Native Windows host and browser-based iPad drawing surface. Apple Pencil pressure and tilt use Windows Ink; finger input, gestures, window/region mapping, transparent desktop whiteboard and clipboard image markup are supported. No screen streaming or third-party runtime libraries.

## Build and run

Windows 10 1809+; CMake 3.24+, MSVC C++ toolchain, GNU Make and Ninja (default). Use `make`, `make run`, `make test` and `make install`; see [BUILDING.md](BUILDING.md). Legacy `Build.ps1` and `Run.ps1` remain supported.

The desktop displays the secure app address (HTTPS port 8765) and first-time iPad setup address (HTTP port 8764). On the iPad, open the setup URL, install the PencilBridge CA profile and enable full trust in Settings > General > About > Certificate Trust Settings. Verify the certificate against the desktop before installing it. Then open the HTTPS URL in Safari. HTTPS is retained for Safari's Screen Wake Lock API. The generated local CA is reused, and the server certificate is reused until renewal is necessary.

Select a target window, a zone, or a screen rectangle on the Windows host. The iPad pad fits the target aspect by default; disable Fit aspect for stretched mapping. Draw with Pencil; optional finger mouse/draw and gestures are available. Hover is forwarded when Safari exposes hover pointer events. Clipboard image markup and whiteboard clipping return images to Windows.

**Trusted private LAN only:** HTTPS is encryption, not client authentication. Any reachable client can take over the session and inject input or receive automatically forwarded clipboard images. Do not expose either port publicly. Automatic clipboard forwarding can be turned off on the host.

## Protocol and reliability

Text messages: `device,phase,x,y,pressure,tiltX,tiltY,pointerId`. Devices p (pen), t (mouse), g (gesture touch); phases d/m/u/c/h (down/move/up/cancel/hover). Binary messages carry images; host bounds compressed payload and decoded dimensions. Browser heartbeat displays application round-trip latency, not Pencil-to-display latency. Intermediate motion is skipped under congestion; severe backlog disconnects rather than replaying an unbounded queue. Session changes and target changes release active input.

Whiteboard ink uses an incremental cached bitmap with a bounded 250,000-segment history; resizing replays the history and Clear ink resets it. HTML, CSS and JS are embedded into the executable by CMake. The input parser is independent of Win32.

## Limitations and verification

- Windows-only host; no native iPad app required.
- Target applications need a visible usable window; elevated applications may reject input due to UIPI. Screen rectangle mode is desktop-wide.
- One active browser, no authentication/pairing, no video streaming, no Pencil Pro squeeze/barrel rotation or per-app profiles.
- Native iOS hover delivery and Windows Ink behavior need physical device verification.
- See [VALIDATION.md](VALIDATION.md) for the native acceptance checklist.
