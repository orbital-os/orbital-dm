#include "terminal.h"

#include "base/dbus.h"
#include "base/file.h"
#include "base/logging.h"
#include "base/strings.h"

#include <chrono>
#include <csignal>
#include <fcntl.h>
#include <linux/kd.h>
#include <linux/vt.h>
#include <sys/ioctl.h>
#include <thread>
#include <unistd.h>

using namespace orbital;

namespace dm {

static int openVt(int vt)
{
    return ::open(("/dev/tty" + std::to_string(vt)).c_str(), O_RDWR | O_NOCTTY | O_CLOEXEC);
}

bool setGraphicsMode(int vt)
{
    const int fd = openVt(vt);
    if (fd < 0)
        return false;

    const bool set = ioctl(fd, KDSETMODE, KD_GRAPHICS) == 0;
    ::close(fd);
    return set;
}

void restoreTextMode(int vt)
{
    const int fd = openVt(vt);
    if (fd < 0)
        return;

    vt_mode mode {};
    int kdMode = KD_TEXT;
    if (ioctl(fd, VT_GETMODE, &mode) == 0 && mode.mode == VT_AUTO
        && ioctl(fd, KDGETMODE, &kdMode) == 0 && kdMode == KD_GRAPHICS)
        ioctl(fd, KDSETMODE, KD_TEXT);

    ::close(fd);
}

bool isControlled(int vt)
{
    const int fd = openVt(vt);
    if (fd < 0)
        return false;

    vt_mode mode {};
    const bool controlled = ioctl(fd, VT_GETMODE, &mode) == 0 && mode.mode == VT_PROCESS;
    ::close(fd);
    return controlled;
}

int activeVt()
{
    const std::optional<std::string> active = base::file::read("/sys/class/tty/tty0/active");
    if (!active)
        return 0;

    const std::string_view name = base::strings::trimmed(*active);
    return name.size() > 3 ? base::strings::toNumber<int>(name.substr(3)).value_or(0) : 0;
}

bool activateSession(const std::string &sessionId)
{
    const base::dbus::Proxy manager(base::dbus::Connection::system(), "org.freedesktop.login1",
                                    "/org/freedesktop/login1", "org.freedesktop.login1.Manager");
    const base::dbus::Reply reply = manager.call("ActivateSession", sessionId);
    if (reply.isError())
        CF_WARNING(base::LogCategory::defaultCategory())
                << "Cannot activate session" << sessionId << reply.error().message;

    return !reply.isError();
}

// The VT held for a switch; the signal handler releases it.
static volatile sig_atomic_t g_releaseFd = -1;

static void releaseVt(int)
{
    if (g_releaseFd >= 0)
        ioctl(g_releaseFd, VT_RELDISP, 1);
}

bool activateSessionKeepingFrame(int fromVt, const std::string &sessionId)
{
    const int fd = fromVt > 0 ? openVt(fromVt) : -1;
    if (fd < 0) {
        restoreTextMode(fromVt);
        return activateSession(sessionId);
    }

    // In VT_PROCESS mode the kernel asks before switching away (SIGUSR1) instead
    // of refusing to leave a VT in KD_GRAPHICS.
    struct sigaction action {};
    struct sigaction previous {};
    action.sa_handler = releaseVt;
    sigemptyset(&action.sa_mask);
    g_releaseFd = fd;
    vt_mode mode {};
    mode.mode = VT_PROCESS;
    mode.relsig = SIGUSR1;
    mode.acqsig = SIGUSR1;
    if (sigaction(SIGUSR1, &action, &previous) != 0 || ioctl(fd, VT_SETMODE, &mode) != 0) {
        g_releaseFd = -1;
        sigaction(SIGUSR1, &previous, nullptr);
        ::close(fd);
        restoreTextMode(fromVt);
        return activateSession(sessionId);
    }

    const bool activated = activateSession(sessionId);
    // The switch completes once the handler has answered; wait for it a little.
    for (int i = 0; activated && i < 100 && activeVt() == fromVt; ++i)
        std::this_thread::sleep_for(std::chrono::milliseconds(10));

    // Given back to the kernel, in text mode, now that it is not on screen.
    mode = {};
    mode.mode = VT_AUTO;
    ioctl(fd, VT_SETMODE, &mode);
    if (activeVt() != fromVt)
        ioctl(fd, KDSETMODE, KD_TEXT);
    g_releaseFd = -1;
    sigaction(SIGUSR1, &previous, nullptr);
    ::close(fd);
    if (activeVt() == fromVt)
        restoreTextMode(fromVt);
    return activated;
}

} // namespace dm
