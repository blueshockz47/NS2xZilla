# NS2xZilla 1.0.3 USB R8
Built from Glass R2, using the NS2xUSBDirect v0.5.0-RC1 transfer engine with its ISC notices. Includes USB 2 and SuperSpeed registration via the Ounce SDK path only, the 4 MiB baseline for USB 2 and reads to PC, and aligned 8 MiB receive/write buffering for eligible SuperSpeed uploads. This is a standalone test, not a replacement release for either application.
R8 shows **Turn off FTP to use USBDirect** directly in Settings while FTP owns the SD card. The warning clears when FTP stops.

R7 adds a lightning bolt inside the battery when the Switch reports charging power.

R6 puts the confirmed safe-eject notice in the top header so the FTP footer can show its normal status. The FTP button label is simply **FTP**; its controls are unchanged.

R5 is manual and starts with USBDirect off every launch. Open **R3 (right stick click) → Settings → USBDirect** and press **A** to enable it. USBDirect can stay on while you leave Settings; the header shows the green **Bottom USB Connected** badge only during an active Windows file-transfer session. There is no disconnected badge at the top. To disable, turn it off in Settings or press **−** in the browser. Wait for **Safe to unplug USB**. Turn USBDirect back on in Settings to reconnect without restarting NS2xZilla; if Explorer still shows the old view, open the device again under **This PC**.

R4 introduced the ability to press **−** in the file browser to safely eject Bottom USB. Finish the copy in Windows first; it may queue more than one file. NS2xZilla refuses eject during an MTP transaction or a reserved upload, including while an upload is still flushing or finishing. Wait for **Safe to unplug USB** before removing the cable. The app closes the USB service and remains off after eject until enabled again. When USB is inactive, **−** still opens FTP.

R3 labels the bottom USB port explicitly and widens the badge in both orientations. No transfer or port-detection behavior changed.
R2 removes the browser date/time, aligns USB and battery on the same row, and keeps SD capacity readable in List view. File timestamps inside folders and the USB transfer engine are unchanged.

With USBDirect enabled, attach a trusted PC and open **This PC > NS2xZilla > SD Card**. No companion PC program is required on Windows. The label becomes green only once the PC opens a file-transfer session. A charge-only cable does not create a file-transfer session.

FTP and USB cannot own the SD card at the same time. Stop FTP first. While Windows owns the session, NS2xZilla displays the cached list and pauses local file operations. Finish or cancel the copy from Windows, then use **−** and wait for confirmation; NS2xZilla refreshes its list when the session ends. Do not remove the SD card or put the console to sleep mid-transfer. Plug only into computers you trust, as this exposes the SD card for read/write.

The live popup shows per-file direction, filename, bytes, percentage, throughput and estimated remaining time as data becomes available. Unknown totals omit percentage/ETA; a 100% upload may still be flushing to SD. Cancel from the PC, not by unplugging mid-write.

## Verification
- Native: `make -f switch2/Makefile -j8 DEVKITPRO=/path/to/devkitpro`.
- Host: `bash tools/test_glass.sh` (typography, viewport, lease contention, label progress math, and repeated USB worker reconnects); `make -C tests/usb test` (ASan/UBSan, leak checker disabled for the tool sandbox: both link-size classes, cancelled-upload cleanup/reconnect/retry, session arbitration and safe eject during pending/active uploads on USB 2 and SuperSpeed).
- Preview: `DEVKITPRO=/path/to/devkitpro python3 tools/render_glass_preview.py previews`. Output uses simulated transfer values.
- Switch 2 hardware enumeration, sustained throughput and display timing have not been verified by this build.
