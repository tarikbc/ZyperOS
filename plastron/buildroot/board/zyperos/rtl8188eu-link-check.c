/* SPDX-License-Identifier: GPL-3.0-or-later */
/*
 * Host checks for what the RTL8188EU adapters' driver tells cfg80211 of its
 * link (package rtl8188eu, patches/rtl8188eu/0002 and later): a handheld whose
 * network goes away must be able to join the next one, and one that moves
 * between two access points of a network must stay on it. The driver's own
 * functions (rtl8188eu-link-driver.c, the patches on them) and Linux 7.1.2's
 * own (rtl8188eu-link-sme.c) run here against each other. What stands between
 * them is written here: the driver's queue of commands, cfg80211's queue of
 * events, the networks on the air, and wpa_supplicant's way to connect.
 * plastron's `make rtl8188eu-link-check` builds and runs this; no Docker, no
 * kernel, no adapter. Every check states the rule it holds, so a failure says
 * which one broke.
 */
#include <errno.h>
#include <signal.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef int sint;
typedef unsigned int uint;
typedef int gfp_t;

static int checks, failed;

static void check(int ok, const char *rule)
{
	checks++;
	if (!ok) {
		failed++;
		fprintf(stderr, "FAIL: %s\n", rule);
	}
}

/* ---- What both sides take from the kernel's headers ---- */

#define ETH_ALEN 6
#define IFNAMSIZ 16
#define ARRAY_SIZE(a) (sizeof(a) / sizeof((a)[0]))
#define BIT(n) (1u << (n))
#define GFP_ATOMIC 0
#define GFP_KERNEL 0
#define KERNEL_VERSION(a, b, c) (((a) << 16) + ((b) << 8) + (c))
#define LINUX_VERSION_CODE KERNEL_VERSION(7, 1, 2)

/* A warning of the kernel's or the driver's: none may come */
static int warned;
#define WARN_ON(c) ({ int c_ = !!(c); warned += c_; c_; })
#define WARN_ON_ONCE(c) WARN_ON(c)
#define rtw_warn_on(c) ((void)WARN_ON(c))

/* A spinlock: taken twice by the one that holds it, it never comes back */
typedef struct { int held; } _lock;
#define spin_lock_init(l) ((l)->held = 0)
static void _enter_critical_bh(_lock *l, unsigned long *irq)
{
	*irq = 0;
	check(!l->held, "no lock is taken by the one that holds it");
	l->held = 1;
}
static void _exit_critical_bh(_lock *l, unsigned long *irq)
{
	*irq = 0;
	check(l->held, "no lock is given back that is not held");
	l->held = 0;
}

typedef struct list_head { struct list_head *next, *prev; } _list;
typedef struct { _list queue; _lock lock; } _queue;
#define LIST_CONTAINOR(p, type, m) ((type *)((char *)(p) - offsetof(type, m)))
#define get_list_head(q) (&(q)->queue)
#define get_next(l) ((l)->next)
#define rtw_end_of_queue_search(head, l) ((head) == (l))
#define _rtw_queue_empty(q) ((q)->queue.next == &(q)->queue)
static void list_init(_list *l) { l->next = l->prev = l; }
static void list_del_init(_list *l)
{
	l->prev->next = l->next;
	l->next->prev = l->prev;
	list_init(l);
}
static void list_add_tail(_list *l, _list *head)
{
	l->prev = head->prev;
	l->next = head;
	head->prev->next = l;
	head->prev = l;
}

static bool ether_addr_equal(const u8 *a, const u8 *b) { return !memcmp(a, b, ETH_ALEN); }
static void ether_addr_copy(u8 *to, const u8 *from) { memcpy(to, from, ETH_ALEN); }

enum nl80211_iftype { NL80211_IFTYPE_STATION = 2, NL80211_IFTYPE_AP = 3, NL80211_IFTYPE_P2P_CLIENT = 8 };
enum { WLAN_STATUS_SUCCESS = 0, WLAN_STATUS_UNSPECIFIED_FAILURE = 1 };
enum { WLAN_EID_COUNTRY = 7 };
enum { WLAN_CIPHER_SUITE_WEP40 = 1, WLAN_CIPHER_SUITE_WEP104 = 5, WLAN_CIPHER_SUITE_CCMP = 4 };
enum { IEEE80211_BSS_TYPE_ESS, IEEE80211_BSS_TYPE_PBSS };
enum { IEEE80211_PRIVACY_ANY };
#define IEEE80211_MAX_SSID_LEN 32

struct ieee80211_channel { int band; };
struct cfg80211_bss { struct ieee80211_channel *channel; u8 bssid[ETH_ALEN]; };
struct cfg80211_internal_bss { struct cfg80211_bss pub; int held; };
#define bss_from_pub(p) ((struct cfg80211_internal_bss *)(p))

struct net_device;
struct wiphy { int of; };
struct cfg80211_cached_keys { int def; struct { u32 cipher; const u8 *key; int key_len; } params[4]; };
struct ieee80211_ht_cap { int of; };

