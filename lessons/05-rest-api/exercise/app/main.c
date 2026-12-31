// IoT 5: a REST API and a live dashboard, served through the camera.
//
// Like Foundations lesson 4, the app runs a small HTTP server on
// 127.0.0.1:2305, which only the camera's reverse proxy can reach, after the
// user has logged in. The camera forwards /local/iot_api/api/... to it.
//
//   GET api/readings   the readings now, as JSON
//   GET api/settings   {"interval": 2}
//   PUT api/settings   {"interval": 5}: change IntervalSeconds
//   GET api/events     a stream that never ends: Server-Sent Events, one
//                      "data: {readings}" message every IntervalSeconds
//
// html/index.html is a dashboard that shows the stream live.

#include <axsdk/axparameter.h>
#include <gio/gio.h>
#include <glib-unix.h>
#include <glib.h>
#include <jansson.h>
#include <stdlib.h>
#include <string.h>
#include <syslog.h>

#define APP_NAME "iot_api"
#define PORT 2305
#define MAX_REQUEST 8192

typedef struct {
    AXParameter* params;
    GList* streams;  // the open api/events connections
    int new_interval;  // the setting: its newest value
    int interval;      // the one in use
    guint timer;
    gint apply_pending;
} App;

static App app;

// --- Readings (lesson 1) ----------------------------------------------------

static gchar* read_file(const char* path) {
    gchar* text = NULL;
    return g_file_get_contents(path, &text, NULL, NULL) ? text : NULL;
}

static double read_temperature(void) {
    g_autofree gchar* text = read_file("/sys/class/thermal/thermal_zone0/temp");
    return text ? atoi(text) / 1000.0 : 0;
}

static double read_cpu_load(void) {
    g_autofree gchar* text = read_file("/proc/loadavg");
    return text ? g_ascii_strtod(text, NULL) : 0;
}

static int read_memory(void) {
    g_autofree gchar* text = read_file("/proc/meminfo");
    const char* total      = text ? strstr(text, "MemTotal:") : NULL;
    const char* available  = text ? strstr(text, "MemAvailable:") : NULL;
    if (!total || !available) {
        return 0;
    }
    double t = g_ascii_strtod(total + strlen("MemTotal:"), NULL);
    double a = g_ascii_strtod(available + strlen("MemAvailable:"), NULL);
    return (int)(100.0 * (t - a) / t + 0.5);
}

static long read_uptime(void) {
    g_autofree gchar* text = read_file("/proc/uptime");
    return text ? (long)g_ascii_strtod(text, NULL) : 0;
}

// The readings as JSON text, such as {"temperature":52.0,...}. Free with free().
static char* readings_json(void) {
    // TODO 2: Build the readings object with json_pack(): temperature and cpu_load as real
    //    numbers, memory as an int and uptime as a json_int_t.
    json_t* readings = json_object();
    char* text       = json_dumps(readings, JSON_COMPACT | JSON_REAL_PRECISION(4));
    json_decref(readings);
    return text;
}

// --- HTTP ------------------------------------------------------------------

static gboolean apply_settings(gpointer user_data);

// extra: more header lines, such as "Allow: GET\r\n", or "".
static void respond_with(GOutputStream* out, const char* status, const char* extra,
                         const char* body) {
    g_autofree gchar* response =
        g_strdup_printf("HTTP/1.1 %s\r\nContent-Type: application/json\r\n"
                        "Content-Length: %zu\r\nCache-Control: no-store\r\n%s"
                        "Connection: close\r\n\r\n%s",
                        status, strlen(body), extra, body);
    g_output_stream_write_all(out, response, strlen(response), NULL, NULL, NULL);
}

static void respond(GOutputStream* out, const char* status, const char* body) {
    respond_with(out, status, "", body);
}

static void send_settings(GOutputStream* out) {
    json_t* settings = json_pack("{s:i}", "interval", app.interval);
    char* body       = json_dumps(settings, JSON_COMPACT);
    respond(out, "200 OK", body);
    free(body);
    json_decref(settings);
}

// PUT api/settings with {"interval": 5}. Jansson checks the JSON for us.
static void change_settings(GOutputStream* out, const char* body) {
    json_error_t error;
    json_t* request = json_loads(body, 0, &error);
    json_t* value   = json_object_get(request, "interval");
    // TODO 3: Refuse anything but a whole number from 1 to 3600 with 400 Bad Request: check
    //    json_is_integer() and json_integer_value().
    if (!value) {
        respond(out, "400 Bad Request", "{\"error\":\"send {\\\"interval\\\": 1 to 3600}\"}");
        json_decref(request);
        return;
    }
    g_autofree gchar* text = g_strdup_printf("%d", (int)json_integer_value(value));
    json_decref(request);
    GError* gerror = NULL;
    if (!ax_parameter_set(app.params, "IntervalSeconds", text, TRUE, &gerror)) {
        syslog(LOG_ERR, "Could not set IntervalSeconds: %s", gerror->message);
        g_error_free(gerror);
        respond(out, "500 Internal Server Error", "{\"error\":\"could not save\"}");
        return;
    }
    syslog(LOG_INFO, "IntervalSeconds set to %s through the API", text);
    // The app isn't told about its own changes: keep it and apply it now (lesson 4).
    app.new_interval = atoi(text);
    apply_settings(NULL);
    send_settings(out);
}

