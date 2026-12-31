---
title: Commands from Home Assistant
summary: Control the camera from Home Assistant with a switch, a button and a number. The app subscribes to command topics and turns them into camera events and settings.
time: 45 to 90 minutes
needs: Lesson 3
code: yes
---

# Lesson 4: Commands from Home Assistant

## What you'll learn

- How to **subscribe** to MQTT topics, and handle messages from Paho's thread safely
- How Home Assistant **switches**, **buttons** and **numbers** talk to a device: command topics and state topics
- How an app turns commands into **camera events**, which camera rules can act on
- How an app changes its **own settings**, so they're kept after a restart

## The idea

So far the camera only talked. Now it listens too. The app adds three controls to the discovery message of lesson 3:

| Control | In Home Assistant | Command topic | The app |
| --- | --- | --- | --- |
| **Alarm** | A switch | `camera1/set/alarm`: `ON` or `OFF` | Turns the camera event **Alarm** on or off |
| **Trigger** | A button | `camera1/set/trigger`: `PRESS` | Sends the camera event **Trigger** once |
| **Interval** | A number, 1 to 3600 s | `camera1/set/interval`: such as `30` | Changes its `IntervalSeconds` setting |

When you use a control, Home Assistant publishes to its **command topic**. The app subscribes to all of them at once, `camera1/set/#`, acts, and publishes the new state on a **state topic**, such as `camera1/alarm`, so Home Assistant shows what the camera really did.