struct wireless_dev {
	struct wiphy *wiphy;
	struct net_device *netdev;
	enum nl80211_iftype iftype;
	struct { struct { struct cfg80211_internal_bss *current_bss; } client; u8 addr[ETH_ALEN]; } links[1];
	u16 valid_links;
	bool connected;
	union { struct { u8 connected_addr[ETH_ALEN]; u8 ssid[IEEE80211_MAX_SSID_LEN]; u8 ssid_len; } client; } u;
	struct cfg80211_cached_keys *connect_keys;
	void *conn;
	int conn_bss_type;
	u32 conn_owner_nlportid;
	unsigned long unprot_beacon_reported;
};

struct net_device { struct wireless_dev *ieee80211_ptr; void *priv; int carrier; };

struct cfg80211_connect_params {
	const u8 *ssid, *bssid, *key;
	size_t ssid_len;
	int key_len, key_idx;
	bool pbss;
	struct { u32 cipher_group; int n_ciphers_pairwise; u32 ciphers_pairwise[1]; } crypto;
	int ht_capa_mask, vht_capa_mask;
};

struct cfg80211_connect_resp_params {
	int status;
	const u8 *req_ie, *resp_ie, *ap_mld_addr;
	size_t req_ie_len, resp_ie_len;
	u16 valid_links;
	struct { const u8 *addr, *bssid; struct cfg80211_bss *bss; int status; } links[1];
};

struct cfg80211_ops {
	int (*connect)(struct wiphy *, struct net_device *, struct cfg80211_connect_params *);
	int (*disconnect)(struct wiphy *, struct net_device *, u16);
	int (*crit_proto_stop)(struct wiphy *, struct wireless_dev *);
	int (*del_key)(struct wiphy *);
};
struct cfg80211_registered_device {
	const struct cfg80211_ops *ops;
	u32 crit_proto_nlportid;
	struct { int ht_capa_mod_mask, vht_capa_mod_mask; } wiphy;
};

/* ---- The networks on the air ---- */

struct ap { const char *ssid; u8 bssid[ETH_ALEN]; bool on, takes; struct cfg80211_internal_bss bss; };
enum { HOST, HOST_AGAIN, HOME_NEAR, HOME_FAR, APS };
static struct ieee80211_channel channel;
static struct ap air[APS] = {
	[HOST]       = { .ssid = "a handheld",       .bssid = { 2, 0, 0, 0, 0, 1 } },
	[HOST_AGAIN] = { .ssid = "a handheld again", .bssid = { 2, 0, 0, 0, 0, 1 } },
	[HOME_NEAR]  = { .ssid = "home",             .bssid = { 2, 0, 0, 0, 0, 2 } },
	[HOME_FAR]   = { .ssid = "home",             .bssid = { 2, 0, 0, 0, 0, 3 } },
};

/* ---- cfg80211: what its functions call, and its queue of events ---- */

/* What wpa_supplicant was told since it last asked for something */
static struct { int connected, rejected, disconnected, roamed; } told;

static struct cfg80211_registered_device phy;
static struct wiphy wiphy;
#define wiphy_to_rdev(w) ((void)(w), &phy)
#define lockdep_assert_wiphy(w) ((void)(w))
#define for_each_valid_link(link_info, link_id)			\
	for (link_id = 0;					\
	     link_id < ((link_info)->valid_links ?		\
			ARRAY_SIZE((link_info)->links) : 1);	\
	     link_id++)						\
		if (!(link_info)->valid_links ||		\
		    ((link_info)->valid_links & BIT(link_id)))

static void cfg80211_hold_bss(struct cfg80211_internal_bss *b) { b->held++; }
static void cfg80211_unhold_bss(struct cfg80211_internal_bss *b) { b->held--; }
#define cfg80211_put_bss(w, b) ((void)(b))
#define kfree_sensitive(p) ((void)(p))
#define kfree(p) free((void *)(p))
#define cfg80211_sme_free(w) ((void)(w))
#define cfg80211_upload_connect_keys(w) ((void)(w))
#define rcu_read_lock() ((void)0)
#define rcu_read_unlock() ((void)0)
#define min(a, b) ((a) < (b) ? (a) : (b))
struct element { u8 id, datalen; const u8 *data; };
/* No network here names a country, and the ssid is the one asked for */
#define ieee80211_bss_get_elem(b, id) ((void)(b), (const struct element *)NULL)
#define kmemdup(p, n, gfp) memcpy(malloc(n), p, n)
#define regulatory_hint_country_ie(w, band, ie, len) ((void)(band), (void)(ie), (void)(len))

/* net/wireless/scan.c, is_bss(): an ssid of no length is no network's */
static struct cfg80211_bss *cfg80211_get_bss(struct wiphy *w, struct ieee80211_channel *ch, const u8 *bssid,
                                             const u8 *ssid, size_t len, int type, int privacy)
{
	(void)w; (void)ch; (void)type; (void)privacy;
	for (int i = 0; i < APS; i++)
		if (ether_addr_equal(air[i].bssid, bssid) && strlen(air[i].ssid) == len && !memcmp(air[i].ssid, ssid, len)) {
			air[i].bss.pub.channel = &channel;
			memcpy(air[i].bss.pub.bssid, bssid, ETH_ALEN);
			return &air[i].bss.pub;
		}
	return NULL;
}

