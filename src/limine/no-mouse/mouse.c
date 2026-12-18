/* KBL: no-mouse stub for Limine (a52sxq build).
 *
 * The Galaxy A52s has no mouse and no pointer device is ever probed by
 * the parts of Mu-Silicium that KBL enables for this build.
 * This file replaces common/drivers/mouse.c in the Limine build copy:
 * every entry point is a no-op reporting "no mouse", so the stock
 * Limine menu/input code paths that query the mouse simply never see
 * one. menu.c, term.c, gterm.c and getchar.c mouse handling are
 * upstream and unmodified.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 * Limine: Copyright (c) 2019-2026 Mintsuki and contributors.
 */

#include <drivers/mouse.h>

/* Limine headers expect this when their own mouse.c is present. */
#if defined(UEFI)
size_t mouse_get_efi_events(efi_event *events, size_t max) {
    (void)events;
    (void)max;
    return 0;
}

int mouse_handle_efi_event(size_t index) {
    (void)index;
    return 0;
}
#endif

bool mouse_init(void) {
    return false;
}

void mouse_deinit(void) {
}

bool mouse_present(void) {
    return false;
}

bool mouse_state_pending(void) {
    return false;
}

void mouse_flush(void) {
}

void mouse_get_state(struct mouse_state *state) {
    if (state != NULL) {
        *state = (struct mouse_state){0};
    }
}

void mouse_render_pointer(void) {
}

void mouse_render_pointer_overlay(void) {
}

void mouse_erase_pointer(void) {
}
