---
title: Home Assistant
summary: Make the camera and its sensors appear in Home Assistant by themselves, with MQTT discovery, and build the messages with the Jansson JSON library.
time: 45 to 90 minutes
needs: Lesson 2
code: yes
---

# Lesson 3: Home Assistant

## What you'll learn

- How **MQTT discovery** lets a device describe itself, so it appears in Home Assistant without any setup there
- How to build JSON in C with **Jansson**, which is part of AXIS OS
- How Home Assistant shows a device as **available** or **unavailable**, from the status topic of lesson 2

## The idea

[Home Assistant](https://www.home-assistant.io/) is a popular open-source home automation system. It talks MQTT, and it listens for **discovery messages**: a device publishes one retained message under `homeassistant/`, which says "I am this device, I have these sensors, and here is where their values are". Home Assistant creates the device and its sensors from it.

The app is lesson 2's, with one new message. When it connects, it publishes:

```text
homeassistant/device/accc8e012345/config
```

`accc8e012345` stands for the camera's network (MAC) address, which never changes, so Home Assistant recognizes the camera after a restart. The message describes three sensors, and tells Home Assistant to take their values from `camera1/readings`, and whether the camera is online from `camera1/status`.

![Your app iot_ha on the camera publishes three things to the broker on your computer: first a retained discovery message under homeassistant/, then online on camera1/status, then the readings on camera1/readings every IntervalSeconds. The broker passes them on to Home Assistant, which creates the device Axis camera with three sensors.](images/how-it-works.webp)

## Run Home Assistant

If you already use Home Assistant with an MQTT broker, skip to the next step, and use that broker. Home Assistant must be recent enough to take one discovery message for a whole device (device-based MQTT discovery).

Otherwise, run Home Assistant next to your broker, in a container:

```sh
mkdir -p ~/acap/homeassistant
docker run -d --name homeassistant -p 8123:8123 -v ~/acap/homeassistant:/config \
  -e TZ=Europe/Stockholm ghcr.io/home-assistant/home-assistant:stable
```

- `-p 8123:8123` makes its web page reachable on port 8123 of your computer.
- `-v` keeps its settings in `~/acap/homeassistant`, so they survive a restart.
- `TZ` is your time zone, such as `America/New_York`.

The image takes about 4 GB of disk space. When it runs, open `http://localhost:8123` in your browser, create an account, and follow the setup. You can skip the optional integrations it offers; you only need the MQTT one. Then connect it to the broker:

1. Go to **Settings -> Devices & services**, click **Add integration**, and choose **MQTT**.
2. As **Broker**, enter your computer's address from lesson 1 (not `localhost`: inside its container, that's the container itself). **Port** `1883`, **Username** `camera`, **Password** `camera-pass`, then **Submit**.

## Build, install and run

If you opened a new terminal, load `camera.env` first. Then stop lesson 2's app, move to this lesson's folder, and build, install and start the app:

<!-- tabs:install -->
### cam.sh

```sh
cam.sh stop iot_mqtt
cd ~/acap/Axis_ACAP_Tutorial_IoT/lessons/03-home-assistant
./build.sh
cam.sh install build/IoT_3_Home_Assistant_1_0_4_aarch64.eap
cam.sh start iot_ha
cam.sh set iot_ha Username camera
cam.sh set iot_ha Password camera-pass
cam.sh set iot_ha BrokerHost 192.168.1.20
cam.sh logs iot_ha
```

### curl

```sh
curl --anyauth -u "$CAM_USER:$CAM_PASS" \
  "http://$CAM/axis-cgi/applications/control.cgi?action=stop&package=iot_mqtt"
cd ~/acap/Axis_ACAP_Tutorial_IoT/lessons/03-home-assistant
./build.sh
curl --anyauth -u "$CAM_USER:$CAM_PASS" -F packfil=@build/IoT_3_Home_Assistant_1_0_4_aarch64.eap \
  "http://$CAM/axis-cgi/applications/upload.cgi"
curl --anyauth -u "$CAM_USER:$CAM_PASS" \
  "http://$CAM/axis-cgi/applications/control.cgi?action=start&package=iot_ha"
curl --anyauth -u "$CAM_USER:$CAM_PASS" --get "http://$CAM/axis-cgi/param.cgi?action=update" \
  --data-urlencode root.iot_ha.Username=camera \
  --data-urlencode root.iot_ha.Password=camera-pass \
  --data-urlencode root.iot_ha.BrokerHost=192.168.1.20
curl -s --anyauth -u "$CAM_USER:$CAM_PASS" \
  "http://$CAM/axis-cgi/admin/systemlog.cgi" | grep -i iot_ha
```
<!-- /tabs -->