#define nl80211_send_connect_result(r, dev, cr, gfp) \
	((void)((cr)->status == WLAN_STATUS_SUCCESS ? told.connected++ : told.rejected++))
#define nl80211_send_disconnected(r, dev, reason, ie, len, from_ap) \
	((void)(reason), (void)(ie), (void)(len), (void)(from_ap), (void)told.disconnected++)

#define rdev_crit_proto_stop(r, w) ((void)0)
#define rdev_del_key(r, w, link, i, pairwise, mac) ((void)(i))
#define rdev_set_qos_map(r, dev, map) ((void)0)
#define wiphy_ext_feature_isset(w, f) false
#define schedule_work(w) ((void)0)
#define cfg80211_schedule_channels_check(w) ((void)(w))
#define cfg80211_oper_and_ht_capa(a, b) ((void)(a), (void)(b))
#define cfg80211_oper_and_vht_capa(a, b) ((void)(a), (void)(b))
#define cfg80211_sme_connect(w, c, prev) (-EOPNOTSUPP)
#define cfg80211_sme_disconnect(w, reason) (-EOPNOTSUPP)
#define cfg80211_mlme_down(r, dev) ((void)0)
#define rdev_connect(r, dev, c) ((r)->ops->connect(&wiphy, dev, c))
#define rdev_disconnect(r, dev, reason) ((r)->ops->disconnect(&wiphy, dev, reason))

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-parameter"
#include "rtl8188eu-link-sme.c"
#pragma GCC diagnostic pop

/* What a driver says waits here for cfg80211's work, in its order */
enum { EVENT_CONNECT_RESULT, EVENT_ROAMED, EVENT_DISCONNECTED };
static struct { int type, status; u8 bssid[ETH_ALEN]; u16 reason; bool local; } events[16];
static int nevents;

static void cfg80211_connect_result(struct net_device *dev, const u8 *bssid, const u8 *req, size_t reqlen,
                                    const u8 *resp, size_t resplen, int status, gfp_t gfp)
{
	(void)dev; (void)req; (void)reqlen; (void)resp; (void)resplen; (void)gfp;
	events[nevents].type = EVENT_CONNECT_RESULT;
	events[nevents].status = status;
	if (bssid) memcpy(events[nevents].bssid, bssid, ETH_ALEN);
	nevents++;
}

static void cfg80211_disconnected(struct net_device *dev, u16 reason, const u8 *ie, size_t len, bool local, gfp_t gfp)
{
	(void)dev; (void)ie; (void)len; (void)gfp;
	events[nevents].type = EVENT_DISCONNECTED;
	events[nevents].reason = reason;
	events[nevents++].local = local;
}

struct cfg80211_roam_info { const u8 *req_ie, *resp_ie; size_t req_ie_len, resp_ie_len; };
static void cfg80211_roamed(struct net_device *dev, struct cfg80211_roam_info *info, gfp_t gfp)
{
	(void)dev; (void)info; (void)gfp;
	events[nevents++].type = EVENT_ROAMED;
}

static void cfg80211_event_work(struct net_device *dev)
{
	for (int i = 0; i < nevents; i++) {
		struct cfg80211_connect_resp_params cr = { .status = events[i].status };

		cr.links[0].bssid = events[i].bssid;
		cr.links[0].status = events[i].status;
		if (events[i].type == EVENT_CONNECT_RESULT)
			__cfg80211_connect_result(dev, &cr, false);
		else if (events[i].type == EVENT_ROAMED)
			told.roamed++;
		else
			__cfg80211_disconnected(dev, NULL, 0, events[i].reason, !events[i].local);
	}
	nevents = 0;
}

/* ---- The driver: its structures as far as these functions go ---- */

#define CONFIG_IOCTL_CFG80211
#define CONFIG_LAYER2_ROAMING
#define _SUCCESS 1
#define _FAIL 0
#define RTW_ROAM_ACTIVE BIT(2)
#define WIFI_STATION_STATE 0x00000008
#define WIFI_AP_STATE 0x00000010
#define WIFI_ADHOC_STATE 0x00000020
#define WIFI_ADHOC_MASTER_STATE 0x00000040
#define _FW_UNDER_LINKING 0x00000080
#define WIFI_UNDER_WPS 0x00000100
#define _FW_LINKED 0x00000001
#define _FW_UNDER_SURVEY 0x00000800
#define WIFI_MONITOR_STATE ((sint)0x80000000)
#define MAX_JOIN_TIMEOUT 6500
#define MAX_WPS_IE_LEN 512
#define NUM_PMKID_CACHE 16
#define _FIXED_IE_LENGTH_ 12
#define PS_MODE_ACTIVE 0
enum { dot11AuthAlgrthm_Open, dot11AuthAlgrthm_Shared, dot11AuthAlgrthm_8021X };
enum { _NO_PRIVACY_ = 0, _AES_ = 4 };
enum { Ndis802_11AuthModeOpen, Ndis802_11WEPDisabled };
enum { LED_CTL_LINK, LED_CTL_NO_LINK };
enum { WPS_ATTR_SELECTED_REGISTRAR };
#define HAL_DEF_IS_SUPPORT_ANT_DIV 0

