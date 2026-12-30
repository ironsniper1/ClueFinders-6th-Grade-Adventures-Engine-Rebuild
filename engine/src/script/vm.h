/* Script interpreter: a port of the engine's YThread (step: the opcode dispatcher), YHeap (variables by
 * name) and YVariable (values; pevaluate / operate evaluate expression templates).
 * Native classes (RAnimation, RCharacter, RQueue ...) and commands (PlaySound, RandomNumber ...) are
 * registered by the engine; anything unregistered becomes a logged stub so a script still runs through. */
#ifndef CF6_VM_H
#define CF6_VM_H

#include <stdint.h>
#include "mps.h"

typedef enum { VAL_NONE = 1, VAL_STR = 2, VAL_INT = 3, VAL_FLT = 4, VAL_OBJ = 5 } val_type;

typedef struct vm vm;
typedef struct vm_obj vm_obj;
typedef struct vm_class vm_class;

typedef struct {
    val_type t;
    int32_t i;
    double f;
    char *s;     /* VAL_STR: owned */
    vm_obj *o;   /* VAL_OBJ */
} value;

/* set / get return VM_PROP_STORE for properties kept by the VM itself (event handlers such as mouseDown,
 * userData ...), read back with vm_obj_prop */
enum { VM_UNKNOWN = -1, VM_OK = 0, VM_PROP_STORE = 1 };

struct vm_class {
    const char *name;
    int  (*create)(vm *v, vm_obj *o, int argc, const value *argv);      /* 0 ok */
    void (*destroy)(vm *v, vm_obj *o);                                  /* "drop": the object goes away */
    int  (*play)(vm *v, vm_obj *o, const char *method, int argc, const value *argv);
    int  (*set)(vm *v, vm_obj *o, const char *prop, const value *val);
    int  (*get)(vm *v, vm_obj *o, const char *prop, int argc, const value *argv, value *out);
    /* "a=b" with b an object makes a copy (the classes' copy virtual, slot 1); NULL: the two share it */
    int  (*copy)(vm *v, vm_obj *dst, const vm_obj *src);
};

struct vm_obj {
    const vm_class *cls;  /* NULL: stub for an unregistered class */
    char *class_name;
    int id;
    int dead;             /* dropped: kept allocated so stale references stay safe */
    char *var_name;       /* the variable it was made in ("answerH.3"): script property "name" */
    void *data;
    vm_obj *next;
};

typedef int (*vm_command_fn)(vm *v, int argc, const value *argv, value *result);

enum { VM_RUNNING, VM_YIELDED, VM_WAITING, VM_IDLE, VM_ENDED };

vm  *vm_new(void);
void vm_seed(uint32_t seed);  /* where RandomNumber starts */
void vm_free(vm *v);
int  vm_load(vm *v, const void *data, size_t size, const char *name);  /* replaces the current script */
void vm_register_class(vm *v, const vm_class *c);
void vm_register_command(vm *v, const char *name, vm_command_fn fn);

/* Runs the main thread until it yields, waits, idles or ends, or `budget` instructions pass. */
int  vm_run(vm *v, uint32_t now_ms, int budget);
/* Runs procedure `proc` as an interrupt (events: mouseDown handlers ...), with RECEIVER set to `receiver`. */
int  vm_fire(vm *v, const char *proc, vm_obj *receiver);
const char *vm_relay_target(const vm *v);  /* set by "relay": the next script to load, or NULL */
void vm_clear_relay(vm *v);
/* YThread::set on a relay: YThread::kill stops the thread and YHeap::kill drops every variable (and the
 * objects they hold), before the next script is compiled with vm_load. Variables whose names start with
 * keep_prefix survive: the port keeps RWorldPort's state there, which in the engine is outside the heap. */
void vm_reset(vm *v, const char *keep_prefix);
extern int vm_trace;                /* forget it and go back to waiting for events */

/* events from the engine (mouseDown, finished ...): queued, then run by vm_dispatch_events */
void vm_post_event(vm *v, const char *proc, vm_obj *receiver);
void vm_event_result(vm *v, int n);  /* what the script reads as RESULT in the event posted last */
int  vm_dispatch_events(vm *v);  /* runs queued events, those they post included (bounded); returns the count */

/* the object a variable holds ("joni", "charHelp.1"), or NULL */
vm_obj *vm_find_object(vm *v, const char *var_name);
/* calls as the script makes them (used by PropertyAction and friends) */
void vm_obj_set(vm *v, vm_obj *o, const char *prop, const value *val);
/* the same with more words after the value, as "set obj prop value w1 w2" */
void vm_obj_set_words(vm *v, vm_obj *o, const char *prop, const value *val, int argc, const value *argv);
void vm_obj_play(vm *v, vm_obj *o, const char *method, int argc, const value *argv);
/* inside a class's set hook: the words after the value ("set dataset currentDataset i level": level) */
int  vm_set_extra(vm *v, const value **argv);
/* inside a class's play hook: what the script reads as RESULT (YSetRESULT) */
void vm_set_result(vm *v, int n);
int  vm_quit_wanted(const vm *v);  /* a script ran "quit" */
/* a property the VM keeps for the object (see VM_PROP_STORE): 0 and *out set if present */
int  vm_obj_prop(vm *v, vm_obj *o, const char *prop, value *out);

/* values */
void val_free(value *x);
void val_copy(value *dst, const value *src);
void val_int(value *x, int32_t i);
void val_str(value *x, const char *s);
void val_obj(value *x, vm_obj *o);
double val_num(const value *x);
void vm_spy(vm *v, const char *names);                  /* logs the variables "a,b.*": tests */
const char *vm_var_of(vm *v, const void *obj);          /* the variable that holds an object: tests */
const char *val_text(const value *x, char *buf, size_t n);  /* text form, as the engine's value() */

/* variables by name (YHeap) */
const value *vm_var_get(vm *v, const char *name);
void vm_var_set(vm *v, const char *name, const value *x);

/* logging hook: every native call and every unknown name goes through here */
extern void (*vm_log)(const char *fmt, ...);

/* counters for the coverage report */
typedef struct { long instructions, native_calls, stub_calls, errors; } vm_stats;
const vm_stats *vm_get_stats(const vm *v);

#endif