// GET api/events: answer with headers but no length, keep the connection,
// and write one event to it each time the timer runs (send_to_streams).
static void open_stream(GSocketConnection* connection, GOutputStream* out) {
    const char* headers = "HTTP/1.1 200 OK\r\nContent-Type: text/event-stream\r\n"
                          "Cache-Control: no-store\r\nConnection: keep-alive\r\n\r\n";
    g_autofree char* first = NULL;
    char* readings         = readings_json();
    first                  = g_strdup_printf("%sdata: %s\n\n", headers, readings);
    free(readings);
    if (g_output_stream_write_all(out, first, strlen(first), NULL, NULL, NULL)) {
        app.streams = g_list_prepend(app.streams, g_object_ref(connection));
        syslog(LOG_INFO, "Dashboard connected, %u open", g_list_length(app.streams));
    }
}

// Write text to every open stream, and forget the ones whose browser left.
static void write_to_streams(const char* text) {
    for (GList* item = app.streams; item;) {
        GList* next                   = item->next;
        GSocketConnection* connection = item->data;
        GOutputStream* out            = g_io_stream_get_output_stream(G_IO_STREAM(connection));
        if (!g_output_stream_write_all(out, text, strlen(text), NULL, NULL, NULL)) {
            // The browser left: forget the connection.
            g_io_stream_close(G_IO_STREAM(connection), NULL, NULL);
            g_object_unref(connection);
            app.streams = g_list_delete_link(app.streams, item);
            syslog(LOG_INFO, "Dashboard disconnected, %u open", g_list_length(app.streams));
        }
        item = next;
    }
}

static void send_to_streams(void) {
    if (!app.streams) {
        return;
    }
    char* readings          = readings_json();
    // TODO 6: Make one Server-Sent Event of the readings: "data: ", the JSON, and an empty line.
    g_autofree gchar* event = g_strdup("");
    free(readings);
    write_to_streams(event);
}

// Every 15 s: a comment line, which browsers ignore. It keeps quiet streams
// alive through proxies that close connections with nothing to send.
static gboolean on_ping(gpointer user_data) {
    (void)user_data;
    write_to_streams(": ping\n\n");
    return G_SOURCE_CONTINUE;
}

// Read one HTTP request and answer it (Foundations lesson 4).
static gboolean on_request(GSocketService* service, GSocketConnection* connection, GObject* source,
                           gpointer user_data) {
    (void)service;
    (void)source;
    (void)user_data;
    GInputStream* in   = g_io_stream_get_input_stream(G_IO_STREAM(connection));
    GOutputStream* out = g_io_stream_get_output_stream(G_IO_STREAM(connection));
    // Reading and writing wait for the client. Give up after 5 s, so one slow
    // client can't hold up the whole app.
    g_socket_set_timeout(g_socket_connection_get_socket(connection), 5);
    gchar buffer[MAX_REQUEST];
    gsize total = 0, header_length = 0;
    glong content_length = 0;

    while (total < sizeof(buffer) - 1) {
        gssize got = g_input_stream_read(in, buffer + total, sizeof(buffer) - 1 - total, NULL, NULL);
        if (got <= 0) {
            break;
        }
        total += got;
        buffer[total] = '\0';
        gchar* end    = strstr(buffer, "\r\n\r\n");
        if (!end) {
            continue;
        }
        header_length            = end - buffer + 4;
        g_autofree gchar* headers = g_ascii_strdown(buffer, header_length);
        gchar* field             = strstr(headers, "content-length:");
        content_length = field ? strtol(field + strlen("content-length:"), NULL, 10) : 0;
        if (total - header_length >= (gsize)content_length) {
            break;
        }
    }
    if (header_length == 0) {
        respond(out, "400 Bad Request", "{\"error\":\"bad request\"}");
        g_io_stream_close(G_IO_STREAM(connection), NULL, NULL);
        return TRUE;
    }

    // "GET /local/iot_api/api/readings HTTP/1.1": match on the end of the path,
    // without a query string such as "?x=1".
    g_auto(GStrv) parts    = g_strsplit(buffer, " ", 3);
    const char* method     = parts[0];
    g_auto(GStrv) url      = g_strsplit(parts[1] ? parts[1] : "", "?", 2);
    const char* path       = url[0] ? url[0] : "";
    g_autofree gchar* body = g_strndup(buffer + header_length, total - header_length);

    // TODO 4: Answer GET .../events with open_stream(), and return TRUE without closing the
    //    connection: the stream stays open.
    if (g_str_equal(method, "GET") && g_str_has_suffix(path, "/readings")) {
        char* readings = readings_json();
        respond(out, "200 OK", readings);
        free(readings);
    } else if (g_str_equal(method, "GET") && g_str_has_suffix(path, "/settings")) {
        send_settings(out);
    // TODO 5: Answer PUT .../settings with change_settings(), passing the request body.
    } else if (g_str_has_suffix(path, "/settings")) {
        respond_with(out, "405 Method Not Allowed", "Allow: GET, PUT\r\n",
                     "{\"error\":\"use GET or PUT\"}");
    } else if (g_str_has_suffix(path, "/readings") || g_str_has_suffix(path, "/events")) {
        respond_with(out, "405 Method Not Allowed", "Allow: GET\r\n", "{\"error\":\"use GET\"}");
    } else {
        respond(out, "404 Not Found", "{\"error\":\"not found\"}");
    }
    g_io_stream_close(G_IO_STREAM(connection), NULL, NULL);
    return TRUE;
}