typedef u8 NDIS_802_11_MAC_ADDRESS[ETH_ALEN];
typedef struct { u32 SsidLength; u8 Ssid[32]; } NDIS_802_11_SSID;
typedef struct {
	NDIS_802_11_MAC_ADDRESS MacAddress;
	NDIS_802_11_SSID Ssid;
	int Rssi;
	struct { u32 DSConfig; } Configuration;
	u32 IELength;
	u8 IEs[16];
} WLAN_BSSID_EX;
struct wlan_network { _list list; WLAN_BSSID_EX network; int join_res; };
typedef struct { u8 bssid[ETH_ALEN], pmkid[16]; } RT_PMKID_LIST;
typedef int _timer;
typedef int _mutex;
struct rtw_ieee80211_hdr_3addr { u8 of[24]; };
struct sta_info { int of; };
struct sta_priv { int of; };
struct xmit_priv { int of; };
struct security_priv {
	u32 dot11AuthAlgrthm, dot11PrivacyAlgrthm, dot11PrivacyKeyIndex, dot118021XGrpPrivacy, dot118021XGrpKeyid;
	u32 ndisauthtype, ndisencryptstatus, btkip_countermeasure_time;
	RT_PMKID_LIST PMKIDList[NUM_PMKID_CACHE];
	u8 PMKIDIndex, btkip_countermeasure;
};
struct mlme_priv {
	_lock lock;
	sint fw_state;
	u8 to_join, to_roam;
	u8 *nic_hdl;
	_list *pscanned;
	_queue free_bss_pool, scanned_queue;
	NDIS_802_11_SSID assoc_ssid;
	u8 assoc_bssid[ETH_ALEN];
	bool assoc_by_bssid;
	struct wlan_network cur_network, *cur_network_scanned, *roam_network;
	struct { bool bBusyTraffic; } LinkDetectInfo;
	_timer assoc_timer, scan_to_timer;
	u8 *assoc_req, *assoc_rsp, *wps_probe_req_ie;
	u32 assoc_req_len, assoc_rsp_len, wps_probe_req_ie_len;
};
struct mlme_ext_info { WLAN_BSSID_EX network; };
struct mlme_ext_priv { struct mlme_ext_info mlmext_info; };
struct rtw_wdev_invit_info { int of; };
struct rtw_wdev_nego_info { int of; };
typedef struct _adapter _adapter;

#include "ieee80211.h"
#include "ioctl_cfg80211.h"

struct _adapter {
	struct net_device *pnetdev;
	struct wireless_dev *rtw_wdev;
	struct rtw_wdev_priv wdev_data;
	struct mlme_priv mlmepriv;
	struct mlme_ext_priv mlmeextpriv;
	struct security_priv securitypriv;
	_lock security_key_mutex;
	struct sta_priv stapriv;
	struct xmit_priv xmitpriv;
	struct { WLAN_BSSID_EX dev_network; int power_mgnt, max_roaming_times; } registrypriv;
	int pid[3];
};

/* What the driver logs is not looked at */
static void logged(const char *fmt, ...) { (void)fmt; }
#define RTW_INFO logged
#define RTW_PRINT logged
#define RTW_ERR logged
#define FUNC_ADPT_FMT "%s"
#define FUNC_ADPT_ARG(a) ((void)(a), __func__)
#define FUNC_NDEV_FMT "%s"
#define FUNC_NDEV_ARG(n) ((void)(n), __func__)
#define ADPT_FMT "%s"
#define MAC_FMT "%p"
#define MAC_ARG(m) ((const void *)(m))

#define adapter_wdev_data(a) (&(a)->wdev_data)
#define rtw_netdev_priv(n) ((n)->priv)
#define rtw_zmalloc(n) calloc(1, n)
#define rtw_mfree(p, n) ((void)(n), free(p))
#define jiffies 0
#define _rtw_mutex_init(m) (*(m) = 0)
#define rtw_wdev_invit_info_init(i) ((i)->of = 0)
#define rtw_wdev_nego_info_init(i) ((i)->of = 0)
#define rtw_regd_init(a) ((void)(a))
#define _set_timer(t, ms) ((void)(*(t) = (ms)))
#define _cancel_timer(t, was) ((void)(*(was) = *(t) != 0, *(t) = 0))

/* rtw_mlme.h's, without the other interfaces' and the scan's own marks */
static sint check_fwstate(struct mlme_priv *m, sint state) { return (m->fw_state & state) != 0; }
static sint get_fwstate(struct mlme_priv *m) { return m->fw_state; }
static void set_fwstate(struct mlme_priv *m, sint state) { m->fw_state |= state; }
static void _clr_fwstate_(struct mlme_priv *m, sint state) { m->fw_state &= ~state; }
static void init_fwstate(struct mlme_priv *m, sint state) { m->fw_state = state; }

