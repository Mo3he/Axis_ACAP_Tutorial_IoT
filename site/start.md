---
title: IoT and integrations
---

## What you'll build

Five small apps that connect the camera to the rest of your systems:

1. **Events over MQTT.** The camera's own MQTT client publishes your app's events to a broker on your computer.
2. **Your own MQTT client.** Your app sends its own JSON messages, with a library you build for the camera.
3. **Home Assistant.** The camera and its sensors appear in Home Assistant by themselves.
4. **Commands.** A switch, a button and a number in Home Assistant control the camera.
5. **REST API and live dashboard.** The camera answers HTTP requests, and streams its readings to a page that updates live.

Every app works with the same data, the camera's temperature, CPU load and memory, so you can compare the ways of sending it.

## Before you start

Do [Foundations lessons](https://axis.mohome.net/Axis_ACAP_Tutorials/) 0 to 3 first (lesson 5, debugging, and lesson 6, coding with an AI assistant, are recommended too). This track uses the same computer setup, `build.sh`, `cam.sh` and `camera.env`, and builds on settings and events. Lesson 5 also builds on Foundations lesson 4, the web page.

The broker and Home Assistant run in Docker or Podman on your computer, next to the build tools. If you already run them, you can use yours instead.

Any Axis device with AXIS OS 11.11 up to 13 works. If your camera only accepts HTTPS, as new AXIS OS 13 cameras do, use `https://` and `-k` in the `curl` commands, as [Foundations lesson 0](https://axis.mohome.net/Axis_ACAP_Tutorials/00-setup/) explains.

## Try it first

Every lesson in this track is also published as a **signed, ready-to-install package** on the [releases page](https://github.com/Mo3he/Axis_ACAP_Tutorial_IoT/releases). Install one from the camera's web interface (**Apps -> Add app**) to see what the lesson does before you build it yourself. Signed packages install on AXIS OS 12 and 13 without Developer Mode. Before you install your own build of the same lesson, remove the signed one (**Apps -> (app menu) -> Delete**): the two have different vendor IDs, and the camera won't replace one with the other (`Error: 27`).

## MQTT or HTTP?

| | MQTT (lessons 1 to 4) | REST API (lesson 5) |
| --- | --- | --- |
| Who starts | The camera connects to a broker, and publishes when it has news | A client asks the camera |
| Good for | Many devices reporting to one place; home automation | Scripts, other servers, a web page |
| Needs | A broker | Nothing extra: the camera serves it |
| Live updates | Built in: subscribers get every message | With a stream, Server-Sent Events |
