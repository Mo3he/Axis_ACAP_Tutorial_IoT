// IoT 1: send the camera's readings as events, and let the camera's own MQTT
// client publish them. This app has no MQTT code at all.
//
//   Reading   stateless: sent every IntervalSeconds, with the temperature,
//             CPU load and memory use as data.
//   Hot       stateful: on while the temperature is above HotTemperature.
//
// The camera's MQTT client (System -> MQTT) publishes any event that matches
// one of its event filters, so the same events can also trigger rules.

#include <axsdk/axevent.h>
#include <axsdk/axparameter.h>
#include <glib-unix.h>
#include <glib.h>
#include <stdlib.h>
#include <string.h>
#include <syslog.h>

#define APP_NAME "iot_events"
#define APP_LABEL "IoT 1 Events"

typedef struct {
    AXParameter* params;
    GHashTable* settings;  // the settings: name -> newest value
    AXEventHandler* events;
    guint reading_id;
    guint hot_id;
    guint timer;
    int interval;
    int hot_limit;
    gboolean hot;
    gint apply_pending;
} App;

// --- Readings ------------------------------------------------------------

static gchar* read_file(const char* path) {
    gchar* text = NULL;
    return g_file_get_contents(path, &text, NULL, NULL) ? text : NULL;
}

// Degrees Celsius. The kernel reports thousandths of a degree.
static double read_temperature(void) {
    g_autofree gchar* text = read_file("/sys/class/thermal/thermal_zone0/temp");
    return text ? atoi(text) / 1000.0 : 0;
}

// The one-minute load average: "0.52 0.48 0.40 ..."
static double read_cpu_load(void) {
    g_autofree gchar* text = read_file("/proc/loadavg");
    return text ? g_ascii_strtod(text, NULL) : 0;
}

// Percent of memory in use.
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

// --- Events (Foundations lesson 3) ----------------------------------------

static AXEventKeyValueSet* new_topic(const char* event, const char* label) {
    AXEventKeyValueSet* set = ax_event_key_value_set_new();
    ax_event_key_value_set_add_key_value(set, "topic0", "tnsaxis", "CameraApplicationPlatform",
                                         AX_VALUE_TYPE_STRING, NULL);
    ax_event_key_value_set_add_key_value(set, "topic1", "tnsaxis", APP_NAME, AX_VALUE_TYPE_STRING,
                                         NULL);
    ax_event_key_value_set_add_nice_names(set, "topic1", "tnsaxis", APP_NAME, APP_LABEL, NULL);
    ax_event_key_value_set_add_key_value(set, "topic2", "tnsaxis", event, AX_VALUE_TYPE_STRING,
                                         NULL);
    ax_event_key_value_set_add_nice_names(set, "topic2", "tnsaxis", event, label, NULL);
    return set;
}

static guint declare(AXEventHandler* handler, AXEventKeyValueSet* set, gboolean stateless) {
    guint id      = 0;
    GError* error = NULL;
    if (!ax_event_handler_declare(handler, set, stateless, &id, NULL, NULL, &error)) {
        syslog(LOG_ERR, "Could not declare event: %s", error->message);
        exit(EXIT_FAILURE);
    }
    ax_event_key_value_set_free(set);
    return id;
}

static void send(App* app, guint id, AXEventKeyValueSet* values) {
    GError* error  = NULL;
    AXEvent* event = ax_event_new2(values, NULL);
    if (!ax_event_handler_send_event(app->events, id, event, &error)) {
        syslog(LOG_WARNING, "Could not send event: %s", error->message);
        g_error_free(error);
    }
    ax_event_free(event);
    ax_event_key_value_set_free(values);
}

static void send_hot(App* app) {
    AXEventKeyValueSet* set = ax_event_key_value_set_new();
    ax_event_key_value_set_add_key_value(set, "active", NULL, &app->hot, AX_VALUE_TYPE_BOOL, NULL);
    send(app, app->hot_id, set);
}

// --- Settings --------------------------------------------------------------

// The newest value of a setting, as the camera sent it.
static int get_int(App* app, const char* name, int fallback) {
    const gchar* value = g_hash_table_lookup(app->settings, name);
    return value ? atoi(value) : fallback;
}

// Every IntervalSeconds: read, send a Reading, and update Hot if it changed.
static gboolean on_timer(gpointer user_data) {
    App* app           = user_data;
    double temperature = read_temperature();
    double cpu_load    = read_cpu_load();
    int memory         = read_memory();

    AXEventKeyValueSet* set = ax_event_key_value_set_new();
    ax_event_key_value_set_add_key_value(set, "Temperature", NULL, &temperature,
                                         AX_VALUE_TYPE_DOUBLE, NULL);
    ax_event_key_value_set_add_key_value(set, "CpuLoad", NULL, &cpu_load, AX_VALUE_TYPE_DOUBLE,
                                         NULL);
    ax_event_key_value_set_add_key_value(set, "Memory", NULL, &memory, AX_VALUE_TYPE_INT, NULL);
    send(app, app->reading_id, set);
    syslog(LOG_INFO, "Reading: temperature %.1f °C, CPU load %.2f, memory %d %%", temperature,
           cpu_load, memory);

    gboolean hot = temperature > app->hot_limit;
    if (hot != app->hot) {
        app->hot = hot;
        send_hot(app);
        syslog(LOG_INFO, "Hot is now %s", hot ? "ON" : "OFF");
    }
    return G_SOURCE_CONTINUE;
}

