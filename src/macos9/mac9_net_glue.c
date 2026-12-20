/* Open Transport + mbedTLS + GitHub Releases updater & version picker glue for ThemeHospi9.
 * Lazy-initializes Open Transport & X.509 root CA store after game startup so boot is fast! */
#include "mac9_net_glue.h"
#include "mac9_sys.h"
#include "updater.h"

#include "net/net.h"
#include "net/roots.h"
#include "platform/macos9/appearance.h"
#include "platform/macos9/entropy.h"
#include "platform/macos9/net_ot.h"

#include <stddef.h>

static const unsigned char kEmbeddedRoots[] = {
#embed "../../assets/aura-roots.bin"
};

static AuMacEntropy *g_entropy = NULL;
static AuOtNet *g_ot = NULL;
static AuNet *g_net = NULL;
static AuRootStore *g_roots = NULL;
static bool *g_running_flag = NULL;
static bool g_registered = false;
static bool g_net_ready = false;
static bool g_net_failed = false;
static uint32_t g_defer_until_ms = 0;

static bool ensure_net_ready(bool auto_check)
{
    if (g_net_ready)
        return g_net != NULL;
    if (g_net_failed)
        return false;

    if (!g_entropy)
        g_entropy = au_mac_entropy_new();
    long err = 0;
    g_ot = au_ot_net_new(g_entropy, &err);
    if (!g_ot) {
        g_net_failed = true;
        return false;
    }

    g_net = au_net_new(au_ot_net_ops(g_ot));
    if (!g_net) {
        g_net_failed = true;
        return false;
    }

    char rerr[128] = {0};
    g_roots = au_roots_load(kEmbeddedRoots, sizeof(kEmbeddedRoots), rerr, sizeof(rerr));
    if (g_roots)
        au_net_set_roots(g_net, g_roots);

    updater_init(g_net, g_running_flag, auto_check, NULL);
    g_net_ready = true;
    return true;
}

void Mac9Net_Init(bool *running_flag)
{
    if (g_registered)
        return;
    g_registered = true;
    g_running_flag = running_flag;
    RegisterAppearanceClient();
    /* Seed entropy early from user/system events while deferring Open Transport & X.509 roots */
    g_entropy = au_mac_entropy_new();
    g_defer_until_ms = Mac9_GetTicks() + 4000u;
}

void Mac9Net_Pump(void)
{
    if (!g_registered)
        return;
    if (g_entropy)
        au_mac_entropy_idle(g_entropy);
    if (!g_net_ready && !g_net_failed) {
        if (Mac9_GetTicks() < g_defer_until_ms)
            return;
        ensure_net_ready(true);
    }
    if (g_net)
        au_net_pump(g_net);
    if (g_ot)
        au_ot_net_idle(g_ot);
    if (g_net)
        updater_idle();
}

bool Mac9Net_HandleEvent(EventRecord *ev)
{
    if (!ev)
        return false;
    if (g_entropy)
        au_mac_entropy_event(g_entropy, ev);
    if (!g_net)
        return false;
    return updater_handle_event(ev);
}

bool Mac9Net_IsBusy(void)
{
    return g_net ? updater_busy() : false;
}

void Mac9Net_CheckUpdates(void)
{
    if (!ensure_net_ready(false)) {
        Mac9_ShowCursor(true);
        Str255 p;
        Mac9_ToPStr("Open Transport networking is unavailable.", p);
        ParamText(p, (ConstStringPtr)"\p", (ConstStringPtr)"\p", (ConstStringPtr)"\p");
        StopAlert(132, NULL);
        return;
    }
    Mac9_ShowCursor(true);
    updater_check_now();
}

void Mac9Net_OpenVersions(void)
{
    if (!ensure_net_ready(false)) {
        Mac9_ShowCursor(true);
        Str255 p;
        Mac9_ToPStr("Open Transport networking is unavailable.", p);
        ParamText(p, (ConstStringPtr)"\p", (ConstStringPtr)"\p", (ConstStringPtr)"\p");
        StopAlert(132, NULL);
        return;
    }
    Mac9_ShowCursor(true);
    updater_open_versions();
}

void Mac9Net_Shutdown(void)
{
    if (!g_registered)
        return;
    if (g_net) {
        updater_shutdown();
        au_net_free(g_net);
        g_net = NULL;
    }
    if (g_roots) {
        au_roots_free(g_roots);
        g_roots = NULL;
    }
    if (g_ot) {
        au_ot_net_free(g_ot);
        g_ot = NULL;
    }
    if (g_entropy) {
        au_mac_entropy_free(g_entropy);
        g_entropy = NULL;
    }
    updater_finish_relaunch();
    g_net_ready = false;
    g_registered = false;
}
