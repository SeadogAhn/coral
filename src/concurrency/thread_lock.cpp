/*!
    \file       thread_lock.cpp
    \brief      Translation unit anchor for thread_lock exports
    \author     seadog.ahn@gmail.com
    \date       2007-2026
*/

#include "thread_lock.h"

namespace coral {
// Modernized std::recursive_mutex / std::shared_mutex implementation is inline/RAII;
// translation unit kept for ABI symbol stability in shared builds.
} // namespace coral
