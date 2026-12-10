# Exercise: 05-rest-api

This is the lesson's app with 6 pieces taken out. Fill in each TODO, then build and install it as in the lesson. The [lesson](../README.md#build-it-yourself) explains each step; the finished code is in [../app](../app).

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


To compare your files with the lesson's, run `./check.sh` in this folder. It shows only the lines that differ.

This folder is generated from the lesson by `tools/exercises.mjs`; change the lesson and `exercise.json`, not these files.
