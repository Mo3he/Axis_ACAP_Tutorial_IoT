# Third-party notices

The lesson packages (`.eap`) contain code from this repository and, in lessons 2 to 4, the Eclipse Paho MQTT C library. They link at run time against libraries that are part of AXIS OS (GLib, GIO, Jansson, axevent, axparameter), which are not distributed here.

## Linked into the packages of lessons 2 to 4

Downloaded by each lesson's `Dockerfile` at a pinned version, built from source and linked statically. Its notice and license are added to the package's `LICENSE`, which the camera shows.

| Component | License |
| --- | --- |
| [Eclipse Paho MQTT C](https://github.com/eclipse-paho/paho.mqtt.c) 1.3.16 | Eclipse Distribution License 1.0 (BSD 3-Clause style); also available under the Eclipse Public License 2.0 |

## Used to build the lessons

| Component | License | Use |
| --- | --- | --- |
| [AXIS ACAP Native SDK](https://github.com/AxisCommunications/acap-native-sdk) container image | Axis license terms | Compiler, libraries and `acap-build`, downloaded at build time |
| [CMake](https://cmake.org/), from Ubuntu | BSD 3-Clause | Builds Paho, installed in the build container |

## Run by the reader, not distributed

| Component | License |
| --- | --- |
| [Eclipse Mosquitto](https://mosquitto.org/) (`eclipse-mosquitto` image) | Eclipse Public License 2.0 / Eclipse Distribution License 1.0 |
| [Home Assistant](https://www.home-assistant.io/) (`home-assistant` image) | Apache-2.0 |

## Used to build the website (development only, not distributed)

| Component | License |
| --- | --- |
| [marked](https://github.com/markedjs/marked) | MIT |
| [Playwright](https://github.com/microsoft/playwright) | Apache-2.0 |
| [sharp](https://github.com/lovell/sharp) | Apache-2.0 |

## References

The lesson code was written for this tutorial. The MQTT discovery messages follow the [Home Assistant MQTT documentation](https://www.home-assistant.io/integrations/mqtt/), and the third-party library build follows the [ACAP Native SDK examples](https://github.com/AxisCommunications/acap-native-sdk-examples) (Apache-2.0).
