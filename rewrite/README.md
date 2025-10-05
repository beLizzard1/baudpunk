# baudpunk rewrite

This folder contains a clean rewrite scaffold for the Baudpunk project that
uses upstream TinyUSB directly instead of the espressif-managed component.

Quick notes:

- Place the upstream TinyUSB repository into `rewrite/baudpunk-rewrite/components/tinyusb`.
  You can fetch it with git submodule or by cloning `https://github.com/hathach/tinyusb.git`.
- Ensure the `tusb_config.h` and `tusb` include paths are available. The example
  `main.c` expects `tusb.h` on the include path.
- Build with standard IDF commands from the rewrite directory:

```bash
cd rewrite/baudpunk-rewrite
idf.py set-target esp32s3
idf.py menuconfig   # configure toolchain, flash port
idf.py build
idf.py -p /dev/ttyUSB0 flash monitor
```

This scaffold is intentionally minimal. It demonstrates integrating upstream
TinyUSB. I'll prepare an example `components/tinyusb/CMakeLists.txt` and a
sample `tusb_config.h` next if you want me to vendor TinyUSB into this repo
and wire it into CMake.
