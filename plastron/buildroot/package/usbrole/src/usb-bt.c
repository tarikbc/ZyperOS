/* SPDX-License-Identifier: GPL-3.0-only */
/* BlueZ reports controllers independently of wlan0. Follow both object
 * managers from their initial snapshots through USB removal and replug. */
#include <gio/gio.h>
#include <glib-unix.h>
#include <glib/gstdio.h>
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#define STATE "/run/usb-bt/"
#define SINK "/tmp/zyperos_btsink"
#define PLAYER "/usr/share/zyperos/card/ZyperOS/btplayer"
#define BLUEZ "org.bluez"
#define ADAPTER BLUEZ ".Adapter1"
#define MEDIA BLUEZ ".Media1"
#define PCM "org.bluealsa.PCM1"

static GDBusObjectManager *bluez, *audio;
static GDBusInterface *controller, *media;
static GSubprocess *player;
static GMainLoop *loop;
static char *current;
static gboolean interactive, ready, powered;
static guint settle;

/* Below the 10 s that the init script waits for this program to end */
#define POWER_MS 5000
#define SETTLE_S 30

/* crashlog reads these two lines after a reset (bt=usb), as init.d/
 * wpa_supplicant's for Wi-Fi. stderr is the kernel's log. */
static gboolean settled(gpointer data)
{
	(void)data;
	settle = 0;
	fprintf(stderr, "bluetooth: a USB adapter up for %d s\n", SETTLE_S);
	return G_SOURCE_REMOVE;
}

static void comes_up(void)
{
	fprintf(stderr, "bluetooth: a USB adapter comes up\n");
	settle = g_timeout_add_seconds(SETTLE_S, settled, NULL);
}

static void goes_down(void)
{
	if (!settle) return;
	g_source_remove(settle);
	settle = 0;
	fprintf(stderr, "bluetooth: a USB adapter goes down\n");
}

static void publish(const char *file, const char *value)
{
	g_autoptr(GError) error = NULL;
	if (value) {
		if (!g_file_set_contents(file, value, -1, &error))
			g_error("usb-bt: %s", error->message);
	} else if (g_unlink(file) && errno != ENOENT) {
		g_error("usb-bt: remove %s: %s", file, g_strerror(errno));
	}
}

static void playback(const char *adapter)
{
	GList *objects = g_dbus_object_manager_get_objects(audio);
	g_autofree char *best = NULL;
	guint32 newest = 0;
	for (GList *it = objects; adapter && it; it = it->next) {
		g_autoptr(GDBusInterface) iface = g_dbus_object_get_interface(it->data, PCM);
		if (!iface) continue;
		GDBusProxy *proxy = G_DBUS_PROXY(iface);
		g_autoptr(GVariant) device = g_dbus_proxy_get_cached_property(proxy, "Device");
		g_autoptr(GVariant) seq = g_dbus_proxy_get_cached_property(proxy, "Sequence");
		g_autoptr(GVariant) mode = g_dbus_proxy_get_cached_property(proxy, "Mode");
		g_autoptr(GVariant) type = g_dbus_proxy_get_cached_property(proxy, "Transport");
		if (!device || !seq || !mode || !type ||
		    strcmp(g_variant_get_string(type, NULL), "A2DP-source") ||
		    strcmp(g_variant_get_string(mode, NULL), "sink")) continue;
		const char *path = g_variant_get_string(device, NULL);
		g_autofree char *prefix = g_strconcat(adapter, "/dev_", NULL);
		if (!g_str_has_prefix(path, prefix)) continue;
		const char *id = path + strlen(prefix);
		if (!g_regex_match_simple("^([0-9A-F]{2}_){5}[0-9A-F]{2}$", id, 0, 0))
			continue;
		guint32 rank = g_variant_get_uint32(seq);
		if (best && rank <= newest) continue;
		g_free(best);
		best = g_strdup(id);
		newest = rank;
	}
	g_list_free_full(objects, g_object_unref);
	g_autofree char *sink = best ? g_strdup_printf("bt_%s\n%u\n", best, newest) : NULL;
	if (!g_strcmp0(current, sink)) return;
	if (best) {
		g_autofree char *mac = g_strdelimit(g_strdup(best), "_", ':');
		g_autofree char *pcm = g_strdup_printf(
		    "pcm.bt_%s {\n type bluealsa\n device \"%s\"\n profile \"a2dp\"\n}\n", best, mac);
		publish(STATE "alsa.conf", pcm);
	}
	publish(SINK, sink);
	g_free(current);
	current = g_steal_pointer(&sink);
	if (!best) publish(STATE "alsa.conf", "");
}

