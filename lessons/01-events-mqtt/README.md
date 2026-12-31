---
title: Events over MQTT
summary: Send the camera's readings as events, and let the camera's own MQTT client publish them to a broker on your computer. No MQTT code in the app.
time: 45 to 90 minutes
needs: Foundations lessons 0 to 3
code: yes
---

# Lesson 1: Events over MQTT

## What you'll learn

- What **MQTT** is: a broker, topics, and clients that publish and subscribe
- How to run a broker on your computer, in Docker or Podman
- How the camera's built-in **MQTT client** publishes events, including your app's
- How to put **data** in an event, and when an event should be stateful

## The idea

**MQTT** is the most common way for devices to share small messages. Every device connects to one server, the **broker**, and either **publishes** messages under a **topic**, such as `home/kitchen/temperature`, or **subscribes** to topics it wants to hear about. The devices never talk to each other directly, so a camera, a dashboard and a home automation system only need to know where the broker is.

Every Axis device has an MQTT client built in. It can publish any **event**: motion, a digital input, a scheduled event, and the events your own apps send. So the shortest way from your app to MQTT is the one you already know from [Foundations lesson 3](https://axis.mohome.net/Axis_ACAP_Tutorials/03-events/): send an event, and let the camera do the rest.

This lesson's app reads the camera's temperature, CPU load and memory use, and sends them:

- **Reading**, a stateless event every `IntervalSeconds` (10 by default), with the three values as data.
- **Hot**, a stateful event that is on while the temperature is above `HotTemperature` (70 °C by default).

![Inside the camera, your app sends Reading and Hot events to the camera's MQTT client; the client publishes them over the network to the Mosquitto broker on your computer, which passes them on to mosquitto_sub](images/how-it-works.webp)

## Run a broker on your computer

[Mosquitto](https://mosquitto.org/) is a small, free MQTT broker. Run it in a container, with a login, so only clients with the password can connect. Make a folder for its settings first:

```sh
mkdir -p ~/acap/mqtt
cd ~/acap/mqtt
cat > mosquitto.conf << 'END'
listener 1883
allow_anonymous false
password_file /mosquitto/config/passwd
END
```

- `listener 1883` accepts connections on port 1883, MQTT's standard port, from any computer on the network.
- `allow_anonymous false` and `password_file` require a user name and password.

Then create the user `camera` with the password `camera-pass`, and start the broker:

```sh
docker run --rm -v "$PWD:/mosquitto/config" docker.io/library/eclipse-mosquitto:2 \
  sh -c 'mosquitto_passwd -c -b /mosquitto/config/passwd camera camera-pass \
         && chown mosquitto:mosquitto /mosquitto/config/passwd'
docker run -d --name mosquitto -p 1883:1883 \
  -v "$PWD:/mosquitto/config" docker.io/library/eclipse-mosquitto:2
```

With Podman, write `podman` instead of `docker`, here and in the rest of the track.

- The first command runs `mosquitto_passwd` in a throwaway container to write the password file (`-c` creates it, `-b` takes the password from the command line). `chown` hands the file to the broker's own user, so it can read it.
- The second starts the broker in the background (`-d`), named `mosquitto`, with port 1883 of the container on port 1883 of your computer (`-p`), and this folder as its settings (`-v`).

> [!NOTE]
> Any password works; `camera-pass` keeps the examples short. Use a real one for a broker that stays running.
>
> Plain MQTT on port 1883 is **not encrypted**: the password and every message cross the network as they are. That's fine on your own network for learning; elsewhere, use MQTT over TLS on port 8883 (see [Ports & security](https://github.com/Mo3he/Axis_ACAP_Tutorial_IoT#ports--security)).

Now subscribe to every topic (`#`), in a **second terminal**, and leave it open. `mosquitto_sub` is the broker's own command-line client, already in the container:

```sh
docker exec mosquitto mosquitto_sub -u camera -P camera-pass -t '#' -v
```

`-v` prints the topic in front of each message. Nothing arrives yet.

### Your computer's address

The camera connects to your computer, so it needs its IP address on the network:

- **Windows:** `ipconfig` in PowerShell, the **IPv4 Address** of your Wi-Fi or Ethernet adapter. (Not the WSL one: Docker Desktop and Podman pass the port on from Windows.)
- **macOS:** `ipconfig getifaddr en0`
- **Linux:** `hostname -I`, the first address

The examples use `192.168.1.20`; use yours.

## Build, install and run

In your first terminal, load your camera settings, get this track's code next to the Foundations in `~/acap`, and build the lesson:

```sh
. ~/acap/Axis_ACAP_Tutorials/camera.env
```

<!-- tabs:install -->
### cam.sh

```sh
cd ~/acap
git clone https://github.com/Mo3he/Axis_ACAP_Tutorial_IoT.git
cd Axis_ACAP_Tutorial_IoT/lessons/01-events-mqtt
./build.sh
cam.sh install build/IoT_1_Events_1_0_2_aarch64.eap
cam.sh start iot_events
cam.sh logs iot_events
```

### curl

```sh
cd ~/acap
git clone https://github.com/Mo3he/Axis_ACAP_Tutorial_IoT.git
cd Axis_ACAP_Tutorial_IoT/lessons/01-events-mqtt
./build.sh
curl --anyauth -u "$CAM_USER:$CAM_PASS" -F packfil=@build/IoT_1_Events_1_0_2_aarch64.eap \
  "http://$CAM/axis-cgi/applications/upload.cgi"
curl --anyauth -u "$CAM_USER:$CAM_PASS" \
  "http://$CAM/axis-cgi/applications/control.cgi?action=start&package=iot_events"
curl -s --anyauth -u "$CAM_USER:$CAM_PASS" \
  "http://$CAM/axis-cgi/admin/systemlog.cgi" | grep -i iot_events
```
<!-- /tabs -->

The app logs this:

```text
iot_events[3468989]: Settings: IntervalSeconds=10 HotTemperature=70
iot_events[3468989]: Reading: temperature 52.0 °C, CPU load 2.42, memory 87 %
iot_events[3468989]: Reading: temperature 53.0 °C, CPU load 2.64, memory 87 %
```

The first line shows the two settings the app started with. Each `Reading` line is one event, sent every `IntervalSeconds`, with the temperature, CPU load and memory use as its data. The app is sending events. Next, tell the camera to publish them.

## Connect the camera to the broker

<!-- tabs:install -->
### Web interface

1. Open the camera's web page and go to **System -> MQTT**.
2. Under **Broker**, set **Host** to your computer's address, **Protocol** to **MQTT over TCP**, **Port** to `1883`, **Username** to `camera`, **Password** to `camera-pass`, and **Client ID** to a name for the camera, such as `my-camera`.
3. Click **Save**, then turn on **Connect** at the top. The status changes to **Connected**.

### curl

```sh
curl --anyauth -u "$CAM_USER:$CAM_PASS" -H 'Content-Type: application/json' \
  "http://$CAM/axis-cgi/mqtt/client.cgi" \
  -d '{"apiVersion":"1.0","method":"configureClient","params":{
    "server":{"host":"192.168.1.20","port":1883,"protocol":"tcp"},
    "username":"camera","password":"camera-pass","clientId":"my-camera",
    "keepAliveInterval":60,"connectTimeout":60,"cleanSession":true,"autoReconnect":true}}'
curl --anyauth -u "$CAM_USER:$CAM_PASS" -H 'Content-Type: application/json' \
  "http://$CAM/axis-cgi/mqtt/client.cgi" \
  -d '{"apiVersion":"1.0","method":"activateClient","params":{}}'
curl --anyauth -u "$CAM_USER:$CAM_PASS" -H 'Content-Type: application/json' \
  "http://$CAM/axis-cgi/mqtt/client.cgi" \
  -d '{"apiVersion":"1.0","method":"getClientStatus"}'
```

`configureClient` saves the settings, `activateClient` connects, and `getClientStatus` should say `"connectionStatus": "connected"`. The MQTT client API takes JSON instead of URL parameters. `configureClient` refuses a request without `clientId` or `cleanSession`; the other fields shown are the ones this lesson sets.
<!-- /tabs -->

## Publish the app's events

The client is connected, but publishes nothing until you choose which events to send. Each choice is a **condition**.

<!-- tabs:install -->
### Web interface

1. Still under **System -> MQTT**, open the **MQTT publication** tab, and click **Add condition**.
2. As **Condition**, choose **Reading**. Leave **Retain** at **None**, and click **Add**.
3. Click **Add condition** again, choose **Hot**, set **Retain** to **Property**, and click **Add**.

### curl

```sh
curl --anyauth -u "$CAM_USER:$CAM_PASS" -H 'Content-Type: application/json' \
  "http://$CAM/axis-cgi/mqtt/event.cgi" \
  -d '{"apiVersion":"1.0","method":"configureEventPublication","params":{"eventFilterList":[
    {"topicFilter":"axis:CameraApplicationPlatform/iot_events/Reading",
     "qos":0,"retain":"none"},
    {"topicFilter":"axis:CameraApplicationPlatform/iot_events/Hot",
     "qos":0,"retain":"property"}]}}'
```

> [!WARNING]
> `configureEventPublication` **replaces** the camera's whole list of conditions. If the camera already publishes other events, see them first with `-d '{"apiVersion":"1.0","method":"getEventPublicationConfig"}'`, and include them in the list.
<!-- /tabs -->

## What you should see

In the second terminal, a message every ten seconds:

```text
axis/ACCC8E012345/event/tns:axis/CameraApplicationPlatform/iot_events/Hot {"topic":"axis:CameraApplicationPlatform/iot_events/Hot","timestamp":1796231037127,"message":{"source":{},"key":{},"data":{"active":"0"}}}
axis/ACCC8E012345/event/tns:axis/CameraApplicationPlatform/iot_events/Reading {"topic":"axis:CameraApplicationPlatform/iot_events/Reading","timestamp":1796231107135,"message":{"source":{},"key":{},"data":{"Temperature":"53.000000","CpuLoad":"1.400000","Memory":"86"}}}
axis/ACCC8E012345/event/tns:axis/CameraApplicationPlatform/iot_events/Reading {"topic":"axis:CameraApplicationPlatform/iot_events/Reading","timestamp":1796231117135,"message":{"source":{},"key":{},"data":{"Temperature":"52.000000","CpuLoad":"1.330000","Memory":"86"}}}
```

`ACCC8E012345` stands for your camera's network (MAC) address. Each line is a **topic**, then the **message**, in JSON.

The **topic** is made of:

| Part | Means |
| --- | --- |
| `axis/ACCC8E012345` | The camera's **device topic prefix**: `axis/` and its network (MAC) address, so messages from several cameras don't mix |
| `event` | This is an event |
| `tns:axis/CameraApplicationPlatform/iot_events/Reading` | The event's own topic: an app (`CameraApplicationPlatform`) called `iot_events`, event `Reading` |

In the **message**, `timestamp` is when the event happened, in milliseconds since 1970, and `data` holds the event's data fields. Every value is a string, even the numbers, so whatever reads them must convert them.

The `Hot` message came first, as soon as you added its condition. To see what **Retain: Property** does, stop `mosquitto_sub` with **Ctrl+C** and start it again: `Hot` arrives at once, before any new reading, even though it was sent a while ago. The broker keeps the last message of a stateful event and hands it to every new subscriber, so they know the current state straight away. A reading is only news when it's sent, so it isn't retained.

Now make the camera "hot": set the limit below its temperature, wait for the next reading, and set it back:

<!-- tabs:install -->
### cam.sh

```sh
cam.sh set iot_events HotTemperature 40
```

### curl

```sh
curl --anyauth -u "$CAM_USER:$CAM_PASS" --get "http://$CAM/axis-cgi/param.cgi?action=update" \
  --data-urlencode root.iot_events.HotTemperature=40
```
<!-- /tabs -->

> [!NOTE]
> Wait a few seconds after the app starts before you change a setting. In the first second or two the camera can save the new value without telling the app. A new `Settings:` line in the log shows that the app has it. If none comes, restart the app: it reads all settings when it starts.

Within ten seconds, the broker gets `"active":"1"` on the `Hot` topic. Set `HotTemperature` back to `70`, and `"active":"0"` follows. The app's log:

```text
iot_events[3468989]: Settings: IntervalSeconds=10 HotTemperature=40
iot_events[3468989]: Reading: temperature 53.0 °C, CPU load 2.11, memory 86 %
iot_events[3468989]: Hot is now ON
iot_events[3468989]: Reading: temperature 53.0 °C, CPU load 1.78, memory 86 %
iot_events[3468989]: Settings: IntervalSeconds=10 HotTemperature=70
iot_events[3468989]: Reading: temperature 52.0 °C, CPU load 1.58, memory 86 %
iot_events[3468989]: Hot is now OFF
```

## How the code works

Open [`app/main.c`](app/main.c). The events work exactly as in Foundations lesson 3; what's new is the data, and when the app sends it.

### 1. Readings from Linux

```c
g_autofree gchar* text = read_file("/sys/class/thermal/thermal_zone0/temp");
return text ? atoi(text) / 1000.0 : 0;
```

Axis devices run Linux, which reports the temperature in thousandths of a degree, the load average in `/proc/loadavg` and memory in `/proc/meminfo`. Your app can read them like any file.

### 2. An event with data

```c
ax_event_key_value_set_add_key_value(set, "Temperature", NULL, &zero, AX_VALUE_TYPE_DOUBLE, NULL);
ax_event_key_value_set_mark_as_data(set, "Temperature", NULL, NULL);
```

When the app **declares** `Reading`, it lists its fields and their types, and marks them as **data**. Data fields are what the event carries; they show up under `data` in the MQTT message. When it **sends** a reading, it fills in the same fields with the current values:

```c
ax_event_key_value_set_add_key_value(set, "Temperature", NULL, &temperature,
                                     AX_VALUE_TYPE_DOUBLE, NULL);
```

### 3. Stateful or stateless

`Reading` is declared **stateless**: each one is a pulse with new values. `Hot` is **stateful**: it is either on or off, and the app sends it only when that changes:

```c
gboolean hot = temperature > app->hot_limit;
if (hot != app->hot) {
    app->hot = hot;
    send_hot(app);
}
```

Use a stateful event for anything a rule or a dashboard should be able to ask "is it on right now?" about. The camera keeps its state, and MQTT's retain makes new subscribers get it too.

### 4. Settings, applied once

The camera may report one setting change more than once. `apply_settings()` compares the new values with the ones in use, and does nothing if they are the same, so each change is applied, and logged, once.

## Try it yourself

1. **Faster.** Set `IntervalSeconds` to `2`. What does the broker show?
2. **Uptime.** Add an `Uptime` data field, in seconds, from `/proc/uptime`. Remember to add it to the declaration too.
3. **Your own topic prefix.** In the **MQTT publication** tab, turn off **Use default topic prefix** and set your own, such as `office/camera1`. How do the topics change?
4. **A rule instead.** In **System -> Events**, make a rule that runs while **Hot** is on and sends an MQTT message with the action **Send MQTT publish message**. That's a third way to publish: from a rule, with your own topic and text.

## Build it with AI

An AI assistant can explain this app, change it, and help when something breaks. [Foundations lesson 6](https://axis.mohome.net/Axis_ACAP_Tutorials/06-ai/) sets up VS Code with GitHub Copilot for these repositories and shows how to review what it does; the prompts work in other AI assistants too. Try the *Change it* exercise below yourself first, then with the assistant, and compare.

**Understand it.** In **Ask** mode:

```text
lessons/01-events-mqtt/app/main.c sends events but has no MQTT code at all. How do its readings end up on the MQTT broker?
```

**Change it.** This is exercise 2 from *Try it yourself*. In **Agent** mode:

```text
In lessons/01-events-mqtt, add an Uptime data field to the event: the camera's uptime in seconds, from /proc/uptime. Add it to the declaration too. Then build the lesson with ./build.sh and fix any errors.
```

**Check its work** before you keep it:

- The field has the same name and type where it's declared and where it's sent.
- Event values arrive on MQTT as text. A floating-point value arrives with six decimals; for a whole number of seconds, ask for `AX_VALUE_TYPE_INT`.

**When it goes wrong**, paste the exact lines, not a description of them:

```text
The MQTT messages don't contain Uptime. Here is one message from mosquitto_sub, and the app's log:
<paste the message and log lines>
```

> [!NOTE]
> **What we saw.** Copilot sent Uptime as a floating-point value; after the update the camera's event list showed the new Uptime field.

## If something goes wrong

<details>
<summary>The camera's MQTT status never says <b>Connected</b></summary>

The camera can't reach the broker. Check the address: it must be your computer's address on the network, not `localhost`. Check that the broker runs (`docker ps` shows `mosquitto`). If your computer has a firewall, allow incoming connections on port 1883; on Windows and macOS you may get a question about it the first time.

</details>

<details>
<summary>The broker log says <code>not authorised</code></summary>

The user name or password is wrong. See the broker's log with `docker logs mosquitto`.

</details>

<details>
<summary>Connected, but no messages arrive</summary>

Check the conditions in the **MQTT publication** tab, and that the app runs (`cam.sh logs iot_events`). `mosquitto_sub` only shows messages sent after it starts, except retained ones, so wait for the next reading.

</details>

<details>
<summary>The broker exits with <code>Unable to open pwfile</code></summary>

The broker can't read the password file. Run the `mosquitto_passwd` command again, with the `chown` part. On Linux with SELinux, such as Fedora, also add `:Z` to the end of each `-v` option, such as `-v "$PWD:/mosquitto/config:Z"`, so the container may use the folder.

</details>

## Axis's examples

Axis's own example code for the same thing, to compare with:

- [`axevent`](https://github.com/AxisCommunications/acap-native-sdk-examples/tree/main/axevent): sending events.

## Next

The camera's client is quick to set up, but it decides the topics and the message format. In [lesson 2](../02-mqtt-client/README.md) the app gets its **own** MQTT client, and sends exactly the messages you want.
