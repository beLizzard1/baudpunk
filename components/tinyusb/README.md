Vendoring upstream TinyUSB
==========================

This project prefers to use upstream TinyUSB directly (https://github.com/hathach/tinyusb).

To vendor TinyUSB into this repo, do one of the following from the repository root:

- Option A: Clone into components/tinyusb as a submodule

```bash
git submodule add https://github.com/hathach/tinyusb.git components/tinyusb
git submodule update --init --recursive
```

- Option B: Clone directly (no submodule)

```bash
git clone https://github.com/hathach/tinyusb.git components/tinyusb/src
```

After vendoring, make sure to provide a project `tusb_config.h` under
`components/tinyusb/include/tusb_config.h` (a sample is provided).

Build the project with usual IDF commands (set the target first if necessary):

```bash
idf.py set-target esp32s3
idf.py menuconfig
idf.py build
```
