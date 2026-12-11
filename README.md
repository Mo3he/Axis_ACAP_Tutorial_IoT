# ACAP Tutorials: IoT and integrations

[![Build](https://github.com/Mo3he/Axis_ACAP_Tutorial_IoT/actions/workflows/build.yml/badge.svg)](https://github.com/Mo3he/Axis_ACAP_Tutorial_IoT/actions/workflows/build.yml)
[![License](https://img.shields.io/github/license/Mo3he/Axis_ACAP_Tutorial_IoT?style=flat)](LICENSE)
[![Super-Linter](https://github.com/Mo3he/Axis_ACAP_Tutorial_IoT/actions/workflows/super-linter.yml/badge.svg)](https://github.com/Mo3he/Axis_ACAP_Tutorial_IoT/actions/workflows/super-linter.yml)
[![Sponsor](https://img.shields.io/badge/Sponsor%20My%20Work-EA4AAA?style=flat&logo=github&logoColor=white)](https://github.com/sponsors/Mo3he)
[![Buy Me A Coffee](https://img.shields.io/badge/Buy%20Me%20A%20Coffee-FFDD00?style=flat&logo=buy-me-a-coffee&logoColor=black)](https://www.buymeacoffee.com/mo3he)

Hands-on tutorials for connecting Axis devices to the rest of your systems with [ACAP](https://developer.axis.com/acap/): MQTT, Home Assistant, commands back to the camera, and your own REST API with a live dashboard. Every lesson is a small app in C.

**[Read the tutorials](https://axis.mohome.net/Axis_ACAP_Tutorial_IoT/)**

-----
> **Disclaimer:** Independent, community-developed tutorials. Not an official
> Axis product and not affiliated with, endorsed by, or supported by Axis
> Communications AB. Use at your own risk.

## Overview

This is the IoT and integrations track of the [ACAP tutorials](https://github.com/Mo3he/Axis_ACAP_Tutorials). Do the Foundations lessons there first: this track uses the same setup, `build.sh`, `cam.sh` and `camera.env`.

| Lesson | You learn to |
| --- | --- |
| [1. Events over MQTT](lessons/01-events-mqtt/README.md) | Run a broker, and let the camera's built-in MQTT client publish your app's events |
| [2. Your own MQTT client](lessons/02-mqtt-client/README.md) | Build the Eclipse Paho library for the camera, and publish your own topics and JSON |
| [3. Home Assistant](lessons/03-home-assistant/README.md) | Make the camera appear in Home Assistant with MQTT discovery; build JSON with Jansson |
| [4. Commands from Home Assistant](lessons/04-commands/README.md) | Subscribe to commands, and turn them into camera events and settings |
| [5. REST API and live dashboard](lessons/05-rest-api/README.md) | Serve a REST API, stream readings with Server-Sent Events, and show them live |

## Compatibility

| | |
| --- | --- |
| AXIS OS | 11.11 up to 13. AXIS OS 13 needs [Developer Mode](https://axis.mohome.net/Axis_ACAP_Tutorials/00-setup/) for apps you build yourself. |
| Devices | Any Axis device. |
| Architectures | `aarch64` (default) and `armv7hf` (`ARCH=armv7hf ./build.sh`). Every release includes `armv7hf` packages, but every camera in "Tested on" is `aarch64`. |
| Tested on | AXIS P3288-LV (ARTPEC-9) with AXIS OS 12.11, AXIS M3098-LV (Ambarella CV75) with AXIS OS 13.0, HTTPS only and Developer Mode, and AXIS P1465-LE (ARTPEC-8) with AXIS OS 11.11 (all but the broker connection, which that test network couldn't reach); with Mosquitto 2.1 and Home Assistant 2026.11. |
| Your computer | Windows 10/11 (WSL 2), Linux, macOS (Intel and Apple silicon), with Docker or Podman, which also run the broker and Home Assistant |

## Installation

Set up your computer and camera with [Foundations lesson 0](https://axis.mohome.net/Axis_ACAP_Tutorials/00-setup/), then build any lesson:

```sh
cd ~/acap
git clone https://github.com/Mo3he/Axis_ACAP_Tutorial_IoT.git
cd Axis_ACAP_Tutorial_IoT/lessons/01-events-mqtt
./build.sh
cam.sh install build/IoT_1_Events_1_0_1_aarch64.eap
cam.sh start iot_events
```

Signed, ready-to-install packages of every lesson are published on the [releases page](https://github.com/Mo3he/Axis_ACAP_Tutorial_IoT/releases).

### With an AI assistant

The repository is set up for VS Code and AI coding assistants such as GitHub Copilot: [`AGENTS.md`](AGENTS.md) tells an assistant how the lessons build and run, `tools/sdk-headers.sh` copies the SDK's header files into `.sdk/` for code completion, and `.vscode/` has tasks to build, install and read the log. Every lesson ends with a *Build it with AI* section. [Foundations lesson 6](https://axis.mohome.net/Axis_ACAP_Tutorials/06-ai/) explains it all; run `tools/sdk-headers.sh` once in this repository too.

## Configuration

Each lesson app is configured through its settings in the camera's web interface (**Apps -> (app) -> Settings**) or with `cam.sh set`: the broker's address and login, the topic prefix, how often to send. The lesson pages describe every setting. The tools read the same environment variables as in the [Foundations repository](https://github.com/Mo3he/Axis_ACAP_Tutorials#configuration).

## Ports & security

- Lessons 1 to 4 open **no network ports**. Lessons 2 to 4 connect **out** to the MQTT broker in their settings; lesson 1 uses the camera's own MQTT client.
- Lesson 5 listens on `127.0.0.1:2305` only. The camera's reverse proxy forwards `/local/iot_api/api/` to it after an administrator has logged in.
- The broker password is kept in a setting of the type `password`, which the camera never shows.
- The lessons use plain MQTT on port 1883, which is **not encrypted**: the password and messages cross the network as they are. Use it on a network you trust, and use MQTT over TLS (port 8883) elsewhere; lesson 2 shows where to start.
- All apps run as the camera's unprivileged app user, never as root.

## How it works

```text
Axis_ACAP_Tutorial_IoT/
├── build-all.sh          maintainers: build every lesson into ./out (releases, CI)
├── lessons/NN-name/      one self-contained app per lesson
│   ├── README.md         the lesson text (also rendered on the website)
│   ├── build.sh          builds this lesson into ./build (identical in every lesson)
│   ├── Dockerfile        builds the app (lessons 2 to 4 also build Eclipse Paho MQTT C)
│   ├── app/              manifest.json, LICENSE, Makefile, C code (lesson 5: html/ too)
│   └── images/           SVG diagrams and WebP images used by the lesson
├── tools/
│   ├── cam.sh            install, start, stop, logs and settings over VAPIX
│   ├── devtest.sh        installs every lesson on real cameras and checks it works
│   ├── sdk-headers.sh    copies the SDK's header files into .sdk/ for code completion
│   ├── exercises.mjs     makes each lesson's exercise folder from the lesson's code
│   └── build-site.mjs    builds the website in docs/ from the lesson READMEs
├── site/                 website config, start page and styles
└── docs/                 the generated website (served at axis.mohome.net)
```

## Build from source

```sh
lessons/02-mqtt-client/build.sh              # one lesson, into lessons/02-mqtt-client/build
./build-all.sh                               # every lesson, both architectures, into ./out
RUNTIME=podman ./build-all.sh                # force Podman
```

### Website

```sh
npm ci
npm run site
```

Commit the regenerated `docs/` together with the change.

### Releases

```sh
VENDOR='<maintainer vendor>' VENDOR_ID=<maintainer vendorId> ./build-all.sh
BROKER='user:password@broker-address' tools/devtest.sh out 'user:password@camera1'
```

`BROKER` is an MQTT broker the cameras can reach, for lessons 2 to 4. The packages and `out/device-tests.json` go on a draft GitHub release, which the maintainer's signing tools sign and publish. See [CONTRIBUTING.md](CONTRIBUTING.md) to add a lesson.

## Links

- Tutorials website: <https://axis.mohome.net/Axis_ACAP_Tutorial_IoT/>
- Foundations: <https://axis.mohome.net/Axis_ACAP_Tutorials/>
- ACAP documentation: <https://developer.axis.com/acap/>
- ACAP Native SDK examples: <https://github.com/AxisCommunications/acap-native-sdk-examples>
- More Axis projects: <https://axis.mohome.net/>
- Axis Communications: <https://www.axis.com/>

## License

The code and text in this repository are licensed under BSD 3-Clause (see [LICENSE](LICENSE)). Lessons 2 to 4 link Eclipse Paho MQTT C, under the Eclipse Distribution License 1.0, downloaded at build time. See [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
