---
title: REST API and live dashboard
summary: Serve your own REST API from the camera, stream readings live with Server-Sent Events, and build a dashboard page that updates by itself. No broker needed.
time: 45 to 90 minutes
needs: Lesson 3 (for the Jansson JSON library), and Foundations lesson 4
code: yes
---

# Lesson 5: REST API and live dashboard

## What you'll learn

- How to design a small **REST API**: resources, methods and JSON
- How to read and check JSON that a client sends, with **Jansson**
- How **Server-Sent Events** (SSE) stream data to a browser over one long HTTP response
- How to build a **dashboard** page that updates live, served by the camera

## The idea

MQTT is great when many devices report to one place. Sometimes you just want to ask the camera directly: a script, another server or a web page sends an HTTP request, and gets JSON back. That's a **REST API**.

This lesson's app serves one, through the camera's reverse proxy, as in [Foundations lesson 4](https://axis.mohome.net/Axis_ACAP_Tutorials/04-web-ui/). The camera checks the login and handles HTTPS; the app only answers.

![The app's dashboard page in your browser, or curl or a script, sends a request to /local/iot_api/api/ on the camera. The camera's web server checks the login and forwards it to your app iot_api on port 2305. The app answers api/readings and api/settings with JSON, and api/events with a live stream of readings, and the web server passes the answer back. No broker is needed.](images/how-it-works.webp)

| Request | Answer |
| --- | --- |
| `GET api/readings` | The readings now: `{"temperature":52.0,"cpu_load":1.4,"memory":86,"uptime":385099}` |
| `GET api/settings` | `{"interval":2}` |
| `PUT api/settings` with `{"interval":5}` | Changes `IntervalSeconds`, and answers with the new settings |
| `GET api/events` | A **stream**: a new `data: {readings}` line every `IntervalSeconds`, until you close it |

Asking again and again for news is called **polling**. `api/events` is the opposite: the client asks once, and the camera keeps the answer open and adds to it whenever there's something new. Browsers support this out of the box, as **Server-Sent Events**, so the dashboard page needs no library.

![The Camera dashboard page: Live, tiles with Temperature 52.0 °C, CPU load 2.12, Memory 86 % and Uptime 4d 11:02, a line graph of the CPU load, and a setting for how often to send a reading](images/dashboard.webp "The dashboard, in the camera's web page")

## Build, install and run

This app doesn't use MQTT, so the broker isn't needed. If you opened a new terminal, load `camera.env` first. Then stop lesson 4's app, move to this lesson's folder, and build, install and start the app:

<!-- tabs:install -->
### cam.sh

```sh
cam.sh stop iot_control
cd ~/acap/Axis_ACAP_Tutorial_IoT/lessons/05-rest-api
./build.sh
cam.sh install build/IoT_5_REST_API_1_0_2_aarch64.eap
cam.sh start iot_api
cam.sh logs iot_api
```

### curl

```sh
curl --anyauth -u "$CAM_USER:$CAM_PASS" \
  "http://$CAM/axis-cgi/applications/control.cgi?action=stop&package=iot_control"
cd ~/acap/Axis_ACAP_Tutorial_IoT/lessons/05-rest-api
./build.sh
curl --anyauth -u "$CAM_USER:$CAM_PASS" -F packfil=@build/IoT_5_REST_API_1_0_2_aarch64.eap \
  "http://$CAM/axis-cgi/applications/upload.cgi"
curl --anyauth -u "$CAM_USER:$CAM_PASS" \
  "http://$CAM/axis-cgi/applications/control.cgi?action=start&package=iot_api"
curl -s --anyauth -u "$CAM_USER:$CAM_PASS" \
  "http://$CAM/axis-cgi/admin/systemlog.cgi" | grep -i iot_api
```
<!-- /tabs -->

## What you should see

The app logs this:

```text
iot_api[3485873]: Settings: IntervalSeconds=2
iot_api[3485873]: REST API listening on 127.0.0.1:2305
```

## Use the API

The API is yours, not VAPIX, so there's no `cam.sh` command for it: use `curl`, like any other client would. Every request goes through the camera, at `/local/iot_api/api/...`, with your camera login.

Read the readings:

```sh
curl --anyauth -u "$CAM_USER:$CAM_PASS" "http://$CAM/local/iot_api/api/readings"
```

```text
{"temperature":53.0,"cpu_load":3.54,"memory":87,"uptime":385099}
```

Change a setting with `PUT`, and JSON in the body:

```sh
curl --anyauth -u "$CAM_USER:$CAM_PASS" -X PUT -d '{"interval":1}' \
  "http://$CAM/local/iot_api/api/settings"
```

```text
{"interval":1}
```

Send something the app can't use, and it says so, with the HTTP status **400 Bad Request**:

```sh
curl --anyauth -u "$CAM_USER:$CAM_PASS" -X PUT -d 'nonsense' \
  "http://$CAM/local/iot_api/api/settings"
```

```text
{"error":"send {\"interval\": 1 to 3600}"}
```

Now open the stream. `-N` tells `curl` to print what arrives at once, instead of waiting for the end. Stop it with **Ctrl+C**:

```sh
curl -N --anyauth -u "$CAM_USER:$CAM_PASS" "http://$CAM/local/iot_api/api/events"
```

```text
data: {"temperature":53.0,"cpu_load":3.54,"memory":87,"uptime":385100}

data: {"temperature":53.0,"cpu_load":3.54,"memory":87,"uptime":385101}

data: {"temperature":52.0,"cpu_load":3.33,"memory":87,"uptime":385102}
```

One line a second, as long as you keep it open. The app's log shows the stream opening and closing:

```text
iot_api[3485873]: IntervalSeconds set to 1 through the API
iot_api[3485873]: Settings: IntervalSeconds=1
iot_api[3485873]: Dashboard connected, 1 open
iot_api[3485873]: Dashboard disconnected, 0 open
```

Set the interval back to 2: `-d '{"interval":2}'`.

## Open the dashboard

On the camera's web page, go to **Apps**, and click **Open** on **IoT 5 REST API**. The dashboard shows **Live**, and the tiles and the graph update every two seconds. Change the interval and click **Save**: the updates speed up or slow down. Stop the app, and the page says **Connection lost, reconnecting...**; start it again, and it continues by itself.

## How the code works

Open [`app/main.c`](app/main.c). The HTTP server is Foundations lesson 4's; what's new is the API, and the stream.

### 1. Routes

```c
if (g_str_equal(method, "GET") && g_str_has_suffix(path, "/events")) {
    open_stream(connection, out);
    return TRUE;  // keep the connection open
}
if (g_str_equal(method, "GET") && g_str_has_suffix(path, "/readings")) {
    ...
} else if (g_str_equal(method, "GET") && g_str_has_suffix(path, "/settings")) {
    send_settings(out);
} else if (g_str_equal(method, "PUT") && g_str_has_suffix(path, "/settings")) {
    change_settings(out, body);
}
```

Each **resource** (`readings`, `settings`, `events`) has a path, and the **method** says what to do with it: `GET` reads, `PUT` replaces. Every answer is JSON, with an HTTP status that says how it went:

- `200 OK`: it worked.
- `400 Bad Request`: the request is wrong.
- `405 Method Not Allowed`, with an `Allow` header: the path exists but not for that method (such as `DELETE api/settings`).
- `404 Not Found`: an unknown path.

A query string, such as `?x=1`, is ignored.

### 2. Read JSON safely

```c
json_t* request = json_loads(body, 0, &error);
json_t* value   = json_object_get(request, "interval");
if (!json_is_integer(value) || json_integer_value(value) < 1 ||
    json_integer_value(value) > 3600) {
    respond(out, "400 Bad Request", ...);
```

Never trust what a client sends. `json_loads()` returns `NULL` for anything that isn't JSON, `json_object_get()` returns `NULL` if there's no `interval`, and `json_is_integer()` is false for `NULL`. So one check covers bad JSON, a missing field, a field of the wrong type and a value out of range.

### 3. A response that doesn't end

```c
const char* headers = "HTTP/1.1 200 OK\r\nContent-Type: text/event-stream\r\n"
                      "Cache-Control: no-store\r\nConnection: keep-alive\r\n\r\n";
...
app.streams = g_list_prepend(app.streams, g_object_ref(connection));
```

A normal answer says how long it is (`Content-Length`) and closes the connection. A stream sends headers without a length, with the type `text/event-stream`, and keeps the connection: the app adds a reference to it and keeps it in a list.

Every `IntervalSeconds`, `send_to_streams()` writes one event to each connection in the list:

```text
data: {"temperature":52.0,"cpu_load":3.33,"memory":87,"uptime":385102}

```

The format is that simple: `data:`, the message, and an empty line to end it. When a write fails, the browser has left, and the app closes the connection and drops it from the list.

Two details keep this robust:

- Every 15 seconds the app also writes `: ping`, a comment line that browsers ignore, so a stream with a long interval never looks idle to a proxy.
- Every connection has a 5-second timeout (`g_socket_set_timeout()`), because the app reads and writes while the main loop waits: a client that stops answering mustn't hold up everything else.

### 4. The dashboard

The page, [`app/html/index.html`](app/html/index.html), is served by the camera at `/local/iot_api/index.html` (manifest: `settingPage`). Its script does three things:

```js
events = new EventSource("api/events");
events.onmessage = (event) => {
  const r = JSON.parse(event.data);
  $("temperature").textContent = `${r.temperature.toFixed(1)} °C`;
  ...
};
events.onerror = () => {
  ...
  if (events.readyState === EventSource.CLOSED) setTimeout(connect, 5000);
};
```

- `EventSource` opens the stream and calls `onmessage` with each event's `data`. If the network drops, it reconnects by itself. But if the camera answers with an error, as it does while the app is stopped, it gives up for good (`readyState` is `CLOSED`); the page then calls `connect()` again after five seconds.
- It draws the last 60 CPU loads on a `<canvas>`.
- The form reads the settings with `fetch("api/settings")`, and saves them with `fetch` and `method: "PUT"`.

The paths have no leading `/`, so `api/events` is relative to the page: `/local/iot_api/api/events`.

## Try it yourself

1. **Another resource.** Add `GET api/uptime`, which answers `{"uptime": ...}`.
2. **From a script.** Read `api/readings` every minute from Python or a shell script on your computer, and append it to a file.
3. **Into Home Assistant.** Home Assistant can poll a REST API too: look up its **RESTful Sensor**. How does that compare with lesson 3?
4. **For viewers.** Change `"access"` in the manifest's `reverseProxy` to `"viewer"`. Who can open the dashboard now, and who can change the interval? Is that what you want?

## Build it yourself

Would you rather write the code than read it? The `exercise` folder is this lesson's app with the important pieces taken out, and a `TODO` comment where each one was. Fill them in, with *How the code works* above as your guide, then build and install it as before:

```sh
cd ~/acap/Axis_ACAP_Tutorial_IoT/lessons/05-rest-api/exercise
./build.sh
```

<!-- exercise-steps -->

1. `app/Makefile`: Add jansson, the JSON library, to the libraries the app uses.

   <details><summary>Hint</summary>

   The SDK has jansson, so pkg-config finds it by that name: nothing to build.

   </details>

2. `app/main.c`: Build the readings object with json_pack(): temperature and cpu_load as real numbers, memory as an int and uptime as a json_int_t.

   <details><summary>Hint</summary>

   In a json_pack() format, {...} is an object, s a key, f a real number, i an int and I a json_int_t. Each s is followed by its value.

   </details>

3. `app/main.c`: Refuse anything but a whole number from 1 to 3600 with 400 Bad Request: check json_is_integer() and json_integer_value().

   <details><summary>Hint</summary>

   json_object_get() returns NULL when the key is missing or the body isn't JSON, and json_is_integer(NULL) is false: one check covers all of these.

   </details>

4. `app/main.c`: Answer GET .../events with open_stream(), and return TRUE without closing the connection: the stream stays open.

   <details><summary>Hint</summary>

   Every other route ends with g_io_stream_close(). This one must not reach it: open_stream() keeps the connection in app.streams.

   </details>

5. `app/main.c`: Answer PUT .../settings with change_settings(), passing the request body.

   <details><summary>Hint</summary>

   It goes before the route that answers 405 for other methods on /settings: the first route that matches answers.

   </details>

6. `app/main.c`: Make one Server-Sent Event of the readings: "data: ", the JSON, and an empty line.

   <details><summary>Hint</summary>

   An event ends with an empty line, so the text ends with two newlines. open_stream() sends the first event the same way.

   </details>

<!-- /exercise-steps -->

TODO 1 is in the Makefile: until it's done, the build ends with `undefined reference to 'json_pack'`, from jansson. After that the app builds and starts, but `api/readings` answers `{}` until TODO 2, and `api/events` and `PUT api/settings` answer `405 Method Not Allowed` until TODOs 4 and 5. Stuck? Open a step's hint above, or run `./check.sh` in the `exercise` folder: it shows only the lines where your files differ from the lesson's. The finished code is in [`app/`](app/).

## Build it with AI

An AI assistant can explain this app, change it, and help when something breaks. [Foundations lesson 6](https://axis.mohome.net/Axis_ACAP_Tutorials/06-ai/) sets up VS Code with GitHub Copilot for these repositories and shows how to review what it does; the prompts work in other AI assistants too. Try the *Change it* exercise below yourself first, then with the assistant, and compare.

**Understand it.** In **Ask** mode:

```text
How does lessons/05-rest-api serve its dashboard and API behind the camera's login? What does reverseProxy in the manifest do?
```

**Change it.** This is exercise 1 from *Try it yourself*. In **Agent** mode:

```text
In lessons/05-rest-api, add GET api/uptime, which answers {"uptime": <seconds>} with the camera's uptime. Then build the lesson with ./build.sh and fix any errors.
```

**Check its work** before you keep it:

- The answer is built with Jansson, and other methods on the new path get 405, like the existing ones.
- Test it through the camera, with the same login as the dashboard: `curl --anyauth -u "$CAM_USER:$CAM_PASS" "http://$CAM/local/iot_api/api/uptime"`.

**When it goes wrong**, paste the exact lines, not a description of them:

```text
The new path answers 404 through the camera:
<paste the curl command and its output, and the app's log>
```

> [!NOTE]
> **What we saw.** On our camera `api/uptime` answered `{"uptime":438125}`, and a POST got 405.

## If something goes wrong

<details>
<summary><code>curl</code> prints the events in bursts, not one at a time</summary>

Add `-N`: without it, `curl` collects output before printing it.

</details>

<details>
<summary><code>404 Not Found</code> from the camera, not from the app</summary>

The path must start with `/local/iot_api/api/`, and the app must run. Check `cam.sh logs iot_api` for `REST API listening`.

</details>

<details>
<summary><code>Could not listen on 127.0.0.1:2305</code></summary>

Another app uses port 2305. Change `PORT` in `main.c` and `target` in the manifest to another free port, such as 2306, and build again.

</details>

## Axis's examples

Axis's own example code for the same thing, to compare with:

- [`web-server`](https://github.com/AxisCommunications/acap-native-sdk-examples/tree/main/web-server): a web server behind the camera's reverse proxy.

## Next

You've completed the IoT track: the camera publishes over MQTT, appears in Home Assistant, takes commands, and serves its own API. Combine them: the [computer vision track](https://axis.mohome.net/Axis_ACAP_Tutorial_CV/) can detect objects; send what it finds to Home Assistant, and let it act.