static void set_media(GDBusInterface *next, const char *path)
{
	if (media == next) return;
	if (player) {
		g_subprocess_send_signal(player, SIGTERM);
		g_autoptr(GError) error = NULL;
		if (!g_subprocess_wait(player, NULL, &error))
			g_warning("btplayer: %s", error->message);
		g_clear_object(&player);
	}
	g_set_object(&media, next);
	if (next) {
		g_autoptr(GError) error = NULL;
		player = g_subprocess_new(G_SUBPROCESS_FLAGS_STDOUT_SILENCE, &error, PLAYER, path, NULL);
		if (!player) g_warning("btplayer: %s", error->message);
	}
}

/* The launcher uses bluetoothctl's default controller. Never apply another
 * controller's bonds when a hub exposes several. */
static void reconcile(void)
{
	GList *objects = g_dbus_object_manager_get_objects(bluez);
	g_autoptr(GDBusInterface) found = NULL;
	g_autoptr(GDBusInterface) next_media = NULL;
	const char *path = NULL;
	for (GList *it = objects; it; it = it->next) {
		g_autoptr(GDBusInterface) a = g_dbus_object_get_interface(it->data, ADAPTER);
		if (!a) continue;
		if (found) {
			g_warning("usb-bt: select a single Bluetooth controller");
			g_clear_object(&found);
			g_clear_object(&next_media);
			path = NULL;
			break;
		}
		found = g_steal_pointer(&a);
		path = g_dbus_object_get_object_path(it->data);
		next_media = g_dbus_object_get_interface(it->data, MEDIA);
	}
	if (controller != found) {
		publish(STATE "controller", NULL);
		playback(NULL);
		powered = FALSE;
		goes_down();
		g_set_object(&controller, found);
		if (controller) {
			GDBusProxy *proxy = G_DBUS_PROXY(controller);
			g_autoptr(GVariant) addr = g_dbus_proxy_get_cached_property(proxy, "Address");
			g_autoptr(GError) error = NULL;
			comes_up();
			g_autoptr(GVariant) reply = g_dbus_proxy_call_sync(proxy,
			    "org.freedesktop.DBus.Properties.Set",
			    g_variant_new("(ssv)", ADAPTER, "Powered", g_variant_new_boolean(TRUE)),
			    G_DBUS_CALL_FLAGS_NONE, POWER_MS, NULL, &error);
			if (!reply || !addr) {
				g_warning("usb-bt: %s", error ? error->message : "missing adapter address");
			} else {
				publish(STATE "controller", g_variant_get_string(addr, NULL));
				powered = TRUE;
			}
		}
	}
	set_media(powered ? next_media : NULL, path);
	playback(powered ? path : NULL);
	g_list_free_full(objects, g_object_unref);
	/* A boot can precede the first USB plug. A user switching Bluetooth
	 * on needs a powered Adapter1, which can arrive after org.bluez. */
	if (!ready && (!interactive || controller)) {
		ready = TRUE;
		puts(!interactive || powered ? "ready" : "failed");
		fclose(stdout);
	}
}

static void changed(GDBusObjectManager *manager, GDBusObject *object,
                    GDBusInterface *iface, gpointer data)
{
	(void)manager; (void)object; (void)iface; (void)data;
	reconcile();
}

static void objects_changed(GDBusObjectManager *manager, GDBusObject *object, gpointer data)
{
	changed(manager, object, NULL, data);
}

static GDBusObjectManager *watch(const char *name, const char *path)
{
	g_autoptr(GError) error = NULL;
	GDBusObjectManager *m = g_dbus_object_manager_client_new_for_bus_sync(
	    G_BUS_TYPE_SYSTEM, G_DBUS_OBJECT_MANAGER_CLIENT_FLAGS_DO_NOT_AUTO_START,
	    name, path, NULL, NULL, NULL, NULL, &error);
	if (!m) g_error("usb-bt: %s", error->message);
	g_signal_connect(m, "object-added", G_CALLBACK(objects_changed), NULL);
	g_signal_connect(m, "object-removed", G_CALLBACK(objects_changed), NULL);
	g_signal_connect(m, "interface-added", G_CALLBACK(changed), NULL);
	g_signal_connect(m, "interface-removed", G_CALLBACK(changed), NULL);
	return m;
}

static gboolean finish(gpointer data)
{
	g_main_loop_quit(data);
	return G_SOURCE_REMOVE;
}

int main(int argc, char **argv)
{
	interactive = argc == 2 && !strcmp(argv[1], "start");
	loop = g_main_loop_new(NULL, FALSE);
	g_unix_signal_add(SIGTERM, finish, loop);
	bluez = watch(BLUEZ, "/");
	audio = watch("org.bluealsa", "/org/bluealsa");
	publish(SINK, NULL);
	publish(STATE "alsa.conf", "");
	publish(STATE "controller", NULL);
	reconcile();
	g_main_loop_run(loop);
	goes_down();
	set_media(NULL, NULL);
	playback(NULL);
	publish(STATE "controller", NULL);
	g_clear_object(&controller);
	g_clear_object(&audio);
	g_clear_object(&bluez);
	g_main_loop_unref(loop);
	return 0;
}
