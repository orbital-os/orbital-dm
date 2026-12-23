// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <cstdint>
#include <vector>

namespace dm {

// The boot splash's last frame, kept on screen after plymouth has quit.
//
// The kernel removes a DRM client's framebuffers when it closes the device, and
// a framebuffer still on screen goes with its display: plymouth quitting before
// the login screen's compositor has drawn leaves the screen black, and the
// compositor then carries that black frame over. Instead the daemon takes the
// displays for a moment once plymouth is deactivated, puts framebuffers of its
// own on them over plymouth's buffers (the same picture, so nothing changes on
// screen), and gives the displays back. Plymouth can quit at once, and the
// compositor finds the splash on screen to carry over and fade from.
class SplashFrame
{
public:
    SplashFrame() = default;
    ~SplashFrame();

    SplashFrame(const SplashFrame &) = delete;
    SplashFrame &operator=(const SplashFrame &) = delete;

    // Plymouth must have dropped DRM master (plymouth deactivate). True when at
    // least one display now shows a framebuffer of the daemon's.
    bool hold();
    bool isHeld() const { return !m_cards.empty(); }

    // True once no display shows the held frame any more (another DRM master
    // replaced it); the devices are then closed.
    bool replaced();

    // Closes the devices; a display still showing the held frame goes back to
    // the kernel's console.
    void release();

private:
    struct Crtc {
        uint32_t id = 0;
        uint32_t framebuffer = 0;
    };
    struct Card {
        int fd = -1;
        std::vector<Crtc> crtcs;
    };

    std::vector<Card> m_cards;
};

} // namespace dm