/* Of no matter to the link: lights, power, other interfaces, the old ioctls */
#define rtw_led_control(a, l) ((void)(a))
#define rtw_mi_set_scan_deny(a, ms) ((void)(a))
#define rtw_clear_scan_deny(a) ((void)(a))
#define rtw_set_ips_deny(a, ms) ((void)(a))
#define rtw_indicate_wx_assoc_event(a) ((void)(a))
#define rtw_indicate_wx_disassoc_event(a) ((void)(a))
#define rtw_signal_process(pid, sig) ((void)(pid))
#define rtw_scan_abort(a) ((void)(a))
#define LeaveAllPowerSaveMode(a) ((void)(a))
#define rtw_pwr_wakeup(a) ((void)(a))
#define rtw_sta_mstatus_report(a) ((void)(a))
#define rtw_mi_os_xmit_schedule(a) ((void)(a))
#define rtw_cfg80211_surveydone_event_callback(a) ((void)(a))
#define rtw_indicate_scan_done(a, aborted) ((void)(a))
#define rtw_chk_roam_flags(a, flags) false /* no roaming while the link holds */
#define rtw_select_roaming_candidate(m) _FAIL
#define receive_disconnect(a, mac, reason, local) ((void)(mac), (void)(reason))
#define rtw_get_wps_ie(ie, len, out, outlen) ((void)(len), (void)(outlen), (u8 *)NULL)
#define rtw_get_wps_attr(ie, len, id, out, outlen) ((void)(outlen), (u8 *)NULL)
#define rtw_handle_tkip_countermeasure(a, who) _SUCCESS
#define rtw_validate_ssid(s) ((s)->SsidLength <= 32)
#define rtw_validate_bssid(b) ((void)(b), true)
#define rtw_is_hw_init_completed(a) true
#define RTW_CANNOT_RUN(a) false
#define netif_carrier_on(n) ((void)((n)->carrier = 1))
#define netif_carrier_off(n) ((void)((n)->carrier = 0))
/* A network of its own (ad hoc), which ZyperOS has none of */
#define rtw_cfg80211_ibss_indicate_connect(a) ((void)(a))
#define rtw_update_registrypriv_dev_network(a) ((void)(a))
#define rtw_generate_random_ibss(p) ((void)(p))
#define rtw_create_ibss_cmd(a, flags) _FAIL
/* cfg80211 has each network that the air has */
#define rtw_cfg80211_inform_bss(a, n) ((void)(n), 1)
#define rtw_cfg80211_check_bss(a) ((void)(a), 1)
#define rtw_ch2freq(c) (c)
static struct ieee80211_channel *ieee80211_get_channel(struct wiphy *w, u32 freq)
{
	(void)w; (void)freq;
	return &channel;
}

/* The driver's thread runs its commands later, one after the other */
enum { CMD_LEAVE, CMD_RESET_SECURITY, CMD_SCAN, CMD_JOIN };
static struct { int what; WLAN_BSSID_EX to; } cmds[16];
static int ncmds;
static bool join_cmd_fails;

static u8 enqueue(int what)
{
	cmds[ncmds++].what = what;
	return _SUCCESS;
}
#define rtw_reset_securitypriv_cmd(a) ((void)(a), (void)enqueue(CMD_RESET_SECURITY))
#define rtw_disassoc_cmd(a, ms, queued) ((void)((queued) && enqueue(CMD_LEAVE)))
static u8 rtw_sitesurvey_cmd(_adapter *a, NDIS_802_11_SSID *ssid, int n, void *ch, int nch)
{
	(void)ssid; (void)n; (void)ch; (void)nch;
	set_fwstate(&a->mlmepriv, _FW_UNDER_SURVEY);
	return enqueue(CMD_SCAN);
}
static int rtw_joinbss_cmd(_adapter *a, struct wlan_network *to)
{
	(void)a;
	if (join_cmd_fails) return _FAIL;
	cmds[ncmds].to = to->network;
	return enqueue(CMD_JOIN);
}

static void free_scanqueue(struct mlme_priv *m)
{
	while (!_rtw_queue_empty(&m->scanned_queue)) {
		_list *l = m->scanned_queue.queue.next;

		list_del_init(l);
		list_add_tail(l, &m->free_bss_pool.queue);
	}
}

static struct wlan_network *scanned(struct mlme_priv *m, const u8 *bssid)
{
	for (_list *l = m->scanned_queue.queue.next; l != &m->scanned_queue.queue; l = l->next)
		if (ether_addr_equal(LIST_CONTAINOR(l, struct wlan_network, list)->network.MacAddress, bssid))
			return LIST_CONTAINOR(l, struct wlan_network, list);
	return NULL;
}

/* The network left is taken out of the last scan's, as the driver does */
static void rtw_free_assoc_resources(_adapter *a, int lock_scanned_queue)
{
	struct wlan_network *n = scanned(&a->mlmepriv, a->mlmepriv.cur_network.network.MacAddress);

	(void)lock_scanned_queue;
	if (!n) return;
	list_del_init(&n->list);
	list_add_tail(&n->list, &a->mlmepriv.free_bss_pool.queue);
}