// Use the kept settings, and act only on what changed.
static gboolean apply_settings(gpointer user_data) {
    App* app = user_data;
    g_atomic_int_set(&app->apply_pending, 0);
    int interval  = CLAMP(get_int(app, "IntervalSeconds", 10), 1, 3600);
    int hot_limit = get_int(app, "HotTemperature", 70);
    if (interval == app->interval && hot_limit == app->hot_limit) {
        return G_SOURCE_REMOVE;
    }
    if (interval != app->interval) {
        if (app->timer) {
            g_source_remove(app->timer);
        }
        app->timer = g_timeout_add_seconds(interval, on_timer, app);
    }
    app->interval  = interval;
    app->hot_limit = hot_limit;
    syslog(LOG_INFO, "Settings: IntervalSeconds=%d HotTemperature=%d", interval, hot_limit);
    return G_SOURCE_REMOVE;
}

// Runs inside axparameter, which must not be called from here: only keep
// the value and schedule the work, for a moment later, once the camera has reported every changed
// setting (Foundations 2).
static void on_param_changed(const gchar* name, const gchar* value, gpointer user_data) {
    App* app = user_data;
    // Keep the new value. The name comes as root.<app>.<setting>.
    const char* dot = strrchr(name, '.');
    g_hash_table_replace(app->settings, g_strdup(dot ? dot + 1 : name),
                         g_strdup(value ? value : ""));
    if (g_atomic_int_compare_and_exchange(&app->apply_pending, 0, 1)) {
        g_timeout_add(300, apply_settings, app);
    }
}

// Watches a setting and reads its first value. From then on the camera sends the
// changes. Asking again later can go wrong: if the camera is just sending a
// change, the app and the camera wait for each other.
static void watch_setting(App* app, const char* name) {
    gchar* value = NULL;
    ax_parameter_register_callback(app->params, name, on_param_changed, app, NULL);
    if (ax_parameter_get(app->params, name, &value, NULL)) {
        g_hash_table_replace(app->settings, g_strdup(name), value);
    }
}

static gboolean on_start(gpointer user_data) {
    send_hot(user_data);
    apply_settings(user_data);
    on_timer(user_data);
    return G_SOURCE_REMOVE;
}

static gboolean on_signal(gpointer loop) {
    g_main_loop_quit(loop);
    return G_SOURCE_REMOVE;
}

int main(void) {
    openlog(APP_NAME, LOG_PID, LOG_USER);
    App app       = {0};
    GError* error = NULL;

    app.params = ax_parameter_new(APP_NAME, &error);
    if (!app.params) {
        syslog(LOG_ERR, "Could not open parameters: %s", error->message);
        return EXIT_FAILURE;
    }
    app.settings = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, g_free);
    app.events   = ax_event_handler_new();

    // Stateless event with three data fields.
    double zero             = 0;
    gint none               = 0;
    AXEventKeyValueSet* set = new_topic("Reading", "Reading");
    ax_event_key_value_set_add_key_value(set, "Temperature", NULL, &zero, AX_VALUE_TYPE_DOUBLE,
                                         NULL);
    ax_event_key_value_set_mark_as_data(set, "Temperature", NULL, NULL);
    ax_event_key_value_set_add_key_value(set, "CpuLoad", NULL, &zero, AX_VALUE_TYPE_DOUBLE, NULL);
    ax_event_key_value_set_mark_as_data(set, "CpuLoad", NULL, NULL);
    ax_event_key_value_set_add_key_value(set, "Memory", NULL, &none, AX_VALUE_TYPE_INT, NULL);
    ax_event_key_value_set_mark_as_data(set, "Memory", NULL, NULL);
    app.reading_id = declare(app.events, set, TRUE);

    // Stateful event: "active" is the state.
    gboolean off = FALSE;
    set          = new_topic("Hot", "Hot");
    ax_event_key_value_set_add_key_value(set, "active", NULL, &off, AX_VALUE_TYPE_BOOL, NULL);
    ax_event_key_value_set_mark_as_data(set, "active", NULL, NULL);
    app.hot_id = declare(app.events, set, FALSE);

    watch_setting(&app, "IntervalSeconds");
    watch_setting(&app, "HotTemperature");

    // Give the event system a moment to publish the declarations, then send
    // the starting state of Hot and the first reading.
    g_timeout_add_seconds(2, on_start, &app);

    GMainLoop* loop = g_main_loop_new(NULL, FALSE);
    g_unix_signal_add(SIGTERM, on_signal, loop);
    g_unix_signal_add(SIGINT, on_signal, loop);
    g_main_loop_run(loop);

    // The events are not undeclared here, nor the handler freed: with the main
    // loop stopped, those calls wait 2 seconds for each event. The camera
    // removes the events when the app is gone.
    ax_parameter_free(app.params);
    g_hash_table_unref(app.settings);
    g_main_loop_unref(loop);
    syslog(LOG_INFO, "Stopped");
    return EXIT_SUCCESS;
}
