# Glass and USBDirect update

This source snapshot matches the NS2xZilla USB R8 test build. The public release and tag are created separately after the maintainer chooses an unused version. The current public stable download remains unchanged.

## What's new
- Liquid Glass interface with crisp Noto Sans text, updated list/grid layouts, and redesigned dialogs.
- Better list highlight visibility and separated folder and selection icons.
- USBDirect integrated for trusted USB file transfers, off by default at launch.
- Bottom USB status, copy progress, live transfer rate, and an ETA when available.
- Safe USB eject and re-enable from Settings without restarting. The battery icon displays a lightning bolt when external power is detected.

## USB quick start
1. Stop FTP first. The two modes cannot access the SD card at the same time.
2. Click the right stick (R3), select USBDirect, and press A to turn it on.
3. Connect the Switch 2 bottom USB-C port to the PC and open **This PC > NS2xZilla > SD Card**.
4. After the PC finishes copying, press Minus or turn USBDirect off. Unplug only after **Safe to unplug USB** appears. To reconnect, turn USBDirect on again in Settings.
5. For SuperSpeed, use a compatible PC port and data cable. Actual speed depends on storage and the negotiated link.

## Build and verification
```sh
make -f switch2/Makefile -j8
bash tools/test_glass.sh
make -C tests/usb test
```

Native output: `build/switch2/NS2xZilla.nro`. Keep the app's config and other data when replacing the NRO. See [USB testing and developer notes](USB-TEST.md) and [licenses](switch2/third_party/usbdirect/).
