PROG = iot_mqtt
SRCS = main.c
PKGS = axparameter glib-2.0

# Paho was built into /opt/paho by the Dockerfile; link its static library.
PAHO = /opt/paho

# No -Werror here, so it builds while TODOs are still open.
CFLAGS += -Wall -Wextra -I$(PAHO)/include $(shell pkg-config --cflags $(PKGS))
# TODO 1: Link Paho: add its static library, $(PAHO)/lib/libpaho-mqtt3c.a, and -lpthread, which it
#    needs, before the pkg-config libraries.
LDLIBS += $(shell pkg-config --libs $(PKGS))

all: $(PROG)

$(PROG): $(SRCS)
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $^ $(LDLIBS)

clean:
	rm -f $(PROG) *.eap *LICENSE.txt
