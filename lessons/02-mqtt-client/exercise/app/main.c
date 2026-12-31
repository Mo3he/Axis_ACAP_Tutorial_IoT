// IoT 2: the app's own MQTT client.
//
// The app connects to the broker in its settings and publishes the camera's
// readings as one JSON message, on a topic you choose:
//
//   <TopicPrefix>/readings   {"temperature":52.0,"cpu_load":1.40,"memory":86}
//   <TopicPrefix>/status     online, or offline (retained)
//
// MQTT comes from the Eclipse Paho MQTT C library, which the Dockerfile builds
// and links into the app. Paho runs its own thread for the network; the app
// does everything else on the GLib main loop, as in every lesson.

#include <MQTTClient.h>
#include <axsdk/axparameter.h>
#include <glib-unix.h>
#include <glib.h>
#include <stdlib.h>
#include <string.h>
#include <syslog.h>

#define APP_NAME "iot_mqtt"
#define RETRY_SECONDS 10

typedef struct {
    AXParameter* params;
    GHashTable* settings;  // the settings: name -> newest value
    MQTTClient client;
    gboolean connected;
    gchar* server;  // tcp://host:port
    gchar* username;
    gchar* password;
    gchar* prefix;
    int interval;
    guint publish_timer;
    guint retry_timer;
    guint generation;  // counts clients, so a late report from an old one is ignored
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

// --- MQTT ----------------------------------------------------------------

static gboolean try_connect(gpointer user_data);

// Publish one message. QoS 1: the broker confirms it got it.
static gboolean publish(const char* subtopic, const char* payload, gboolean retained) {
    g_autofree gchar* topic = g_strdup_printf("%s/%s", app.prefix, subtopic);
    MQTTClient_deliveryToken token;
    // TODO 5: Publish payload on topic with MQTTClient_publish(): its length, QoS 1, retained as
    //    asked, and &token. Keep its result in rc.
    int rc = MQTTCLIENT_FAILURE;
    if (rc != MQTTCLIENT_SUCCESS) {
        syslog(LOG_WARNING, "Could not publish to %s: %s", topic, MQTTClient_strerror(rc));
        return FALSE;
    }
    return TRUE;
}

// Called on the main loop when Paho reports a lost connection. The report
// may come from a client that has been replaced since: then ignore it.
static gboolean on_lost(gpointer user_data) {
    if (GPOINTER_TO_UINT(user_data) == app.generation && app.connected) {
        app.connected = FALSE;
        syslog(LOG_WARNING, "Lost the connection to the broker, retrying every %d s",
               RETRY_SECONDS);
        app.retry_timer = g_timeout_add_seconds(RETRY_SECONDS, try_connect, NULL);
    }
    return G_SOURCE_REMOVE;
}

// Paho's callbacks run on Paho's own thread: only hand the work to the main
// loop, like the axparameter callback in Foundations lesson 2.
static void connection_lost(void* context, char* cause) {
    (void)cause;
    // TODO 6: Paho calls this on its own thread: hand the work to the main loop with g_idle_add(),
    //    so on_lost runs there with context.
}

static int message_arrived(void* context, char* topic, int length, MQTTClient_message* message) {
    (void)context;
    (void)length;
    MQTTClient_freeMessage(&message);
    MQTTClient_free(topic);
    return 1;  // 1: handled, Paho may forget it
}

// MQTTClient_connect() returns Paho's own errors (below 0), or the broker's
// answer when it refuses the connection (1 to 5).
static const char* connect_error(int rc) {
    switch (rc) {
        case 1: return "the broker doesn't support this MQTT version";
        case 2: return "the broker rejected the client ID";
        case 3: return "the broker is unavailable";
        case 4: return "wrong user name or password";
        case 5: return "not authorized (check Username and Password)";
        case MQTTCLIENT_FAILURE: return "the connection failed (check the address, port and login)";
        default: return MQTTClient_strerror(rc);
    }
}

// Connect, with a "last will": if the camera disappears without saying
// goodbye, the broker publishes "offline" on its behalf.
static gboolean try_connect(gpointer user_data) {
    (void)user_data;
    app.retry_timer = 0;
    g_autofree gchar* status = g_strdup_printf("%s/status", app.prefix);

    MQTTClient_willOptions will    = MQTTClient_willOptions_initializer;
    // TODO 3: Fill in the last will: if the camera disappears without saying goodbye, the broker
    //    publishes "offline" on the status topic, retained, with QoS 1.
    MQTTClient_connectOptions opts = MQTTClient_connectOptions_initializer;
    opts.keepAliveInterval         = 30;
    opts.cleansession              = 1;
    opts.connectTimeout            = 5;
    // MQTT 3.1.1 only: by default Paho retries a refused login with MQTT 3.1,
    // and then reports only that the connection failed, not why.
    opts.MQTTVersion               = MQTTVERSION_3_1_1;
    // TODO 4: Give the connection options the last will.
    opts.username                  = *app.username ? app.username : NULL;
    opts.password                  = *app.password ? app.password : NULL;

    int rc = MQTTClient_connect(app.client, &opts);
    if (rc != MQTTCLIENT_SUCCESS) {
        syslog(LOG_WARNING, "Could not connect to %s: %s, retrying in %d s", app.server,
               connect_error(rc), RETRY_SECONDS);
        app.retry_timer = g_timeout_add_seconds(RETRY_SECONDS, try_connect, NULL);
        return G_SOURCE_REMOVE;
    }
    app.connected = TRUE;
    syslog(LOG_INFO, "Connected to %s", app.server);
    publish("status", "online", TRUE);
    return G_SOURCE_REMOVE;
}

static void disconnect(void) {
    if (app.retry_timer) {
        g_source_remove(app.retry_timer);
        app.retry_timer = 0;
    }
    if (app.client) {
        if (app.connected) {
            // Say goodbye ourselves: a clean disconnect doesn't trigger the will.
            publish("status", "offline", TRUE);
            MQTTClient_disconnect(app.client, 1000);
        }
        MQTTClient_destroy(&app.client);
        app.client = NULL;
    }
    app.connected = FALSE;
}

static void start_client(void) {
    disconnect();
    if (!*app.server) {
        syslog(LOG_INFO, "Set BrokerHost to connect to a broker");
        return;
    }
    // The client ID must be unique on the broker; the camera's host name is.
    g_autofree gchar* client_id = g_strdup_printf("%s-%s", APP_NAME, g_get_host_name());
    // TODO 2: Create the client with MQTTClient_create(): into app.client, for app.server, with
    //    client_id, and without persistence. Keep its result in rc.
    int rc = MQTTCLIENT_FAILURE;
    if (rc != MQTTCLIENT_SUCCESS) {
        syslog(LOG_ERR, "Could not create the MQTT client for %s: %s", app.server,
               MQTTClient_strerror(rc));
        app.client = NULL;
        return;
    }
    app.generation++;
    MQTTClient_setCallbacks(app.client, GUINT_TO_POINTER(app.generation), connection_lost,
                            message_arrived, NULL);
    try_connect(NULL);
}

// --- Publishing ------------------------------------------------------------

static gboolean on_publish_timer(gpointer user_data) {
    (void)user_data;
    if (!app.connected) {
        return G_SOURCE_CONTINUE;
    }
    g_autofree gchar* json =
        g_strdup_printf("{\"temperature\":%.1f,\"cpu_load\":%.2f,\"memory\":%d}",
                        read_temperature(), read_cpu_load(), read_memory());
    if (publish("readings", json, FALSE)) {
        syslog(LOG_INFO, "Published %s/readings %s", app.prefix, json);
    }
    return G_SOURCE_CONTINUE;
}

// --- Settings --------------------------------------------------------------

// Asks the camera for a setting. Only at the start: later the camera may just be
// sending a change, and then the app and the camera wait for each other.
static gchar* get_param(const char* name) {
    gchar* value = NULL;
    return ax_parameter_get(app.params, name, &value, NULL) ? value : g_strdup("");
}

// A copy of the newest value of a setting, without spaces around it.
static gchar* get_setting(const char* name) {
    const gchar* value = g_hash_table_lookup(app.settings, name);
    return g_strstrip(g_strdup(value ? value : ""));
}

// Use the kept settings; reconnect only if the connection settings changed.
static gboolean apply_settings(gpointer user_data) {
    (void)user_data;
    g_atomic_int_set(&app.apply_pending, 0);
    g_autofree gchar* host  = get_setting("BrokerHost");
    g_autofree gchar* port  = get_setting("BrokerPort");
    g_autofree gchar* user  = get_setting("Username");
    g_autofree gchar* pass  = get_setting("Password");
    g_autofree gchar* pre   = get_setting("TopicPrefix");
    g_autofree gchar* every = get_setting("IntervalSeconds");
    g_autofree gchar* server =
        *host ? g_strdup_printf("tcp://%s:%s", host, port) : g_strdup("");
    if (!*pre) {
        g_free(pre);
        pre = g_strdup("camera1");
    }
    int interval = CLAMP(atoi(every), 1, 3600);

    gboolean reconnect = g_strcmp0(server, app.server) || g_strcmp0(user, app.username) ||
                         g_strcmp0(pass, app.password) || g_strcmp0(pre, app.prefix);
    if (!reconnect && interval == app.interval) {
        return G_SOURCE_REMOVE;
    }
    syslog(LOG_INFO, "Settings: BrokerHost='%s' BrokerPort=%s Username='%s' TopicPrefix='%s' "
           "IntervalSeconds=%d", host, port, user, pre, interval);
    if (interval != app.interval) {
        if (app.publish_timer) {
            g_source_remove(app.publish_timer);
        }
        app.publish_timer = g_timeout_add_seconds(interval, on_publish_timer, NULL);
        app.interval      = interval;
    }
    if (reconnect) {
        disconnect();  // with the old prefix, before it changes
        g_free(app.server);
        g_free(app.username);
        g_free(app.password);
        g_free(app.prefix);
        app.server   = g_steal_pointer(&server);
        app.username = g_steal_pointer(&user);
        app.password = g_steal_pointer(&pass);
        app.prefix   = g_steal_pointer(&pre);
        start_client();
    }
    return G_SOURCE_REMOVE;
}

// Runs inside axparameter, which must not be called from here: only keep
// the value and schedule the work, for a moment later, once the camera has reported every changed
// setting (Foundations 2).
static void on_param_changed(const gchar* name, const gchar* value, gpointer user_data) {
    (void)user_data;
    // Keep the new value. The name comes as root.<app>.<setting>.
    const char* dot = strrchr(name, '.');
    g_hash_table_replace(app.settings, g_strdup(dot ? dot + 1 : name),
                         g_strdup(value ? value : ""));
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
    app.settings = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, g_free);
    const char* names[] = {"BrokerHost", "BrokerPort", "Username",
                           "Password",   "TopicPrefix", "IntervalSeconds"};
    for (size_t i = 0; i < G_N_ELEMENTS(names); i++) {
        ax_parameter_register_callback(app.params, names[i], on_param_changed, NULL, NULL);
        g_hash_table_replace(app.settings, g_strdup(names[i]), get_param(names[i]));
    }
    apply_settings(NULL);

    GMainLoop* loop = g_main_loop_new(NULL, FALSE);
    g_unix_signal_add(SIGTERM, on_signal, loop);
    g_unix_signal_add(SIGINT, on_signal, loop);
    g_main_loop_run(loop);

    disconnect();
    ax_parameter_free(app.params);
    g_hash_table_unref(app.settings);
    g_main_loop_unref(loop);
    syslog(LOG_INFO, "Stopped");
    return EXIT_SUCCESS;
}
