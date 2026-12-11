# Native acceptance (not run in GHCM)

1. On Windows, run `make`, `make test`, then `make run`. Confirm visible host, HTTPS URL and setup URL. Close and restart; verify unchanged certificate thumbprint when the LAN IP is unchanged. Exercise installed launcher after `make install`; do not overwrite an unmanaged launcher.
2. Open Safari on iPad; install and trust the local CA if needed. Confirm Keep awake and actual screen wake lock. Connect and idle for at least a minute; verify heartbeat RTT. Reconnect after changing Wi-Fi and after backgrounding Safari.
3. Select a drawing app; draw long/short strokes, pressure/tilt, tap, hover (if available), undo/redo, finger mouse/draw, zoom/rotate. Test a rectangular target, Fit aspect on/off, portrait/landscape and mixed-DPI monitors. Close/minimize/change target mid-stroke, switch whiteboard mode, disconnect mid-stroke; confirm no stuck buttons or contact.
4. Draw continuously on the transparent whiteboard, change color/width, tap single points, resize and move target, clear and clip. Watch input responsiveness and GDI handle count. No freezes; compare initial and long-session drawing cost.
5. Copy an image from Windows, annotate on iPad, send back, paste in Windows; test large images and invalid/oversized files. While receiving image data, verify host remains responsive. PNG encoding/decoding still runs on UI thread, so large image processing can cause short stalls.
6. Connect/disconnect repeatedly, open multiple browser tabs, test takeover, close host while connections are idle and while sending an image; inspect resource count and release behavior. Verify eight-connection cap and timeout under a stalled client. No public network exposure.
7. Simulate slow Wi-Fi and verify backlog sampling, reconnect recovery and RTT; RTT is not one-way pen latency. Use a high-speed camera or instrumentation in the target app for actual input-to-pixel latency.

No Windows build, PowerShell runtime execution, device verification or network testing was performed through GHCM. Source changes and JavaScript syntax checking are not evidence of native acceptance.
