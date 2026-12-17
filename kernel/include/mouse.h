#ifndef MOUSE_H
#define MOUSE_H
#include <stdint.h>

void mouse_init(void);
void mouse_set_bounds(int w, int h);
void mouse_on_byte(uint8_t b);
int  mouse_has_event(void);
void mouse_get(int *x, int *y, int *buttons);
void mouse_clear_event(void);

/* current cursor position (screen coords) */
extern volatile int mouse_x;
extern volatile int mouse_y;
extern volatile int mouse_left;
extern volatile int mouse_right;
extern volatile int mouse_middle;
extern volatile int mouse_moved;

#endif
