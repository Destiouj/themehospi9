/* Open Transport + mbedTLS + GitHub Releases updater & version picker glue for ThemeHospi9. */
#include "mac9_net_glue.h"
#include "mac9_sys.h"
#include "updater.h"

#include "net/net.h"
#include "net/roots.h"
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
static bool g_inited = false;

void Mac9Net_Init(bool *running_flag)
{
    if (g_inited)
        return;
    g_inited = true;

    g_entropy = au_mac_entropy_new();
    long err = 0;
    g_ot = au_ot_net_new(g_entropy, &err);
    if (!g_ot)
        return;

    g_net = au_net_new(au_ot_net_ops(g_ot));
    if (!g_net)
        return;

    char rerr[128] = {0};
    g_roots = au_roots_load(kEmbeddedRoots, sizeof(kEmbeddedRoots), rerr, sizeof(rerr));
    if (g_roots)
        au_net_set_roots(g_net, g_roots);

    updater_init(g_net, running_flag, true, NULL);
}

void Mac9Net_Pump(void)
{
    if (!g_net)
        return;
    if (au_net_active(g_net) > 0 || updater_busy()) {
        au_net_pump(g_net);
    }
    updater_idle();
}

bool Mac9Net_HandleEvent(EventRecord *ev)
{
    if (!g_net || !ev)
        return false;
    return updater_handle_event(ev);
}

bool Mac9Net_IsBusy(void)
{
    return g_net ? updater_busy() : false;
}

void Mac9Net_CheckUpdates(void)
{
    if (!g_net) {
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
    if (!g_net) {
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
    if (!g_inited)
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
    g_inited = false;
}
