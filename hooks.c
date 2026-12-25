/* App hooks needed by the fpdoom system code in stage 1 (kept tiny on purpose). */
#include <stdint.h>
#include "syscode.h"

void lcd_appinit(void) {
	struct sys_display *d = &sys_data.display;
	d->w2 = d->w1; d->h2 = d->h1;
}
void keytrn_init(void) {
	uint8_t keymap[64]; int i;
	sys_getkeymap(keymap);
	for (i = 0; i < 64; i++) {
		sys_data.keytrn[0][i] = keymap[i];
		sys_data.keytrn[1][i] = keymap[i] | 1 << 15;
	}
}

