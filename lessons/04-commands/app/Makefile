PROG = iot_control
SRCS = main.c
PKGS = axevent axparameter glib-2.0 jansson

# Paho was built into /opt/paho by the Dockerfile; link its static library.
PAHO = /opt/paho

CFLAGS += -Wall -Wextra -Werror -I$(PAHO)/include $(shell pkg-config --cflags $(PKGS))
LDLIBS += $(PAHO)/lib/libpaho-mqtt3c.a -lpthread $(shell pkg-config --libs $(PKGS))

all: $(PROG)

$(PROG): $(SRCS)
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $^ $(LDLIBS)

clean:
	rm -f $(PROG) *.eap *LICENSE.txt
