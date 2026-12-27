/* gesture.c: what fingers on a precision touchpad mean. Positions in 1/100 mm, from the top left. */
#ifndef GESTURE_H
#define GESTURE_H
typedef struct { int id, x, y, palm; } Touch;                /* palm: the pad itself says that this is no finger */
void gesture_size(int w, int h); void gesture_frame(u64 t, const Touch *c, int n, int pressed); void gesture_tick(u64 t);
void gesture_typed(u64 t); void gesture_reset(void); int gesture_active(void); const char *gesture_name(void);
/* what comes out: pointer.c */
void pad_move(int dx, int dy); void pad_buttons(int b); void pad_scroll(int dy, int per_s); void pad_pinch(int ratio); void pad_swipe(int way);
/* the touch screen */
void touch_frame(u64 t, const Touch *c, int n); void touch_tick(u64 t); int touch_active(void); void touch_stop(void);
void scr_contact(void); void scr_tap(int x, int y); void scr_hold(int x, int y); void scr_drag(int x, int y); void scr_drop(void); void scr_scroll(int dy, int x, int y); void scr_pinch(int ratio, int x, int y);
void screen_touch(u64 t, const Touch *c, int n, int w, int h);              /* pointer.c: from touchpad.c; w, h: the screen in 1/100 mm */
#endif