/* A network by the name asked for, and by the address where one was */
static void rtw_check_join_candidate(struct mlme_priv *m, struct wlan_network **candidate, struct wlan_network *n)
{
	if (n->network.Ssid.SsidLength != m->assoc_ssid.SsidLength ||
	    memcmp(n->network.Ssid.Ssid, m->assoc_ssid.Ssid, m->assoc_ssid.SsidLength))
		return;
	if (!*candidate && (!m->assoc_by_bssid || ether_addr_equal(n->network.MacAddress, m->assoc_bssid)))
		*candidate = n;
}

static void rtw_indicate_connect(_adapter *padapter);
static void rtw_indicate_disconnect(_adapter *padapter, u16 reason, u8 locally_generated);
static int rtw_select_and_join_from_scanned_queue(struct mlme_priv *pmlmepriv);
static u8 rtw_do_join(_adapter *padapter);
static void rtw_set_to_roam(_adapter *adapter, u8 to_roam);
static u8 rtw_dec_to_roam(_adapter *adapter);
static u8 rtw_to_roam(_adapter *adapter);

/* The driver's code as it stands, with what it leaves unused */
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-variable"
#pragma GCC diagnostic ignored "-Wunused-but-set-variable"
#pragma GCC diagnostic ignored "-Wunused-parameter"
#pragma GCC diagnostic ignored "-Wunused-label"
#include "ioctl_cfg80211.c"
#include "mlme_linux.c"
#include "rtw_ioctl_set.c"
#include "rtw_mlme.c"
#pragma GCC diagnostic pop

/* cfg80211_rtw_connect, as far as the link goes: busy while it joins, the
 * keys' kind of the network to come, then the join */
static int cfg80211_rtw_connect(struct wiphy *w, struct net_device *ndev, struct cfg80211_connect_params *sme)
{
	_adapter *a = rtw_netdev_priv(ndev);
	NDIS_802_11_SSID ssid = { .SsidLength = (u32)sme->ssid_len };

	(void)w;
	if (check_fwstate(&a->mlmepriv, _FW_UNDER_LINKING)) return -EBUSY;
	memcpy(ssid.Ssid, sme->ssid, sme->ssid_len);
	a->securitypriv.dot11AuthAlgrthm = dot11AuthAlgrthm_8021X;
	a->securitypriv.dot11PrivacyAlgrthm = _AES_;
	return rtw_set_802_11_connect(a, (u8 *)sme->bssid, &ssid) == false ? -1 : 0;
}

/* ---- One handheld ---- */

static struct net_device ndev;
static _adapter *adapter;
static struct wlan_network entries[APS];
static const struct cfg80211_ops ops = { .connect = cfg80211_rtw_connect, .disconnect = cfg80211_rtw_disconnect };

static void start(void)
{
	static _adapter a;
	struct mlme_priv *m = &a.mlmepriv;

	free(ndev.ieee80211_ptr);
	memset(&a, 0, sizeof a);
	memset(&ndev, 0, sizeof ndev);
	memset(&told, 0, sizeof told);
	warned = nevents = ncmds = 0;
	join_cmd_fails = false;
	adapter = &a;
	phy.ops = &ops;
	ndev.priv = a.mlmepriv.nic_hdl = (u8 *)&a;
	a.pnetdev = &ndev;
	a.registrypriv.max_roaming_times = 2; /* os_intfs.c, rtw_max_roaming_times */
	m->fw_state = WIFI_STATION_STATE;
	list_init(&m->free_bss_pool.queue);
	list_init(&m->scanned_queue.queue);
	for (int i = 0; i < APS; i++) {
		air[i].on = air[i].takes = true;
		air[i].bss.held = 0;
		list_add_tail(&entries[i].list, &m->free_bss_pool.queue);
	}
	air[HOST_AGAIN].on = false; /* the same handheld: one network at a time */
	rtw_wdev_alloc(&a, &wiphy);
}

static void scan(void)
{
	struct mlme_priv *m = &adapter->mlmepriv;

	free_scanqueue(m);
	for (int i = 0; i < APS; i++) {
		struct wlan_network *n = LIST_CONTAINOR(m->free_bss_pool.queue.next, struct wlan_network, list);

		if (!air[i].on) continue;
		list_del_init(&n->list);
		memset(&n->network, 0, sizeof n->network);
		memcpy(n->network.MacAddress, air[i].bssid, ETH_ALEN);
		n->network.Ssid.SsidLength = (u32)strlen(air[i].ssid);
		memcpy(n->network.Ssid.Ssid, air[i].ssid, strlen(air[i].ssid));
		list_add_tail(&n->list, &m->scanned_queue.queue);
	}
}

/* rtw_joinbss_event_prehandle, as far as the link goes */
static void joined(const WLAN_BSSID_EX *to)
{
	struct mlme_priv *m = &adapter->mlmepriv;
	struct wlan_network *n = scanned(m, to->MacAddress);
	unsigned long irq;
	bool answered = false;

	for (int i = 0; i < APS; i++)
		answered |= air[i].on && air[i].takes && ether_addr_equal(air[i].bssid, to->MacAddress);
	if (!answered) {
		_clr_fwstate_(m, _FW_UNDER_LINKING);
		_rtw_join_timeout_handler(adapter);
		return;
	}
	_enter_critical_bh(&m->lock, &irq);
	m->cur_network.network = adapter->mlmeextpriv.mlmext_info.network = *to;
	m->cur_network_scanned = n;
	init_fwstate(m, WIFI_STATION_STATE);
	rtw_indicate_connect(adapter);
	_exit_critical_bh(&m->lock, &irq);
}

