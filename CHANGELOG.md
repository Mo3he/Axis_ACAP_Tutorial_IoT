# Changelog

## 1.0.1

- Lessons 2 to 4 (1.0.1): a late "connection lost" report from a replaced MQTT client no longer drops the new connection. Lessons 3 and 4 log a clear error instead of crashing when `DeviceName` can't be put in JSON.
- Lesson 5 (1.0.1): a slow client can no longer hold up the app (5 s timeout), a wrong method gets `405 Method Not Allowed`, query strings are ignored, and the event stream sends a keepalive comment every 15 s.
- Lesson 1 explains retained messages with a fresh subscription, and warns that plain MQTT is unencrypted; lesson 4 warns who can send commands; lesson 3 helps when Home Assistant can't reach the broker.
- Log samples use the same broker address as the commands. Found by an independent review.

## 1.0.0

- IoT lessons 1 to 5: events published by the camera's own MQTT client, an MQTT client of your own with Eclipse Paho, Home Assistant discovery with Jansson, commands from Home Assistant to camera events and settings, and a REST API with a live Server-Sent Events dashboard.
- Every `cam.sh` command in the lessons has its `curl` request next to it, and the broker and Home Assistant run in Docker or Podman.
- `tools/devtest.sh` checks every lesson on real cameras, with a test broker, before a release.
