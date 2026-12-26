/**
 * @file PortProbe_posix.cpp
 * @ingroup vmxdeck_web_service
 * @brief macOS and Linux refuse a second listener themselves.
 */

/* ==== Application Includes ================================================ */
#include "PortProbe.h"

namespace vmxdeck::web_service
{

/* ==== Function Implementations ============================================ */

bool
isPortTaken
(
    const std::string & /*host*/,
    uint16_t /*port*/
)
{
    return false;
}

} // namespace vmxdeck::web_service
