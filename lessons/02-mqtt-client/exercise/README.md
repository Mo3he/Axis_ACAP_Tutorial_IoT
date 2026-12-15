# Exercise: 02-mqtt-client

This is the lesson's app with 6 pieces taken out. Fill in each TODO, then build and install it as in the lesson. The [lesson](../README.md#build-it-yourself) explains each step; the finished code is in [../app](../app).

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

To compare your files with the lesson's, run `./check.sh` in this folder. It shows only the lines that differ.

This folder is generated from the lesson by `tools/exercises.mjs`; change the lesson and `exercise.json`, not these files.
