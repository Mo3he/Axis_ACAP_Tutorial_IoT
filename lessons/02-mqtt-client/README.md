---
title: Your own MQTT client
summary: Give the app its own MQTT client with the Eclipse Paho library, built from source in the Dockerfile, and publish exactly the topics and JSON you want.
time: 45 to 90 minutes
needs: Lesson 1
code: yes
---

# Lesson 2: Your own MQTT client

## What you'll learn

- How to build an **open-source library** for the camera and use it in your app
- How an MQTT client connects, publishes and reconnects, with **Eclipse Paho**
- **QoS**, **retained** messages and the **last will**: how a broker knows a device is offline
- How to keep a password in a setting that the camera won't show

## The idea

In lesson 1 the camera's built-in client chose the topics and the message format. That's fine for events, but most systems want something simpler, such as one JSON message with all the readings on a topic you pick. For that, the app needs its own MQTT client.

The SDK has no MQTT library, so this lesson builds one: [Eclipse Paho MQTT C](https://github.com/eclipse-paho/paho.mqtt.c), the most widely used MQTT library for C. The same steps work for most open-source C libraries.

The app connects to the broker in its settings and publishes two topics:

| Topic | Message | When |
| --- | --- | --- |
| `camera1/readings` | `{"temperature":52.0,"cpu_load":1.40,"memory":86}` | Every `IntervalSeconds` |
| `camera1/status` | `online` or `offline`, retained | On connect, on stop, and by the broker if the camera disappears |

`camera1` is the `TopicPrefix` setting, so several cameras can share one broker.

![Inside the camera, your app iot_mqtt reads the temperature, load and memory every IntervalSeconds and hands the JSON to the Paho MQTT client, which is linked into the app. Paho publishes camera1/status and camera1/readings over the network to the Mosquitto broker on your computer, which passes them on to mosquitto_sub. If the camera disappears, the broker publishes the app's last will, offline, for it.](images/how-it-works.webp)

## Build, install and run

Keep the broker from lesson 1 running, and `mosquitto_sub` in your second terminal. Stop lesson 1's app, so only one app talks to the broker.

If you opened a new terminal, load `camera.env` first. Then move to this lesson's folder, and build, install and start the app:

<!-- tabs:install -->
### cam.sh

```sh
cam.sh stop iot_events
cd ~/acap/Axis_ACAP_Tutorial_IoT/lessons/02-mqtt-client
./build.sh
cam.sh install build/IoT_2_MQTT_1_0_3_aarch64.eap
cam.sh start iot_mqtt
```

### curl

```sh
curl --anyauth -u "$CAM_USER:$CAM_PASS" \
  "http://$CAM/axis-cgi/applications/control.cgi?action=stop&package=iot_events"
cd ~/acap/Axis_ACAP_Tutorial_IoT/lessons/02-mqtt-client
./build.sh
curl --anyauth -u "$CAM_USER:$CAM_PASS" -F packfil=@build/IoT_2_MQTT_1_0_3_aarch64.eap \
  "http://$CAM/axis-cgi/applications/upload.cgi"
curl --anyauth -u "$CAM_USER:$CAM_PASS" \
  "http://$CAM/axis-cgi/applications/control.cgi?action=start&package=iot_mqtt"
```
<!-- /tabs -->

The first build takes a few minutes longer than usual: it downloads and compiles Paho. Later builds reuse that step.

Then tell the app where the broker is: its address (as in lesson 1, `192.168.1.20` is an example), and the login. You can also do this in the camera's web page: **Apps -> (app) -> Settings**.

<!-- tabs:install -->
### cam.sh

```sh
cam.sh set iot_mqtt Username camera
cam.sh set iot_mqtt Password camera-pass
cam.sh set iot_mqtt BrokerHost 192.168.1.20
cam.sh logs iot_mqtt
```

### curl

```sh
curl --anyauth -u "$CAM_USER:$CAM_PASS" --get "http://$CAM/axis-cgi/param.cgi?action=update" \
  --data-urlencode root.iot_mqtt.Username=camera \
  --data-urlencode root.iot_mqtt.Password=camera-pass \
  --data-urlencode root.iot_mqtt.BrokerHost=192.168.1.20
curl -s --anyauth -u "$CAM_USER:$CAM_PASS" \
  "http://$CAM/axis-cgi/admin/systemlog.cgi" | grep -i iot_mqtt
```
<!-- /tabs -->

## What you should see

> [!NOTE]
> Right after you install an app, the camera can take a minute or two to pass the first setting changes on to it. If the log still says `Set BrokerHost to connect to a broker`, wait a little. If nothing happens, restart the app: it reads all its settings when it starts. Later changes arrive within seconds.

The app's log:

```text
iot_mqtt[3475055]: Settings: BrokerHost='192.168.1.20' BrokerPort=1883 Username='camera' TopicPrefix='camera1' IntervalSeconds=10
iot_mqtt[3475055]: Connected to tcp://192.168.1.20:1883
iot_mqtt[3475055]: Published camera1/readings {"temperature":52.0,"cpu_load":0.63,"memory":87}
iot_mqtt[3475055]: Published camera1/readings {"temperature":52.0,"cpu_load":0.61,"memory":87}
```

And in the second terminal:

```text
camera1/status online
camera1/readings {"temperature":52.0,"cpu_load":0.63,"memory":87}
camera1/readings {"temperature":52.0,"cpu_load":0.61,"memory":87}
```

Now stop the app (`cam.sh stop iot_mqtt`): `camera1/status offline` arrives. Start it again, and it says `online`. Subscribe again in a new terminal, and the status comes first: it is **retained**.

Look at the password, as the camera lists it:

<!-- tabs:install -->
### cam.sh

```sh
cam.sh params iot_mqtt
```

### curl

```sh
curl --anyauth -u "$CAM_USER:$CAM_PASS" \
  "http://$CAM/axis-cgi/param.cgi?action=list&group=root.iot_mqtt"
```
<!-- /tabs -->

```text
root.Iot_mqtt.BrokerHost=192.168.1.20
root.Iot_mqtt.BrokerPort=1883
root.Iot_mqtt.IntervalSeconds=10
root.Iot_mqtt.Password=******
root.Iot_mqtt.TopicPrefix=camera1
root.Iot_mqtt.Username=camera
```

The `Password` setting has the type `password` in the manifest, so the camera never shows it, not even to an administrator. The app still reads the real value.

## How the build works: adding a library

Open the [`Dockerfile`](Dockerfile). It has two parts: the library, then the app as usual.

### 1. Get a build tool

```dockerfile
RUN apt-get update && \
    apt-get install -y --no-install-recommends cmake && \
    rm -rf /var/lib/apt/lists/*
```

The SDK image is an Ubuntu system, so you can add tools to it with `apt-get`. Paho is built with **CMake**, which the SDK doesn't include.

### 2. Get the source, at a fixed version

```dockerfile
ARG PAHO_VERSION=1.3.16
RUN curl -fsSL "https://github.com/eclipse-paho/paho.mqtt.c/archive/refs/tags/v$PAHO_VERSION.tar.gz" | tar -xz
```

Always pin the version: the build then gives the same result next year as today.

### 3. Build it for the camera

```dockerfile
RUN . /opt/axis/acapsdk/environment-setup* && \
    cmake -S "paho.mqtt.c-$PAHO_VERSION" -B paho-build \
        -D CMAKE_C_COMPILER="${CC%-gcc*}-gcc" -D CMAKE_C_FLAGS="${CC#*-gcc}" \
        -D CMAKE_INSTALL_PREFIX=/opt/paho -D CMAKE_BUILD_TYPE=Release \
        -D PAHO_BUILD_STATIC=TRUE -D PAHO_BUILD_SHARED=FALSE -D PAHO_WITH_SSL=FALSE \
        -D PAHO_BUILD_SAMPLES=FALSE -D PAHO_ENABLE_TESTING=FALSE && \
    cmake --build paho-build -j "$(nproc)" && \
    cmake --install paho-build
```

This is the important step. What to take from it: the library must be built with the camera's compiler. Your computer's processor is not the camera's, so the library must be **cross-compiled** with the SDK's compiler.

- `environment-setup*` sets `$CC` to that compiler, followed by the options it needs, such as `aarch64-linux-gnu-gcc -mcpu=cortex-a53 ... --sysroot=...`.
- CMake wants the compiler and its options apart: `${CC%-gcc*}-gcc` is everything up to `-gcc`, and `${CC#*-gcc}` everything after it. This is how Axis's own examples build libraries too.
- `PAHO_BUILD_STATIC=TRUE` and `PAHO_BUILD_SHARED=FALSE` build a **static** library, `libpaho-mqtt3c.a`. It is copied into the app when it's linked, so nothing extra has to go into the package or onto the camera.
- `PAHO_WITH_SSL=FALSE` leaves out TLS (encrypted connections), to keep the build simple. See *Try it yourself*.
- `cmake --install` puts the library and its headers in `/opt/paho`.

### 4. Use it

The app's [`Makefile`](app/Makefile) points the compiler at `/opt/paho`:

```make
PAHO = /opt/paho
CFLAGS += -Wall -Wextra -Werror -I$(PAHO)/include $(shell pkg-config --cflags $(PKGS))
LDLIBS += $(PAHO)/lib/libpaho-mqtt3c.a -lpthread $(shell pkg-config --libs $(PKGS))
```

`-lpthread` is there because Paho runs its own thread.

### 5. Ship its license

```dockerfile
RUN src="/opt/build/paho.mqtt.c-$PAHO_VERSION" && \
    { cat LICENSE; \
      printf '\n\n==== Third-party software in this package ====\n\n'; \
      ...
      cat "$src/NOTICE"; echo; cat "$src/edl-v10"; } > LICENSE.full && \
    mv LICENSE.full LICENSE
```

Paho is free to use, under the Eclipse Distribution License; its license must go along with it. The Axis device shows one license per app: the package's `LICENSE` file, under **Apps -> (app) -> About**. So the build adds a "third-party software" part to it, after your own license. It holds:

- Paho's version and where its source is.
- Paho's notice and its license, read from the source that was built.

Your `app/LICENSE` stays as it is.

To try these steps by hand, start a shell in the SDK image, as [Foundations lesson 1](https://axis.mohome.net/Axis_ACAP_Tutorials/01-hello/) shows, and run the commands after each `RUN` in order.

## How the code works

Open [`app/main.c`](app/main.c).

### 1. Create a client and connect

```c
MQTTClient_create(&app.client, app.server, client_id, MQTTCLIENT_PERSISTENCE_NONE, NULL);
app.generation++;
MQTTClient_setCallbacks(app.client, GUINT_TO_POINTER(app.generation), connection_lost,
                        message_arrived, NULL);
...
int rc = MQTTClient_connect(app.client, &opts);
```

- `app.server` is a URL such as `tcp://192.168.1.20:1883`.
- The **client ID** must be unique on the broker: if two clients use the same ID, the broker disconnects the first. The app uses its name and the camera's host name.
- The **callbacks** tell Paho what to call when the connection drops, or when a message arrives (in [lesson 4](../04-commands/README.md)). Paho passes the second argument, the **context**, back to each callback. Here it's a number that goes up with every new client, explained below.

If the connection fails, the app tries again every 10 seconds, and logs why: a wrong login, an address nobody answers on, and so on.

### 2. Publish

```c
MQTTClient_publish(app.client, topic, (int)strlen(payload), payload, 1, retained, &token);
```

The message is just bytes; here, text with JSON in it. The last numbers are:

- **QoS 1** (quality of service): the broker confirms it got the message, and Paho sends it again if not. QoS 0 means "send once and hope", QoS 2 "exactly once", which is slower.
- **Retained**: the broker keeps the last message on this topic and gives it to everyone who subscribes later. The app retains its status, not its readings.

### 3. The last will

```c
will.topicName = status;    // camera1/status
will.message   = "offline";
will.retained  = 1;
opts.will      = &will;
```

The app gives the broker its **last will** when it connects. If the camera stops answering (power cut, network down), the broker notices within one and a half keep-alive intervals, 45 seconds here, and publishes the will for it. So `camera1/status` is always right: `online` when the app connects, `offline` when it stops cleanly or disappears.

### 4. Paho's thread and the main loop

Paho handles the network in its own thread, and calls `connection_lost()` from there. Like the axparameter callback in [Foundations lesson 2](https://axis.mohome.net/Axis_ACAP_Tutorials/02-parameters/), it only hands the work to the main loop:

```c
static void connection_lost(void* context, char* cause) {
    g_idle_add(on_lost, context);  // context: the client's generation
}
```

When the settings change, the app replaces its client. A "connection lost" from the old client may still be waiting on the main loop, so `on_lost()` acts only if the number it gets is the current client's (`app.generation`).

Everything else, connecting, publishing and the settings, runs on the main loop, so it never runs twice at the same time.

## Try it yourself

1. **More often, more data.** Set `IntervalSeconds` to `2`, and add the uptime to the JSON.
2. **One topic per value.** Publish `camera1/temperature`, `camera1/cpu_load` and `camera1/memory` separately, each with just the number. Many tools prefer that.
3. **Pull the plug.** Unplug the camera's network cable, and watch `camera1/status` in the second terminal. How long until `offline` arrives?
4. **Encrypted.** Build Paho with `PAHO_WITH_SSL=TRUE`, link `libpaho-mqtt3cs.a` and the SDK's OpenSSL (`pkg-config` package `openssl`), and connect to `ssl://` on port 8883. You'll need a broker with a certificate.

## Build it yourself

Would you rather write the code than read it? The `exercise` folder is this lesson's app with the important pieces taken out, and a `TODO` comment where each one was. Fill them in, with *How the code works* above as your guide, then build and install it as before:

```sh
cd ~/acap/Axis_ACAP_Tutorial_IoT/lessons/02-mqtt-client/exercise
./build.sh
```

<!-- exercise-steps -->

1. `app/Makefile`: Link Paho: add its static library, $(PAHO)/lib/libpaho-mqtt3c.a, and -lpthread, which it needs, before the pkg-config libraries.

   <details><summary>Hint</summary>

   The Dockerfile built Paho into /opt/paho, which the Makefile calls $(PAHO). A static library is linked by naming its .a file, like a source file.

   </details>

2. `app/main.c`: Create the client with MQTTClient_create(): into app.client, for app.server, with client_id, and without persistence. Keep its result in rc.

   <details><summary>Hint</summary>

   Without persistence means MQTTCLIENT_PERSISTENCE_NONE, and NULL for the persistence context: messages in flight are kept in memory only.

   </details>

3. `app/main.c`: Fill in the last will: if the camera disappears without saying goodbye, the broker publishes "offline" on the status topic, retained, with QoS 1.

   <details><summary>Hint</summary>

   MQTTClient_willOptions has topicName, message, retained and qos. status already holds the topic, `<TopicPrefix>/status`.

   </details>

4. `app/main.c`: Give the connection options the last will.

   <details><summary>Hint</summary>

   opts.will takes a pointer to the will options; they must live until MQTTClient_connect() returns, which they do here.

   </details>

5. `app/main.c`: Publish payload on topic with MQTTClient_publish(): its length, QoS 1, retained as asked, and &token. Keep its result in rc.

   <details><summary>Hint</summary>

   Paho wants the payload length as an int: (int)strlen(payload). With QoS 1 the broker confirms it got the message.

   </details>

6. `app/main.c`: Paho calls this on its own thread: hand the work to the main loop with g_idle_add(), so on_lost runs there with context.

   <details><summary>Hint</summary>

   context is the client's generation, given to MQTTClient_setCallbacks(). on_lost uses it to ignore a report from a client that has been replaced.

   </details>

<!-- /exercise-steps -->

TODO 1 is in the Makefile: until it's done, the build ends with `undefined reference` errors for Paho's functions, such as `MQTTClient_disconnect`. After that it builds, with warnings such as `unused variable 'will'` that point at the other TODOs. Set `BrokerHost`, and until TODO 2 the app logs `Could not create the MQTT client for tcp://...: Failure`. Stuck? Open a step's hint above, or run `./check.sh` in the `exercise` folder: it shows only the lines where your files differ from the lesson's. The finished code is in [`app/`](app/).

## Build it with AI

An AI assistant can explain this app, change it, and help when something breaks. [Foundations lesson 6](https://axis.mohome.net/Axis_ACAP_Tutorials/06-ai/) sets up VS Code with GitHub Copilot for these repositories and shows how to review what it does; the prompts work in other AI assistants too. Try the *Change it* exercise below yourself first, then with the assistant, and compare.

**Understand it.** In **Ask** mode:

```text
Explain how lessons/02-mqtt-client/app/main.c connects to the broker, what happens when the broker goes away, and where the offline status message comes from.
```

**Change it.** This is exercise 2 from *Try it yourself*. In **Agent** mode:

```text
In lessons/02-mqtt-client, also publish each reading on its own topic, such as camera1/temperature, with just the number as the message. Then build the lesson with ./build.sh and fix any errors.
```

**Check its work** before you keep it:

- Each value is read once per round and used for both the JSON and the single topics, so they always agree.
- Publishing still happens on the main loop, not in a Paho callback.

**When it goes wrong**, paste the exact lines, not a description of them:

```text
mosquitto_sub shows the JSON message but not the new topics:
<paste what mosquitto_sub prints, and the app's log>
```

> [!NOTE]
> **What we saw.** On our camera the broker got `camera1/temperature 53.0`, `camera1/cpu_load 1.47` and `camera1/memory 76` next to the JSON message.

## If something goes wrong

<details>
<summary><code>Could not connect ... not authorized (check Username and Password)</code></summary>

The broker refused the login. Check `Username` and `Password` against the user you made with `mosquitto_passwd` in lesson 1.

</details>

<details>
<summary><code>Could not connect ... the connection failed</code></summary>

Nothing answered, or the broker closed the connection. Check `BrokerHost` and `BrokerPort`, that the broker runs, and that the camera reaches your computer (lesson 1's troubleshooting).

</details>

<details>
<summary>The build fails while compiling Paho</summary>

The download may have failed: check your internet connection and try again. If you changed `PAHO_VERSION`, check that the version exists on Paho's [releases page](https://github.com/eclipse-paho/paho.mqtt.c/releases).

</details>

<details>
<summary>Messages stop, and come back after a while</summary>

Another client may be using the same client ID, and the broker keeps disconnecting one of them. `docker logs mosquitto` shows it as `already connected, closing old connection`.

</details>

## Next

The readings reach the broker, but nothing shows them yet. In [lesson 3](../03-home-assistant/README.md) they appear in **Home Assistant**, on their own, without any configuration there.
