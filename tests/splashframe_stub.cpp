// SPDX-License-Identifier: BSD-3-Clause

// The daemon under test never touches a display: there is no splash to hold.

#include "daemon/splashframe.h"

namespace dm {

SplashFrame::~SplashFrame() = default;

bool SplashFrame::hold()
{
    return false;
}

bool SplashFrame::replaced()
{
    return true;
}

void SplashFrame::release()
{
}

} // namespace dm
