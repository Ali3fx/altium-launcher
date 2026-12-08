/* spacemouse-bridge: receives SpaceMouse motion from 3Dconnexion's macOS driver
 * (3DxWare, through its 3DconnexionClient framework) and publishes it in a small
 * shared file for the Windows-side TDxInput stand-in running inside Wine.
 *
 *   spacemouse-bridge <pid of Altium> <state file> [--always] [--log file]
 *
 * The device is claimed only while the given process is the frontmost Mac app
 * (--always: whatever is in front, for testing). Exits when the process is gone.
 * Needs 3DxWare for macOS; exits at once without it. */
#import <AppKit/AppKit.h>
#include <3DconnexionClient/ConnexionClientAPI.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <signal.h>
#include <unistd.h>
#include <dlfcn.h>
#include "state.h"

static struct sm_state *state;
static uint16_t client;
static FILE *logfile;
static unsigned long axis_events, button_events;
static int max_axis[6];

static void logmsg(const char *fmt, ...)
{
    va_list ap;
    if (!logfile) return;
    va_start(ap, fmt); vfprintf(logfile, fmt, ap); va_end(ap);
    fputc('\n', logfile); fflush(logfile);
}

static void publish(const int16_t *axis, const uint32_t *buttons)
{
    state->seq++;
    if (axis) memcpy(state->axis, axis, sizeof(state->axis));
    if (buttons) state->buttons = *buttons;
    state->seq++;
}

static void on_message(unsigned int product, unsigned int type, void *arg)
{
    ConnexionDeviceState *s = arg;
    if (type != kConnexionMsgDeviceState || !s || s->client != client) return;
    if (s->command == kConnexionCmdHandleAxis)
    {
        for (int i = 0; i < 6; i++) if (abs(s->axis[i]) > max_axis[i]) max_axis[i] = abs(s->axis[i]);
        axis_events++;
        publish(s->axis, NULL);
    }
    else if (s->command == kConnexionCmdHandleButtons)
    {
        uint32_t buttons = s->buttons;
        button_events++;
        publish(NULL, &buttons);
    }
}
static void on_added(unsigned int product) { logmsg("device added: product 0x%x", product); }
static void on_removed(unsigned int product) { logmsg("device removed: product 0x%x", product); }

static void quit(int sig)
{
    static const int16_t zero[6];
    static const uint32_t none;
    if (state) { publish(zero, &none); state->active = 0; state->heartbeat = 0; }
    if (client) { UnregisterConnexionClient(client); CleanupConnexionHandlers(); }
    logmsg("exit: %lu motion events, %lu button events, largest axis values %d %d %d %d %d %d",
           axis_events, button_events, max_axis[0], max_axis[1], max_axis[2], max_axis[3], max_axis[4], max_axis[5]);
    _exit(0);
}

int main(int argc, char *argv[])
{
    static uint8_t name[] = "\x0f" "Altium Designer";   /* Pascal string */
    int always = 0, fd, active = -1;
    pid_t target;

    if (argc < 3) { fprintf(stderr, "usage: %s <pid> <state file> [--always] [--log file]\n", argv[0]); return 2; }
    target = atoi(argv[1]);
    for (int i = 3; i < argc; i++)
    {
        if (!strcmp(argv[i], "--always")) always = 1;
        else if (!strcmp(argv[i], "--log") && i + 1 < argc) logfile = fopen(argv[++i], "w");
    }
    if (!dlsym(RTLD_DEFAULT, "SetConnexionHandlers")) { logmsg("3DxWare is not installed"); return 3; }

    if ((fd = open(argv[2], O_RDWR | O_CREAT, 0644)) < 0 || ftruncate(fd, sizeof(*state)) < 0) { perror(argv[2]); return 1; }
    state = mmap(NULL, sizeof(*state), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (state == MAP_FAILED) { perror("mmap"); return 1; }
    memset(state, 0, sizeof(*state));
    state->magic = SM_MAGIC;

    int16_t err = SetConnexionHandlers(on_message, on_added, on_removed, true);
    if (err) { logmsg("SetConnexionHandlers failed: %d", err); return 3; }
    client = RegisterConnexionClient(kConnexionClientManual, name, kConnexionClientModeTakeOver, kConnexionMaskAll);
    if (!client) { logmsg("RegisterConnexionClient failed"); CleanupConnexionHandlers(); return 3; }
    SetConnexionClientButtonMask(client, kConnexionMaskAllButtons);
    logmsg("registered as client %u, watching pid %d%s", client, target, always ? " (always active)" : "");
    signal(SIGTERM, quit); signal(SIGINT, quit); signal(SIGHUP, quit);

    for (;;)
    {
        @autoreleasepool
        {
            [[NSRunLoop currentRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.2]];
            if (kill(target, 0) < 0 && !always) quit(0);
            int want = always || [[[NSWorkspace sharedWorkspace] frontmostApplication] processIdentifier] == target;
            if (want != active)
            {
                int32_t result = 0;
                int16_t r = ConnexionClientControl(client, want ? kConnexionCtlActivateClient : kConnexionCtlDeactivateClient, 0, &result);
                logmsg("%s -> %d (result %d)", want ? "activate" : "deactivate", r, result);
                if (!want) { static const int16_t zero[6]; static const uint32_t none; publish(zero, &none); }
                state->active = want;
                active = want;
            }
            state->heartbeat = (uint32_t)time(NULL);
        }
    }
}