// --- Settings --------------------------------------------------------------

static gboolean on_timer(gpointer user_data) {
    (void)user_data;
    send_to_streams();
    return G_SOURCE_CONTINUE;
}

static gboolean apply_settings(gpointer user_data) {
    (void)user_data;
    g_atomic_int_set(&app.apply_pending, 0);
    int interval = CLAMP(app.new_interval, 1, 3600);
    if (interval == app.interval) {
        return G_SOURCE_REMOVE;
    }
    if (app.timer) {
        g_source_remove(app.timer);
    }
    app.interval = interval;
    app.timer    = g_timeout_add_seconds(interval, on_timer, NULL);
    syslog(LOG_INFO, "Settings: IntervalSeconds=%d", interval);
    return G_SOURCE_REMOVE;
}

// Runs inside axparameter, which must not be called from here: only keep
// the value and schedule the work, for a moment later, once the camera has reported every changed
// setting (Foundations 2).
static void on_param_changed(const gchar* name, const gchar* value, gpointer user_data) {
    (void)name;  // there is only one setting
    (void)user_data;
    app.new_interval = atoi(value ? value : "");
    if (g_atomic_int_compare_and_exchange(&app.apply_pending, 0, 1)) {
        g_timeout_add(300, apply_settings, NULL);
    }
}

static gboolean on_signal(gpointer loop) {
    g_main_loop_quit(loop);
    return G_SOURCE_REMOVE;
}

int main(void) {
    openlog(APP_NAME, LOG_PID, LOG_USER);
    GError* error = NULL;
    app.params    = ax_parameter_new(APP_NAME, &error);
    if (!app.params) {
        syslog(LOG_ERR, "Could not open parameters: %s", error->message);
        return EXIT_FAILURE;
    }
    ax_parameter_register_callback(app.params, "IntervalSeconds", on_param_changed, NULL, NULL);
    // Read the setting once, here. From now on the camera sends the changes. Asking
    // again later can go wrong: if the camera is just sending a change, the app and
    // the camera wait for each other.
    g_autofree gchar* first = NULL;
    app.new_interval        = 2;
    if (ax_parameter_get(app.params, "IntervalSeconds", &first, NULL)) {
        app.new_interval = atoi(first);
    }
    apply_settings(NULL);

    // Listen on loopback only: the camera's reverse proxy is the way in.
    GSocketService* service = g_socket_service_new();
    GInetAddress* loopback  = g_inet_address_new_loopback(G_SOCKET_FAMILY_IPV4);
    GSocketAddress* address = g_inet_socket_address_new(loopback, PORT);
    if (!g_socket_listener_add_address(G_SOCKET_LISTENER(service), address, G_SOCKET_TYPE_STREAM,
                                       G_SOCKET_PROTOCOL_TCP, NULL, NULL, &error)) {
        syslog(LOG_ERR, "Could not listen on 127.0.0.1:%d: %s", PORT, error->message);
        return EXIT_FAILURE;
    }
    g_object_unref(address);
    g_object_unref(loopback);
    g_signal_connect(service, "incoming", G_CALLBACK(on_request), NULL);
    g_socket_service_start(service);
    syslog(LOG_INFO, "REST API listening on 127.0.0.1:%d", PORT);
    g_timeout_add_seconds(15, on_ping, NULL);

    GMainLoop* loop = g_main_loop_new(NULL, FALSE);
    g_unix_signal_add(SIGTERM, on_signal, loop);
    g_unix_signal_add(SIGINT, on_signal, loop);
    g_main_loop_run(loop);

    g_list_free_full(app.streams, g_object_unref);
    g_socket_service_stop(service);
    g_object_unref(service);
    ax_parameter_free(app.params);
    g_main_loop_unref(loop);
    syslog(LOG_INFO, "Stopped");
    return EXIT_SUCCESS;
}
