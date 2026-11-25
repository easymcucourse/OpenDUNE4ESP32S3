/**
 * @file port_hooks.c
 * Weak default implementations of the platform hooks (see opendune_port.h).
 * The board layer overrides them as drivers are brought up (M1+).
 */

#include "types.h"
#include "gfx.h"

#include "opendune_port.h"

__attribute__((weak)) void OpenDUNE_Port_PresentFrame(const uint8 *fb, const uint16 *pal565, const struct dirty_area *area)
{
	VARIABLE_NOT_USED(fb);
	VARIABLE_NOT_USED(pal565);
	VARIABLE_NOT_USED(area);
}

__attribute__((weak)) void OpenDUNE_Port_PollInput(void)
{
}
