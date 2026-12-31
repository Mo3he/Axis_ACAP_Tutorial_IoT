# Changelog

## Unreleased

- All lessons (Events 1.0.2, MQTT 1.0.4, Home Assistant 1.0.4, Commands 1.0.4, REST API 1.0.3) and the exercises: changing settings shortly after each other could make the app, and the request that changed them, stand still for 20 seconds or more. The app asked the camera for its settings while the camera was sending it the next change. It now keeps the values the camera sends.
- Lessons 1, 3 and 4 say too what to do when a setting changed right after a start doesn't reach the app: restart it.
- Lessons 1 and 4 (Events 1.0.2, Commands 1.0.4): the apps stop about 4 seconds sooner. They no longer undeclare their events at stop, which waits 2 seconds for each one.
- Lesson 2 says what to do when the first setting changes don't reach the app: restart it.
- Lessons 2 and 5 have a fill-in-the-TODO exercise (*Build it yourself*): the lesson's app with six pieces taken out, each with a hint, and `check.sh`, which shows where your files differ from the lesson's. Made by `tools/exercises.mjs`, as in the Foundations track.

## 1.0.3

- Lesson apps in this release: Events 1.0.1, MQTT 1.0.3, Home Assistant 1.0.3, Commands 1.0.3, REST API 1.0.2.
- The lesson apps declare AXIS OS 11.11 as their minimum (`compatibleOsVersions`), as the README already said; they declared 12.10.68. AXIS OS before 12.10 ignores the field.
- Lessons 1 to 5: a setting change no longer takes 20 seconds or more to answer. The apps read their settings while the camera was still reporting the changes, which blocked both until a timeout; they now wait 300 ms first, as in [Foundations lesson 2](https://axis.mohome.net/Axis_ACAP_Tutorials/02-parameters/). Found by the device tests.
- Lessons 3 and 4: the discovery message gives Home Assistant the app's real version (1.0.3) as `sw_version`; it said 1.0.1. Found by the device tests.
- Lessons 2 to 4: a broker that refuses the login is logged as `not authorized (check Username and Password)`, as the troubleshooting says. The apps now connect with MQTT 3.1.1 only; by default Paho retried with MQTT 3.1 and then reported only that the connection failed. Found by the device tests.

## 1.0.2

- Lessons 2 to 4 (1.0.2): the package's `LICENSE`, which the camera shows, now also has Eclipse Paho's notice and license, with where its source is. Before, they were a separate file that the camera didn't show.

## Documentation updates, AXIS OS 11, December 2026

- The lessons now support AXIS OS 11.11 up to 13, tested on an AXIS P1467-LE (ARTPEC-8) with AXIS OS 11.11. The "what you need" lists and the tested cameras say so.

## AI assistants, December 2026

- Every lesson ends with a new *Build it with AI* section: prompts to understand the app, change it (one of the *Try it yourself* exercises) and debug it, and what to check. Each *change* prompt was run with GitHub Copilot, built, and tested on a camera; the sections say what we saw, including the assistant's mistakes.
- New `AGENTS.md` tells AI assistants how the lessons build and run, where the real APIs are, and to keep changes small. `tools/sdk-headers.sh` copies the SDK's header files into `.sdk/` for code completion, and `.vscode/` has tasks to build, install, start and read the log. [Foundations lesson 6](https://axis.mohome.net/Axis_ACAP_Tutorials/06-ai/) explains them.

## 1.0.1

- Lessons 2 to 4 (1.0.1): a late "connection lost" report from a replaced MQTT client no longer drops the new connection. Lessons 3 and 4 log a clear error instead of crashing when `DeviceName` can't be put in JSON.
- Lesson 5 (1.0.1): a slow client can no longer hold up the app (5 s timeout), a wrong method gets `405 Method Not Allowed`, query strings are ignored, and the event stream sends a keepalive comment every 15 s.
- Lesson 1 explains retained messages with a fresh subscription, and warns that plain MQTT is unencrypted; lesson 4 warns who can send commands; lesson 3 helps when Home Assistant can't reach the broker.
- Log samples use the same broker address as the commands. Found by an independent review.

## 1.0.0

- IoT lessons 1 to 5: events published by the camera's own MQTT client, an MQTT client of your own with Eclipse Paho, Home Assistant discovery with Jansson, commands from Home Assistant to camera events and settings, and a REST API with a live Server-Sent Events dashboard.
- Every `cam.sh` command in the lessons has its `curl` request next to it, and the broker and Home Assistant run in Docker or Podman.
- `tools/devtest.sh` checks every lesson on real cameras, with a test broker, before a release.
