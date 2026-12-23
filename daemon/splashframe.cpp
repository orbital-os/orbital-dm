// SPDX-License-Identifier: BSD-3-Clause

#include "splashframe.h"

#include "base/logging.h"

#include <algorithm>
#include <filesystem>
#include <fcntl.h>
#include <string>
#include <unistd.h>
#include <xf86drm.h>
#include <xf86drmMode.h>

using namespace orbital;

namespace dm {

namespace {

// A framebuffer of `fd` over the buffers of `source`, with the same layout.
uint32_t copyFramebuffer(int fd, uint32_t source)
{
    drmModeFB2 *framebuffer = drmModeGetFB2(fd, source);
    if (!framebuffer)
        return 0;

    uint32_t handles[4] = {};
    uint32_t pitches[4] = {};
    uint32_t offsets[4] = {};
    uint64_t modifiers[4] = {};
    const bool withModifiers = framebuffer->flags & DRM_MODE_FB_MODIFIERS;
    for (int i = 0; i < 4; ++i) {
        handles[i] = framebuffer->handles[i];
        pitches[i] = framebuffer->pitches[i];
        offsets[i] = framebuffer->offsets[i];
        modifiers[i] = handles[i] ? framebuffer->modifier : 0;
    }

    uint32_t copy = 0;
    if (handles[0]
        && drmModeAddFB2WithModifiers(fd, framebuffer->width, framebuffer->height, framebuffer->pixel_format,
                                      handles, pitches, offsets, withModifiers ? modifiers : nullptr, &copy,
                                      withModifiers ? DRM_MODE_FB_MODIFIERS : 0)
                != 0)
        copy = 0;

    // GETFB2 made these handles for us; the new framebuffer keeps the buffers alive.
    for (int i = 0; i < 4; ++i) {
        if (handles[i] && std::find(handles, handles + i, handles[i]) == handles + i)
            drmCloseBufferHandle(fd, handles[i]);
    }
    drmModeFreeFB2(framebuffer);
    return copy;
}

// The connectors that `crtc` drives now.
std::vector<uint32_t> connectorsOf(int fd, const drmModeRes *resources, uint32_t crtc)
{
    std::vector<uint32_t> connectors;
    for (int i = 0; i < resources->count_connectors; ++i) {
        drmModeConnector *connector = drmModeGetConnectorCurrent(fd, resources->connectors[i]);
        if (!connector)
            continue;
        if (connector->connection == DRM_MODE_CONNECTED && connector->encoder_id) {
            drmModeEncoder *encoder = drmModeGetEncoder(fd, connector->encoder_id);
            if (encoder && encoder->crtc_id == crtc)
                connectors.push_back(connector->connector_id);
            drmModeFreeEncoder(encoder);
        }
        drmModeFreeConnector(connector);
    }
    return connectors;
}

} // namespace

SplashFrame::~SplashFrame()
{
    release();
}

bool SplashFrame::hold()
{
    release();

    std::error_code error;
    for (const auto &entry : std::filesystem::directory_iterator("/dev/dri", error)) {
        const std::string name = entry.path().filename().string();
        if (name.rfind("card", 0) != 0)
            continue;

        const int fd = ::open(entry.path().c_str(), O_RDWR | O_CLOEXEC);
        if (fd < 0)
            continue;
        if (drmSetMaster(fd) != 0) {
            // Plymouth still holds it, or a compositor already does.
            ::close(fd);
            continue;
        }

        Card card {fd, {}};
        if (drmModeRes *resources = drmModeGetResources(fd)) {
            for (int i = 0; i < resources->count_crtcs; ++i) {
                drmModeCrtc *crtc = drmModeGetCrtc(fd, resources->crtcs[i]);
                if (crtc && crtc->buffer_id && crtc->mode_valid) {
                    std::vector<uint32_t> connectors = connectorsOf(fd, resources, crtc->crtc_id);
                    const uint32_t copy = connectors.empty() ? 0 : copyFramebuffer(fd, crtc->buffer_id);
                    if (copy
                        && drmModeSetCrtc(fd, crtc->crtc_id, copy, crtc->x, crtc->y, connectors.data(),
                                          int(connectors.size()), &crtc->mode)
                                == 0) {
                        card.crtcs.push_back({crtc->crtc_id, copy});
                    } else if (copy) {
                        drmModeRmFB(fd, copy);
                    }
                }
                drmModeFreeCrtc(crtc);
            }
            drmModeFreeResources(resources);
        }

        // The device stays open, not mastered: the compositor takes it next.
        drmDropMaster(fd);
        if (card.crtcs.empty())
            ::close(fd);
        else
            m_cards.push_back(std::move(card));
    }

    if (!m_cards.empty())
        CF_INFO(base::LogCategory::defaultCategory()) << "Holding the boot splash on" << m_cards.size() << "device(s)";
    return !m_cards.empty();
}

bool SplashFrame::replaced()
{
    for (auto card = m_cards.begin(); card != m_cards.end();) {
        std::erase_if(card->crtcs, [fd = card->fd](const Crtc &held) {
            drmModeCrtc *crtc = drmModeGetCrtc(fd, held.id);
            const bool shown = crtc && crtc->buffer_id == held.framebuffer;
            drmModeFreeCrtc(crtc);
            return !shown;
        });
        if (card->crtcs.empty()) {
            ::close(card->fd);
            card = m_cards.erase(card);
        } else {
            ++card;
        }
    }
    return m_cards.empty();
}

void SplashFrame::release()
{
    for (const Card &card : m_cards)
        ::close(card.fd);
    m_cards.clear();
}

} // namespace dm