## What you should see

> [!NOTE]
> The commands above change settings right after the start. In the first second or two the camera can save the new value without telling the app. If the app doesn't connect, or the broker refuses the login, restart the app: it reads all settings when it starts.

As in lesson 2, the first settings can take a minute or two to arrive after an install. The app's log:

```text
iot_ha[3479263]: Settings: BrokerHost='192.168.1.20' BrokerPort=1883 Username='camera' DeviceName='Axis camera' TopicPrefix='camera1' IntervalSeconds=10
iot_ha[3479263]: Connected to tcp://192.168.1.20:1883
iot_ha[3479263]: Published discovery for 'Axis camera' to homeassistant/device/accc8e012345/config
iot_ha[3479263]: Published camera1/readings {"temperature":52.0,"cpu_load":1.0,"memory":86}
iot_ha[3479263]: Published camera1/readings {"temperature":53.0,"cpu_load":1.15,"memory":86}
```

In Home Assistant, go to **Settings -> Devices & services -> MQTT**: there's a new device, **Axis camera**, made by Axis Communications, with three sensors: **Temperature**, **CPU load** and **Memory**. Open it, and the values update every ten seconds. Click a sensor to see its history as a graph.

![The Axis camera device in Home Assistant: Device info by Axis Communications, through MQTT, and Sensors with CPU load 1.4, Memory 87 % and Temperature 52.0 °C](images/home-assistant.webp "The camera in Home Assistant")

Stop the app (`cam.sh stop iot_ha`): within a few seconds, the sensors show **Unavailable**. Start it again, and they come back.

## How the code works

Open [`app/main.c`](app/main.c). Everything about MQTT is lesson 2's; this lesson adds JSON, and the discovery message.

### 1. JSON with Jansson

