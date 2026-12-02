# Changelog

## 1.0.0

- IoT lessons 1 to 5: events published by the camera's own MQTT client, an MQTT client of your own with Eclipse Paho, Home Assistant discovery with Jansson, commands from Home Assistant to camera events and settings, and a REST API with a live Server-Sent Events dashboard.
- Every `cam.sh` command in the lessons has its `curl` request next to it, and the broker and Home Assistant run in Docker or Podman.
- `tools/devtest.sh` checks every lesson on real cameras, with a test broker, before a release.