/* One command of the driver's thread */
static void command(void)
{
	WLAN_BSSID_EX to = cmds[0].to;
	int what = cmds[0].what;

	memmove(cmds, cmds + 1, sizeof cmds - sizeof cmds[0]);
	ncmds--;
	if (what == CMD_RESET_SECURITY) rtw_reset_securitypriv(adapter);
	else if (what == CMD_SCAN) { scan(); rtw_surveydone_event_callback(adapter, NULL); }
	else if (what == CMD_JOIN) joined(&to);
}

/* Until nothing is left to do. cfg80211's work runs once an operation is
 * over; an answer over the air takes longer */
static void settle(void)
{
	do {
		cfg80211_event_work(&ndev);
		if (ncmds) command();
	} while (ncmds || nevents);
}

/* A network goes away with no goodbye: the driver's own check of its link,
 * then rtw_stadel_event_callback for a station, which looks for it again */
static void beacons_end(int ap)
{
	struct mlme_priv *m = &adapter->mlmepriv;
	unsigned long irq;

	air[ap].on = false;
	_enter_critical_bh(&m->lock, &irq);
	rtw_set_to_roam(adapter, (u8)adapter->registrypriv.max_roaming_times);
	rtw_free_assoc_resources(adapter, 1);
	rtw_indicate_disconnect(adapter, WLAN_REASON_EXPIRATION_CHK, false);
	_rtw_roaming(adapter, NULL);
	_exit_critical_bh(&m->lock, &irq);
}

/* ... and with one: the same with no roaming */
static void deauth(int ap)
{
	struct mlme_priv *m = &adapter->mlmepriv;
	unsigned long irq;

	air[ap].on = false;
	_enter_critical_bh(&m->lock, &irq);
	rtw_set_to_roam(adapter, 0);
	rtw_free_assoc_resources(adapter, 1);
	rtw_indicate_disconnect(adapter, 3, false);
	_exit_critical_bh(&m->lock, &irq);
}

static int connect_from(int ap, const u8 *prev_bssid)
{
	struct cfg80211_connect_params sme = {
		.ssid = (const u8 *)air[ap].ssid, .ssid_len = strlen(air[ap].ssid), .bssid = air[ap].bssid,
		.crypto = { WLAN_CIPHER_SUITE_CCMP, 1, { WLAN_CIPHER_SUITE_CCMP } },
	};

	memset(&told, 0, sizeof told);
	return cfg80211_connect(&phy, &ndev, &sme, NULL, prev_bssid);
}

static int join(int ap)
{
	int err = connect_from(ap, NULL);

	settle();
	return err;
}

/* Both sides hold a link to this network, and its keys go in: nl80211's
 * nl80211_key_allowed, then the driver's rtw_cfg80211_set_encryption, which
 * puts none in, and says nothing, where the keys' kind is not 802.1X */
static bool on_network(int ap)
{
	struct wireless_dev *w = ndev.ieee80211_ptr;

	return w->connected && ether_addr_equal(w->u.client.connected_addr, air[ap].bssid) &&
	       check_fwstate(&adapter->mlmepriv, _FW_LINKED) &&
	       ether_addr_equal(adapter->mlmepriv.cur_network.network.MacAddress, air[ap].bssid) &&
	       adapter->securitypriv.dot11AuthAlgrthm == dot11AuthAlgrthm_8021X && ndev.carrier && air[ap].bss.held == 1;
}

static bool on_none(void)
{
	int held = 0;

	for (int i = 0; i < APS; i++) held += air[i].bss.held;
	return !ndev.ieee80211_ptr->connected && !ndev.ieee80211_ptr->u.client.ssid_len && !held && !ndev.carrier &&
	       !check_fwstate(&adapter->mlmepriv, _FW_LINKED | _FW_UNDER_LINKING);
}

