/* Trinkets: the engine's screen objects (decomp: OMTrinket, OMWindow's trinket list).
 * A scene holds a background and a z-ordered list of trinkets, redraws only dirty rectangles
 * (OMTrinket::trInvalidate / trMakePartlyDirty) and sends pointer events to the trinket under the cursor
 * (OMTrinket::covers, mouseDown, mouseUp). */
#ifndef CF6_TRINKET_H
#define CF6_TRINKET_H

#include <stdint.h>
#include "../platform/platform.h"
#include "../rsc/aseq.h"

typedef aseq_clip rect;  /* half-open */

typedef struct trinket trinket;
typedef struct scene scene;

/* what the pointer does to a trinket (OMTrinketWorld::handleMouseDown, handleMouseMove, handleMouseUp) */
enum { TE_DOWN, TE_UP, TE_DBLCLICK, TE_FLY_ON, TE_FLY_OFF, TE_DRAG };

typedef struct {
    /* draws into the 640x480 frame; (dx, dy) is the view origin to subtract from scene coordinates */
    void (*paint)(trinket *t, uint8_t *fb, const rect *clip, int dx, int dy);
    void (*update)(trinket *t, uint32_t now_ms);          /* the engine's idle step */
    int  (*covers)(trinket *t, int x, int y);              /* NULL: the whole box */
} trinket_class;

struct trinket {
    const trinket_class *cls;
    scene *scene;
    trinket *next;     /* scene list, lowest z first */
    rect box;          /* in scene coordinates (see scene.view_x) */
    int z;
    int visible;
    int touchy;        /* receives pointer events */
    int movable;       /* the pointer can drag it */
    int frozen;        /* bits: 1 PauseEverything, 2 a dialog; stands still and gets no pointer (OMTrinket::flags 0x3af) */
    int tag;           /* the scripts' own number for it */
    int tracking;      /* 1 normal; 2, 3: follows the pointer without a button held (3 stays on the screen) */
    int cursor, grab;  /* the cursor over it, and while it is held; 0: the default */
    void *obj;         /* the script's object, which gets the events; or NULL */
    void (*hook)(trinket *t, int event, int dx, int dy);  /* the engine class it is a part of (a character ...) */
    void *hook_arg;
    const char *name;  /* for logs */
};

#define SCENE_MAX_DIRTY 32

/* Scene coordinates are the screen's own. */
#define SCENE_VIEW_X 0
#define SCENE_VIEW_Y 0

struct scene {
    trinket *first;
    const uint8_t *bg;  /* 8-bit background, bg_w x bg_h, at scene (0, 0) */
    int view_x, view_y; /* scene point shown at the screen's top-left */
    int bg_w, bg_h;
    unsigned bg_gen;    /* counts the backgrounds set */
    rect dirty[SCENE_MAX_DIRTY];
    int ndirty;
    int black;          /* the screen is black and nothing is drawn (EffectsWindow after goToBlack) */
    int covered, cover_z;  /* a full-screen page lies at cover_z: what is under it is not drawn (twSetZDepth) */
    trinket **pass;     /* the pass in progress of scene_update; scene_remove takes trinkets out of it */
    int npass;
};

void scene_init(scene *s, const uint8_t *bg, int bg_w, int bg_h);
void scene_add(scene *s, trinket *t);        /* keeps z order */
void scene_invalidate(scene *s, const rect *r);         /* scene coordinates */
void scene_invalidate_screen(scene *s, const rect *r);  /* screen coordinates */
void scene_update(scene *s, uint32_t now_ms);
void scene_copy_background(const scene *s, uint8_t *dst, const rect *r);  /* r in scene coordinates; black past its edges */
int  scene_at_bottom(const scene *s, const trinket *t, const rect *r);    /* no trinket shown below t touches r */
void scene_render(scene *s, uint8_t *fb);    /* redraws dirty rectangles only */
trinket *scene_hit(scene *s, int x, int y);  /* topmost visible, touchy trinket covering scene (x, y) */

void trinket_set_box(trinket *t, const rect *r);  /* invalidates old and new area */
void trinket_set_visible(trinket *t, int visible);
void trinket_move(trinket *t, int dx, int dy);
void trinket_set_z(trinket *t, int z);          /* moves it in the scene's z order */
void scene_remove(scene *s, trinket *t);
static inline int trinket_shown(const trinket *t) { return t->visible; }

#endif