![When you use a control in Home Assistant, it publishes a command, such as ON on camera1/set/alarm, to the broker. The broker passes it on to your app iot_control, which subscribes to camera1/set/#. The app turns it into a camera event, Alarm or Trigger, that camera rules can act on, or changes its IntervalSeconds setting. Then it publishes the new state, such as camera1/alarm, which the broker passes back to Home Assistant.](images/how-it-works.webp)

**Alarm** and **Trigger** are ordinary camera events, like those of [Foundations lesson 3](https://axis.mohome.net/Axis_ACAP_Tutorials/03-events/). Camera rules can act on them: show text on the video, record, switch on a light or a siren connected to the camera. So Home Assistant can control anything the camera can do, through one small app.

> [!WARNING]
> Anyone who can publish to `camera1/set/` on the broker can now trigger the camera's events. Keep the broker's login private, and on a shared broker, use its access control (for Mosquitto, an `acl_file`) so only Home Assistant may publish there.

## Build, install and run

If you opened a new terminal, load `camera.env` first. Then stop lesson 3's app, move to this lesson's folder, and build, install and start the app:

<!-- tabs:install -->
### cam.sh

```sh
cam.sh stop iot_ha
cd ~/acap/Axis_ACAP_Tutorial_IoT/lessons/04-commands
./build.sh
cam.sh install build/IoT_4_Commands_1_0_4_aarch64.eap
cam.sh start iot_control
cam.sh set iot_control Username camera
cam.sh set iot_control Password camera-pass
cam.sh set iot_control BrokerHost 192.168.1.20
cam.sh logs iot_control
```

### curl

```sh
curl --anyauth -u "$CAM_USER:$CAM_PASS" \
  "http://$CAM/axis-cgi/applications/control.cgi?action=stop&package=iot_ha"
cd ~/acap/Axis_ACAP_Tutorial_IoT/lessons/04-commands
./build.sh
curl --anyauth -u "$CAM_USER:$CAM_PASS" -F packfil=@build/IoT_4_Commands_1_0_4_aarch64.eap \
  "http://$CAM/axis-cgi/applications/upload.cgi"
curl --anyauth -u "$CAM_USER:$CAM_PASS" \
  "http://$CAM/axis-cgi/applications/control.cgi?action=start&package=iot_control"
curl --anyauth -u "$CAM_USER:$CAM_PASS" --get "http://$CAM/axis-cgi/param.cgi?action=update" \
  --data-urlencode root.iot_control.Username=camera \
  --data-urlencode root.iot_control.Password=camera-pass \
  --data-urlencode root.iot_control.BrokerHost=192.168.1.20
curl -s --anyauth -u "$CAM_USER:$CAM_PASS" \
  "http://$CAM/axis-cgi/admin/systemlog.cgi" | grep -i iot_control
```
<!-- /tabs -->

As in lesson 2, the first settings can take a minute or two to arrive after an install. The device in Home Assistant stays the same, because its ID is still the camera's network address. It gets three new entities: **Alarm**, **Trigger** and **Interval**.

## What you should see

> [!NOTE]
> The commands above change settings right after the start. In the first second or two the camera can save the new value without telling the app. If the app doesn't connect, or the broker refuses the login, restart the app: it reads all settings when it starts.

In Home Assistant, open the **Axis camera** device. It has a new **Controls** card:

![The Axis camera device in Home Assistant, with Controls: an Alarm switch, an Interval box of 10 seconds and a Trigger button with Press, next to the Sensors](images/controls.webp "The camera's controls in Home Assistant")

Turn on **Alarm**, press **Trigger**, set **Interval** to `15`, and turn **Alarm** off again. The app's log:

```text
iot_control[3483823]: Connected to tcp://192.168.1.20:1883
iot_control[3483823]: Listening for commands on camera1/set/#
iot_control[3483823]: Command: alarm ON
iot_control[3483823]: Alarm is now ON
iot_control[3483823]: Command: trigger PRESS
iot_control[3483823]: Trigger sent
iot_control[3483823]: Command: interval 15
iot_control[3483823]: Settings: BrokerHost='192.168.1.20' BrokerPort=1883 Username='camera' DeviceName='Axis camera' TopicPrefix='camera1' IntervalSeconds=15
iot_control[3483823]: Command: alarm OFF
iot_control[3483823]: Alarm is now OFF
```

To watch the messages too, subscribe to the command and state topics in your second terminal:

```sh
docker exec mosquitto mosquitto_sub -u camera -P camera-pass \
  -t 'camera1/set/#' -t camera1/alarm -t camera1/interval -v
```

```text
camera1/set/alarm ON
camera1/alarm ON
camera1/set/trigger PRESS
camera1/set/interval 15
camera1/interval 15
camera1/set/alarm OFF
camera1/alarm OFF
```

Each command (`set/...`), except `trigger`, is followed by the app's answer on the state topic. The new interval is kept: `cam.sh params iot_control` shows `IntervalSeconds=15`, also after a restart.

## Make a rule: show the alarm on the video

The overlay text action fills in a text overlay that contains the `#D` code (`#D` is the modifier for dynamic text: the rule's action fills it in; see the [overlay modifiers](https://developer.axis.com/vapix/network-video/overlay-api/) in the VAPIX documentation). If you didn't add one in Foundations lesson 3, go to **Video -> Overlays**, add a **Text** overlay, and type `#D` in it.

1. On the camera's web page, go to **System -> Events** and open the **Rules** tab.
2. Click **Add a rule** and name it `Home Assistant alarm`.
3. Under **Condition**, pick **Alarm** in the **Application** group.
4. Under **Action**, pick **Use overlay text while the rule is active**. Choose the video channel and type `ALARM`.
5. Click **Save**.

Turn **Alarm** on in Home Assistant, and `ALARM` appears on the video until you turn it off. Any action works the same way: try **Record video while the rule is active**, or, on a camera with a status LED, **Flash status LED while the rule is active**.

For **Trigger**, a stateless event, pick an action that runs once, such as **Record video** or **Flash status LED**.

## How the code works

Open [`app/main.c`](app/main.c). It's lesson 3's app, with events from Foundations lesson 3, and three new parts.

### 1. Controls in the discovery message

```c
static json_t* control(const char* platform, const char* key, const char* name,
                       gboolean has_state) {
    ...
    json_t* component = json_pack("{s:s, s:s, s:s, s:s}", "platform", platform, "name", name,
                                  "unique_id", unique_id, "command_topic", command);
    if (has_state) {
        json_object_set_new(component, "state_topic", json_string(state));
    }
```

A control has a `command_topic`, where Home Assistant publishes what you want, and usually a `state_topic`, where the device says what it did. A button has no state. The number also gets `min`, `max`, a unit, and `"mode": "box"`, a text box instead of a slider.

Lesson 3's message had one `state_topic` for every sensor. A control with its own `state_topic` uses that instead.

### 2. Subscribe, and hand messages to the main loop

```c
MQTTClient_subscribe(app.client, commands, 1);   // camera1/set/#, QoS 1
```

`#` matches everything below `camera1/set/`, so one subscription covers all three controls, and any you add. The app subscribes each time it connects: with a clean session (the client's `cleansession` option), the broker forgets subscriptions when a client disconnects.

Paho calls `message_arrived()` on its own thread, for every message:

```c
static int message_arrived(void* context, char* topic, int length, MQTTClient_message* message) {
    ...
        Command* cmd = g_new0(Command, 1);
        cmd->command = g_strdup(topic + strlen(start));                       // "alarm"
        cmd->value   = g_strndup(message->payload, message->payloadlen);      // "ON"
        g_idle_add(handle_command, cmd);
    ...
    MQTTClient_freeMessage(&message);
    MQTTClient_free(topic);
    return 1;
}
```

It copies what it needs, and hands it to the main loop. The message isn't a C string: `g_strndup()` copies exactly `payloadlen` bytes and adds the ending zero. Returning `1` tells Paho the message is handled; the app must free it first, with Paho's own functions.

### 3. Act on a command

`handle_command()` runs on the main loop, where it's safe to send events and change settings:

```c
if (g_strcmp0(cmd->command, "alarm") == 0) {
    gboolean on = g_ascii_strcasecmp(cmd->value, "ON") == 0;
    if (on != app.alarm) {
        app.alarm = on;
        send_alarm();
        syslog(LOG_INFO, "Alarm is now %s", on ? "ON" : "OFF");
    }
    publish("alarm", on ? "ON" : "OFF", TRUE);
}
```

The state is published even when nothing changed, so Home Assistant always ends up showing the camera's real state.

For the interval, the app changes its own setting:

```c
if (ax_parameter_set(app.params, "IntervalSeconds", text, TRUE, &error)) {
    g_hash_table_replace(app.settings, g_strdup("IntervalSeconds"), g_strdup(text));
    apply_settings(NULL);
}
```

The camera saves it, so it's kept after a restart, and shows it in the app's settings. An app isn't told about changes it makes itself, so it keeps the new value itself, as the settings callback does for other changes, and calls `apply_settings()` directly, which also publishes the new state.

## Try it yourself

1. **Check the values.** Send `camera1/set/interval` a word instead of a number with `mosquitto_pub`. What happens? Make the app ignore values that aren't numbers.
2. **A light.** Add a second switch, **Light**, with its own event, and a rule with the action **Use lights while the rule is active**, on a camera with IR or white light.
3. **The camera's own subscriptions.** In **System -> MQTT**, open the **MQTT subscriptions** tab. The camera can also turn MQTT messages into events, without an app. Compare it with this lesson: when is an app worth it?
4. **Remember the alarm.** The alarm is off after a restart. Keep it in a setting, like the interval, so it survives.

## Build it with AI

An AI assistant can explain this app, change it, and help when something breaks. [Foundations lesson 6](https://axis.mohome.net/Axis_ACAP_Tutorials/06-ai/) sets up VS Code with GitHub Copilot for these repositories and shows how to review what it does; the prompts work in other AI assistants too. Try the *Change it* exercise below yourself first, then with the assistant, and compare.

**Understand it.** In **Ask** mode:

```text
Follow a press of the Alarm switch in Home Assistant through lessons/04-commands/app/main.c until the camera's event changes. Which thread runs each step?
```

**Change it.** This is exercise 1 from *Try it yourself*. In **Agent** mode:

```text
In lessons/04-commands, make the app ignore a message on the interval command topic that isn't a whole number, and log a warning instead. Then build the lesson with ./build.sh and fix any errors.
```

**Check its work** before you keep it:

- An MQTT message isn't a C string: it has a length and no closing zero. The check uses that length.
- Test it the way the exercise says, with `mosquitto_pub` and a word instead of a number, then with a number.

**When it goes wrong**, paste the exact lines, not a description of them:

```text
Sending 15 to camera1/set/interval is now rejected too:
<paste the mosquitto_pub command and the app's log>
```

> [!NOTE]
> **What we saw.** With `abc` the app logged `Ignoring interval command: value is not a whole number`; with `15` it changed the interval.

## If something goes wrong

<details>
<summary>The controls appear, but nothing happens when you use them</summary>

Check the log for `Listening for commands on camera1/set/#`. Watch `camera1/set/#` with `mosquitto_sub`: if Home Assistant's commands don't arrive there, check its MQTT integration.

</details>

<details>
<summary>The switch flips back by itself</summary>

Home Assistant shows what the app publishes on the state topic. If the app isn't connected, no state comes back, and the switch returns to its last known state.

</details>

<details>
<summary>The rule doesn't react</summary>

Check that the rule's condition is **Alarm** from **IoT 4 Commands**, and for overlay text, that a text overlay with `#D` exists.

</details>

## Next

MQTT needs a broker. In [lesson 5](../05-rest-api/README.md) the app serves its own **REST API**, and a web page that updates live, straight from the camera.