[Jansson](https://jansson.readthedocs.io/) is a C library for JSON, and part of AXIS OS: add `jansson` to `PKGS` in the [`Makefile`](app/Makefile), and include `jansson.h`. The readings are now built with it:

```c
json_t* readings = json_pack("{s:f, s:f, s:i}", "temperature", read_temperature(), "cpu_load",
                             read_cpu_load(), "memory", read_memory());
char* json = json_dumps(readings, JSON_COMPACT | JSON_REAL_PRECISION(4));
...
free(json);
json_decref(readings);
```

- `json_pack()` builds JSON from a format, like `printf`: `{` and `}` are an object, `s` a string (here, each key), `f` a number with decimals, `i` a whole number, `[` and `]` an array, and `o` a value you already built.
- `json_dumps()` turns it into text. `JSON_REAL_PRECISION(4)` rounds the numbers to four digits, so `1.4` isn't written as `1.3999999999999999`.
- Free what you get: `free()` for the text, `json_decref()` for the JSON value.

Building JSON with a library instead of `printf` means quotes and special characters in names are always escaped correctly.

### 2. One sensor

```c
static json_t* sensor(const char* key, const char* name, const char* unit) {
    ...
    json_t* component = json_pack("{s:s, s:s, s:s, s:s, s:s}", "platform", "sensor",
                                  "name", name, "unique_id", unique_id,
                                  "state_class", "measurement", "value_template", value);
```

Each sensor has:

| Field | Here | Means |
| --- | --- | --- |
| `platform` | `sensor` | The kind of entity: a sensor shows a value |
| `name` | `Temperature` | What Home Assistant calls it |
| `unique_id` | `accc8e012345_temperature` | Never changes, so Home Assistant keeps its history and your changes to it |
| `state_class` | `measurement` | A value that goes up and down, so Home Assistant keeps statistics and draws graphs |
| `value_template` | `{{ value_json.temperature }}` | Which field of the readings JSON is its value |
| `unit_of_measurement` | `°C` | The unit to show |

The temperature also gets `"device_class": "temperature"`, so Home Assistant shows it with a thermometer, and can convert it to °F.

### 3. The discovery message

```c
json_t* config = json_pack(
    "{s:{s:[s], s:s, s:s}, s:{s:s, s:s}, s:s, s:s, s:i, s:{s:o, s:o, s:o}}",
    "device", "identifiers", identifier, "name", app.device_name, "manufacturer", "Axis Communications",
    "origin", "name", APP_NAME, "sw_version", APP_VERSION,
    "state_topic", state, "availability_topic", status, "qos", 1,
    "components", "temperature", temperature, "cpu_load", sensor(...), "memory", sensor(...));
```

The result, formatted:

```json
{
  "device": { "identifiers": ["axis_accc8e012345"], "name": "Axis camera", "manufacturer": "Axis Communications" },
  "origin": { "name": "iot_ha", "sw_version": "1.0.3" },
  "state_topic": "camera1/readings",
  "availability_topic": "camera1/status",
  "qos": 1,
  "components": {
    "temperature": { "platform": "sensor", "name": "Temperature", "unique_id": "accc8e012345_temperature", "...": "..." },
    "cpu_load": { "...": "..." },
    "memory": { "...": "..." }
  }
}
```

- `device` groups the sensors into one device in Home Assistant.
- `origin` says which software made the message, which Home Assistant asks for.
- `state_topic` and `availability_topic` apply to every sensor: the values come from `camera1/readings`, and `online` or `offline` on `camera1/status` decides whether they are available.

It's published **retained**, so the broker gives it to Home Assistant whenever Home Assistant restarts.

To see the message yourself, subscribe to it in your second terminal: `docker exec mosquitto mosquitto_sub -u camera -P camera-pass -t 'homeassistant/#' -v`.

## Try it yourself

1. **Rename it.** Set `DeviceName` to `Front door`. What changes in Home Assistant, and what stays?
2. **Uptime.** Add the uptime, in seconds, to the readings, and a fourth sensor with `"device_class": "duration"` and `"unit_of_measurement": "s"`.
3. **A second camera.** Install the app on another camera, with `TopicPrefix` `camera2`. It appears as its own device, because its network address differs.
4. **Remove it.** Publish an empty retained message to the discovery topic: `docker exec mosquitto mosquitto_pub -u camera -P camera-pass -r -t homeassistant/device/<id>/config -n`, where `<id>` is the lowercase MAC address from the log line, such as `accc8e012345`. The device disappears from Home Assistant.

## Build it with AI

An AI assistant can explain this app, change it, and help when something breaks. [Foundations lesson 6](https://axis.mohome.net/Axis_ACAP_Tutorials/06-ai/) sets up VS Code with GitHub Copilot for these repositories and shows how to review what it does; the prompts work in other AI assistants too. Try the *Change it* exercise below yourself first, then with the assistant, and compare.

**Understand it.** In **Ask** mode:

```text
What does lessons/03-home-assistant/app/main.c publish so that Home Assistant creates the device and its sensors by itself?
```

**Change it.** This is exercise 2 from *Try it yourself*. In **Agent** mode:

```text
In lessons/03-home-assistant, add the camera's uptime in seconds to the readings, and a fourth Home Assistant sensor for it with device_class duration and unit s. Then build the lesson with ./build.sh and fix any errors.
```

**Check its work** before you keep it:

- The discovery message is built with Jansson, like the rest, and the new sensor's `value_template` reads the field the readings message really contains.
- If the uptime can't be read, the other readings are still sent. An assistant often skips the whole message instead.

**When it goes wrong**, paste the exact lines, not a description of them:

```text
Home Assistant shows the Uptime sensor as Unavailable. Here is the readings message from mosquitto_sub:
<paste the message>
```

> [!NOTE]
> **What we saw.** The discovery message got the new sensor with `"device_class":"duration"`, and the readings included the uptime.

## If something goes wrong

<details>
<summary>No device appears in Home Assistant</summary>

Check that the MQTT integration in Home Assistant is connected to the same broker as the app, and that the app's log says `Published discovery`. Subscribe to `homeassistant/#` with `mosquitto_sub` to see whether the message reached the broker.

</details>

<details>
<summary>Home Assistant can't connect to the broker</summary>

Check the address, port, user name and password in the MQTT integration. If your computer's address doesn't work from inside the Home Assistant container, try `host.docker.internal` (Docker Desktop) or `host.containers.internal` (Podman) as the broker: both mean "the computer this container runs on".

</details>

<details>
<summary>The sensors show <b>Unavailable</b></summary>

`camera1/status` isn't `online`: the app isn't connected. Check its log.

</details>

<details>
<summary>The sensors show <b>Unknown</b></summary>

No readings have arrived yet: wait for the next one. If it stays, check that the app's log shows `Published camera1/readings`, and that Home Assistant's MQTT integration uses the same broker as the app.

</details>

## Next

Home Assistant can see the camera; in [lesson 4](../04-commands/README.md) it starts telling the camera what to do.