static void lost_network(void)
{
	start();
	check(join(HOST) == 0 && told.connected == 1 && on_network(HOST), "a network is joined");

	/* The fault: a match's network ends with its handheld, and the next
	 * one is another */
	memset(&told, 0, sizeof told);
	beacons_end(HOST);
	check(told.disconnected == 0 && !on_none(), "the end is not told while the driver looks for the network again");
	settle();
	check(told.disconnected == 1 && told.rejected == 0,
	      "a network that went away and was not found again is a lost link, no failed connect");
	check(on_none(), "after a lost network cfg80211 and the driver both hold none");
	air[HOST_AGAIN].on = true;
	check(join(HOST_AGAIN) == 0, "the next network's connect reaches the driver");
	check(told.connected == 1 && on_network(HOST_AGAIN), "the next network is joined");
	check(!warned, "no kernel warning over a lost network");

	/* Asked to leave while the driver looks for the network */
	start();
	join(HOME_NEAR);
	memset(&told, 0, sizeof told);
	air[HOME_FAR].on = false;
	beacons_end(HOME_NEAR);
	cfg80211_disconnect(&phy, &ndev, 3, false);
	settle();
	check(told.disconnected == 1 && on_none(), "a disconnect in the middle of roaming ends the link for both");
	check(join(HOST) == 0 && on_network(HOST), "and the next network is joined");

	/* Found again: the link never ended */
	start();
	join(HOST);
	memset(&told, 0, sizeof told);
	beacons_end(HOST);
	air[HOST].on = true;
	settle();
	check(told.roamed == 1 && !told.disconnected && !told.rejected && on_network(HOST),
	      "a network that is back in time keeps its link");
	deauth(HOST);
	settle();
	check(told.disconnected == 1 && !told.rejected && on_none(), "and its end later is a lost link");

	/* Found, and it does not take the handheld back */
	start();
	join(HOST);
	memset(&told, 0, sizeof told);
	beacons_end(HOST);
	air[HOST].on = true;
	air[HOST].takes = false;
	settle();
	check(told.disconnected == 1 && on_none(), "a network that refuses to have the handheld back is a lost link");
	check(join(HOME_NEAR) == 0 && on_network(HOME_NEAR), "and the next network is joined");

	/* A goodbye, and a connect that fails with no link before it */
	start();
	join(HOST);
	memset(&told, 0, sizeof told);
	deauth(HOST);
	settle();
	check(told.disconnected == 1 && !told.rejected && on_none(), "a network that says goodbye is a lost link");
	air[HOME_NEAR].takes = false;
	check(join(HOME_NEAR) == 0 && told.rejected && !told.disconnected && on_none(),
	      "a connect that fails is a failed connect, no lost link");
	check(join(HOME_FAR) == 0 && on_network(HOME_FAR) && !warned, "and the next network is joined");

	/* As a host the handheld has no link to tell of */
	start();
	set_fwstate(&adapter->mlmepriv, WIFI_AP_STATE);
	rtw_cfg80211_indicate_disconnect(adapter, 0, false);
	check(nevents == 0, "a host tells of no link");
}

/* From one access point of the home network to the other, as wpa_supplicant
 * moves: one connect that names the one it leaves */
static void moved(void)
{
	NDIS_802_11_SSID any = { 0 };
	int err;

	start();
	join(HOME_NEAR);
	err = connect_from(HOME_FAR, air[HOME_NEAR].bssid);
	check(!err && nevents == 0, "the old link's end is not told in the middle of the connect that replaces it");
	settle();
	check(told.connected == 1 && !told.disconnected && !told.rejected, "a move to another access point is one connect");
	check(on_network(HOME_FAR), "after a move both hold the new access point, and its keys go in");
	check(!warned, "no kernel warning over a move");
	memset(&told, 0, sizeof told);
	deauth(HOME_FAR);
	settle();
	check(told.disconnected == 1 && !told.rejected && on_none(), "and the new link's end is a lost link");

	/* Asked for while the driver scans: the join waits for the scan's end */
	start();
	join(HOME_NEAR);
	rtw_sitesurvey_cmd(adapter, &any, 1, NULL, 0);
	err = connect_from(HOME_FAR, air[HOME_NEAR].bssid);
	settle();
	check(!err && told.connected == 1 && !told.disconnected && on_network(HOME_FAR) && !warned,
	      "a move asked for during a scan is one connect too");

	/* The new access point refuses */
	start();
	join(HOME_NEAR);
	air[HOME_FAR].takes = false;
	err = connect_from(HOME_FAR, air[HOME_NEAR].bssid);
	settle();
	check(!err && !told.connected && told.disconnected == 1 && on_none() && !warned,
	      "a move that fails is the end of the old link");
	check(join(HOME_NEAR) == 0 && on_network(HOME_NEAR), "and the old access point is joined again");

	/* The driver has no memory for the join, with the old link left: the
	 * connect fails at once. cfg80211 holds the old link then, and
	 * wpa_supplicant's answer to "already" (leave, and ask again) works */
	start();
	join(HOME_NEAR);
	adapter->mlmepriv.LinkDetectInfo.bBusyTraffic = true;
	join_cmd_fails = true;
	check(connect_from(HOME_FAR, air[HOME_NEAR].bssid) != 0, "a join that cannot start is an error");
	settle();
	join_cmd_fails = false;
	scan();
	check(connect_from(HOME_FAR, NULL) == -EALREADY, "and cfg80211 still holds the old link");
	cfg80211_disconnect(&phy, &ndev, 3, false);
	settle();
	check(told.disconnected == 1 && on_none(), "a disconnect then ends it for both");
	scan();
	check(join(HOME_FAR) == 0 && on_network(HOME_FAR) && !warned, "and the network is joined");
}

int main(void)
{
	lost_network();
	moved();
	free(ndev.ieee80211_ptr);
	printf("rtl8188eu-link-check: %d checks, %d failed\n", checks, failed);
	return failed != 0;
}
