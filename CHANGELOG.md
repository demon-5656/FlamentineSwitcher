# Changelog

## 0.1.3

- Add an optional **Use RFID reader** checkbox (Russian UI: «Использовать считыватель RFID»), disabled by default for new configurations.
- Read Sphinx Reader EH Wiegand-26 cards through the installed vendor library and type FAC03 + CARD05 into the focused field, without Enter or clipboard changes.
- Manage one reader helper with readiness checks, duplicate-scan suppression, stop-on-disable and visible failure status. Card identifiers are not logged or passed in process arguments.
- Package the Python helper and document optional dependencies. The proprietary Sphinx library is not redistributed.
- Include previously accumulated KDE autostart launcher improvements.

Verification: release build and seven CTest suites pass; real reader open/close and isolated synthetic X11 insertion were verified. Physical-card-to-Wayland-field insertion and card-number matching still require a user hardware test. Do not run the reader simultaneously in Flamentine and the native access-control application.
