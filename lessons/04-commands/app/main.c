// IoT 4: take commands from Home Assistant.
//
// Lesson 3's app, plus three controls in Home Assistant. The app subscribes to
// <TopicPrefix>/set/#, and acts on what arrives:
//
//   Alarm      a switch: turns the camera event "Alarm" on and off, for rules
//              <TopicPrefix>/set/alarm  ON or OFF   -> state on <TopicPrefix>/alarm
//   Trigger    a button: sends the camera event "Trigger" once
//              <TopicPrefix>/set/trigger  PRESS
//   Interval   a number: changes the IntervalSeconds setting
//              <TopicPrefix>/set/interval  30   -> state on <TopicPrefix>/interval
//
// Camera rules (System -> Events) can act on the two events: record, switch on
// an output or a light, show text on the video, and so on.

#include <MQTTClient.h>
#include <axsdk/axevent.h>
#include <axsdk/axparameter.h>
#include <glib-unix.h>
#include <glib.h>
#include <jansson.h>
#include <stdlib.h>
#include <string.h>
#include <syslog.h>

#define APP_NAME "iot_control"
#define APP_LABEL "IoT 4 Commands"
#define APP_VERSION "1.0.3"  // the same as "version" in manifest.json
#define RETRY_SECONDS 10

typedef struct {
    AXParameter* params;
    GHashTable* settings;  // the settings: name -> newest value
    AXEventHandler* events;
    guint alarm_id;
    guint trigger_id;
    gboolean alarm;
    MQTTClient client;
    gboolean connected;
    gchar* server;  // tcp://host:port
    gchar* username;
    gchar* password;
    gchar* prefix;
    gchar* device_name;
    gchar* device_id;  // unique per camera: its network address, without colons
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

// The camera's MAC address, such as accc8e012345, without colons. It never
// changes, so Home Assistant recognizes the camera after a restart.
static gchar* read_device_id(void) {
    g_autofree gchar* mac = read_file("/sys/class/net/eth0/address");
    if (!mac) {
        return g_strdup(g_get_host_name());
    }
    GString* id = g_string_new(NULL);
    for (const char* c = mac; *c; c++) {
        if (g_ascii_isxdigit(*c)) {
            g_string_append_c(id, g_ascii_tolower(*c));
        }
    }
    gchar* result = g_strdup(id->str);
    g_string_free(id, TRUE);
    return result;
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

static guint declare(AXEventKeyValueSet* set, gboolean stateless) {
    guint id      = 0;
    GError* error = NULL;
    if (!ax_event_handler_declare(app.events, set, stateless, &id, NULL, NULL, &error)) {
        syslog(LOG_ERR, "Could not declare event: %s", error->message);
        exit(EXIT_FAILURE);
    }
    ax_event_key_value_set_free(set);
    return id;
}

static void send_event(guint id, AXEventKeyValueSet* values) {
    GError* error  = NULL;
    AXEvent* event = ax_event_new2(values, NULL);
    if (!ax_event_handler_send_event(app.events, id, event, &error)) {
        syslog(LOG_WARNING, "Could not send event: %s", error->message);
        g_error_free(error);
    }
    ax_event_free(event);
    ax_event_key_value_set_free(values);
}

static void declare_events(void) {
    gboolean off            = FALSE;
    AXEventKeyValueSet* set = new_topic("Alarm", "Alarm");
    ax_event_key_value_set_add_key_value(set, "active", NULL, &off, AX_VALUE_TYPE_BOOL, NULL);
    ax_event_key_value_set_mark_as_data(set, "active", NULL, NULL);
    app.alarm_id   = declare(set, FALSE);
    app.trigger_id = declare(new_topic("Trigger", "Trigger"), TRUE);
}

static void send_alarm(void) {
    AXEventKeyValueSet* set = ax_event_key_value_set_new();
    ax_event_key_value_set_add_key_value(set, "active", NULL, &app.alarm, AX_VALUE_TYPE_BOOL, NULL);
    send_event(app.alarm_id, set);
}

// The starting state of Alarm (off), once the declaration has been published.
static gboolean send_first_alarm(gpointer user_data) {
    (void)user_data;
    send_alarm();
    return G_SOURCE_REMOVE;
}

// --- MQTT ----------------------------------------------------------------

static gboolean try_connect(gpointer user_data);

// Publish one message. QoS 1: the broker confirms it got it.
static gboolean publish_to(const char* topic, const char* payload, gboolean retained) {
    MQTTClient_deliveryToken token;
    int rc = MQTTClient_publish(app.client, topic, (int)strlen(payload), payload, 1, retained,
                                &token);
    if (rc != MQTTCLIENT_SUCCESS) {
        syslog(LOG_WARNING, "Could not publish to %s: %s", topic, MQTTClient_strerror(rc));
        return FALSE;
    }
    return TRUE;
}

// Publish under the app's own prefix, such as camera1/readings.
static gboolean publish(const char* subtopic, const char* payload, gboolean retained) {
    g_autofree gchar* topic = g_strdup_printf("%s/%s", app.prefix, subtopic);
    return publish_to(topic, payload, retained);
}

// One sensor in the discovery message. value_template tells Home Assistant
// which field of the readings JSON is this sensor's value.
static json_t* sensor(const char* key, const char* name, const char* unit) {
    g_autofree gchar* unique_id = g_strdup_printf("%s_%s", app.device_id, key);
    g_autofree gchar* value     = g_strdup_printf("{{ value_json.%s }}", key);
    json_t* component           = json_pack("{s:s, s:s, s:s, s:s, s:s}", "platform", "sensor",
                                            "name", name, "unique_id", unique_id,
                                            "state_class", "measurement", "value_template", value);
    if (unit) {
        json_object_set_new(component, "unit_of_measurement", json_string(unit));
    }
    return component;
}

// A control: Home Assistant publishes to its command topic, under
// <prefix>/set/, and shows the state the app publishes on its state topic.
static json_t* control(const char* platform, const char* key, const char* name,
                       gboolean has_state) {
    g_autofree gchar* unique_id = g_strdup_printf("%s_%s", app.device_id, key);
    g_autofree gchar* command   = g_strdup_printf("%s/set/%s", app.prefix, key);
    json_t* component = json_pack("{s:s, s:s, s:s, s:s}", "platform", platform, "name", name,
                                  "unique_id", unique_id, "command_topic", command);
    if (has_state) {
        g_autofree gchar* state = g_strdup_printf("%s/%s", app.prefix, key);
        json_object_set_new(component, "state_topic", json_string(state));
    }
    return component;
}

// The discovery message: the device, where its values and status are, its
// three sensors and three controls. Retained, so Home Assistant finds it
// after a restart.
static void publish_discovery(void) {
    g_autofree gchar* identifier = g_strdup_printf("axis_%s", app.device_id);
    g_autofree gchar* state      = g_strdup_printf("%s/readings", app.prefix);
    g_autofree gchar* status     = g_strdup_printf("%s/status", app.prefix);

    json_t* temperature = sensor("temperature", "Temperature", "°C");
    json_object_set_new(temperature, "device_class", json_string("temperature"));

    json_t* config = json_pack(
        "{s:{s:[s], s:s, s:s}, s:{s:s, s:s}, s:s, s:s, s:i, s:{s:o, s:o, s:o}}",
        "device", "identifiers", identifier, "name", app.device_name, "manufacturer",
        "Axis Communications", "origin", "name", APP_NAME, "sw_version", APP_VERSION,
        "state_topic", state, "availability_topic", status, "qos", 1, "components",
        "temperature", temperature, "cpu_load", sensor("cpu_load", "CPU load", NULL), "memory",
        sensor("memory", "Memory", "%"));

    json_t* components = json_object_get(config, "components");
    json_object_set_new(components, "alarm", control("switch", "alarm", "Alarm", TRUE));
    json_object_set_new(components, "trigger", control("button", "trigger", "Trigger", FALSE));
    json_t* interval = control("number", "interval", "Interval", TRUE);
    json_object_set_new(interval, "min", json_integer(1));
    json_object_set_new(interval, "max", json_integer(3600));
    json_object_set_new(interval, "unit_of_measurement", json_string("s"));
    json_object_set_new(interval, "mode", json_string("box"));
    json_object_set_new(components, "interval", interval);

    // json_pack() returns NULL if a value can't be JSON, such as a DeviceName
    // that isn't valid UTF-8 text.
    char* payload = config ? json_dumps(config, JSON_COMPACT) : NULL;
    if (!payload) {
        syslog(LOG_ERR, "Could not build the discovery message: check DeviceName");
        json_decref(config);
        return;
    }
    g_autofree gchar* topic = g_strdup_printf("homeassistant/device/%s/config", app.device_id);
    if (publish_to(topic, payload, TRUE)) {
        syslog(LOG_INFO, "Published discovery for '%s' to %s", app.device_name, topic);
    }
    free(payload);
    json_decref(config);
}

// The controls' states, retained, so Home Assistant shows them at once.
static void publish_states(void) {
    g_autofree gchar* interval = g_strdup_printf("%d", app.interval);
    publish("alarm", app.alarm ? "ON" : "OFF", TRUE);
    publish("interval", interval, TRUE);
}

// --- Commands ------------------------------------------------------------

static gboolean apply_settings(gpointer user_data);

typedef struct {
    gchar* command;  // what follows <prefix>/set/, such as "alarm"
    gchar* value;    // the message, such as "ON"
} Command;

// On the main loop: act on one command.
static gboolean handle_command(gpointer user_data) {
    Command* cmd = user_data;
    syslog(LOG_INFO, "Command: %s %s", cmd->command, cmd->value);
    if (g_strcmp0(cmd->command, "alarm") == 0) {
        gboolean on = g_ascii_strcasecmp(cmd->value, "ON") == 0;
        if (on != app.alarm) {
            app.alarm = on;
            send_alarm();
            syslog(LOG_INFO, "Alarm is now %s", on ? "ON" : "OFF");
        }
        publish("alarm", on ? "ON" : "OFF", TRUE);
    } else if (g_strcmp0(cmd->command, "trigger") == 0) {
        send_event(app.trigger_id, ax_event_key_value_set_new());
        syslog(LOG_INFO, "Trigger sent");
    } else if (g_strcmp0(cmd->command, "interval") == 0) {
        // Change the setting itself, so it's kept after a restart. The app
        // isn't told about its own changes, so keep the value and apply it right
        // away: that also publishes the new state.
        int seconds            = CLAMP(atoi(cmd->value), 1, 3600);
        g_autofree gchar* text = g_strdup_printf("%d", seconds);
        GError* error          = NULL;
        if (ax_parameter_set(app.params, "IntervalSeconds", text, TRUE, &error)) {
            g_hash_table_replace(app.settings, g_strdup("IntervalSeconds"), g_strdup(text));
            apply_settings(NULL);
        } else {
            syslog(LOG_WARNING, "Could not set IntervalSeconds: %s", error->message);
            g_error_free(error);
        }
    } else {
        syslog(LOG_WARNING, "Unknown command '%s'", cmd->command);
    }
    g_free(cmd->command);
    g_free(cmd->value);
    g_free(cmd);
    return G_SOURCE_REMOVE;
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
    g_idle_add(on_lost, context);  // context: the client's generation
}

// On Paho's thread: copy the command, hand it to the main loop, and free
// Paho's copy. app.prefix is only changed while disconnected, so it's safe
// to read here.
static int message_arrived(void* context, char* topic, int length, MQTTClient_message* message) {
    (void)context;
    (void)length;
    g_autofree gchar* start = g_strdup_printf("%s/set/", app.prefix);
    if (g_str_has_prefix(topic, start)) {
        Command* cmd = g_new0(Command, 1);
        cmd->command = g_strdup(topic + strlen(start));
        cmd->value   = g_strndup(message->payload, message->payloadlen);
        g_idle_add(handle_command, cmd);
    }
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
    will.topicName                 = status;
    will.message                   = "offline";
    will.retained                  = 1;
    will.qos                       = 1;
    MQTTClient_connectOptions opts = MQTTClient_connectOptions_initializer;
    opts.keepAliveInterval         = 30;
    opts.cleansession              = 1;
    opts.connectTimeout            = 5;
    // MQTT 3.1.1 only: by default Paho retries a refused login with MQTT 3.1,
    // and then reports only that the connection failed, not why.
    opts.MQTTVersion               = MQTTVERSION_3_1_1;
    opts.will                      = &will;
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
    publish_discovery();
    g_autofree gchar* commands = g_strdup_printf("%s/set/#", app.prefix);
    rc                         = MQTTClient_subscribe(app.client, commands, 1);
    if (rc != MQTTCLIENT_SUCCESS) {
        syslog(LOG_WARNING, "Could not subscribe to %s: %s", commands, MQTTClient_strerror(rc));
    } else {
        syslog(LOG_INFO, "Listening for commands on %s", commands);
    }
    publish_states();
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
    int rc = MQTTClient_create(&app.client, app.server, client_id, MQTTCLIENT_PERSISTENCE_NONE,
                               NULL);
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
    json_t* readings = json_pack("{s:f, s:f, s:i}", "temperature", read_temperature(), "cpu_load",
                                 read_cpu_load(), "memory", read_memory());
    // JSON_REAL_PRECISION(4): 52.0 and 1.4, not 1.3999999999999999
    char* json = json_dumps(readings, JSON_COMPACT | JSON_REAL_PRECISION(4));
    if (publish("readings", json, FALSE)) {
        syslog(LOG_INFO, "Published %s/readings %s", app.prefix, json);
    }
    free(json);
    json_decref(readings);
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
    g_autofree gchar* name  = get_setting("DeviceName");
    g_autofree gchar* every = get_setting("IntervalSeconds");
    g_autofree gchar* server =
        *host ? g_strdup_printf("tcp://%s:%s", host, port) : g_strdup("");
    if (!*pre) {
        g_free(pre);
        pre = g_strdup("camera1");
    }
    int interval = CLAMP(atoi(every), 1, 3600);

    gboolean reconnect = g_strcmp0(server, app.server) || g_strcmp0(user, app.username) ||
                         g_strcmp0(pass, app.password) || g_strcmp0(pre, app.prefix) ||
                         g_strcmp0(name, app.device_name);
    if (!reconnect && interval == app.interval) {
        return G_SOURCE_REMOVE;
    }
    syslog(LOG_INFO, "Settings: BrokerHost='%s' BrokerPort=%s Username='%s' DeviceName='%s' "
           "TopicPrefix='%s' IntervalSeconds=%d", host, port, user, name, pre, interval);
    if (interval != app.interval) {
        if (app.publish_timer) {
            g_source_remove(app.publish_timer);
        }
        app.publish_timer = g_timeout_add_seconds(interval, on_publish_timer, NULL);
        app.interval      = interval;
        if (app.connected && !reconnect) {
            publish_states();
        }
    }
    if (reconnect) {
        disconnect();  // with the old prefix, before it changes
        g_free(app.server);
        g_free(app.username);
        g_free(app.password);
        g_free(app.prefix);
        g_free(app.device_name);
        app.device_name = g_steal_pointer(&name);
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
    const char* names[] = {"BrokerHost", "BrokerPort",  "Username",       "Password",
                           "DeviceName", "TopicPrefix", "IntervalSeconds"};
    app.device_id       = read_device_id();
    app.events          = ax_event_handler_new();
    declare_events();
    g_timeout_add_seconds(2, send_first_alarm, NULL);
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
    // The events are not undeclared here, nor the handler freed: with the main
    // loop stopped, those calls wait 2 seconds for each event. The camera
    // removes the events when the app is gone.
    ax_parameter_free(app.params);
    g_hash_table_unref(app.settings);
    g_main_loop_unref(loop);
    syslog(LOG_INFO, "Stopped");
    return EXIT_SUCCESS;
}
