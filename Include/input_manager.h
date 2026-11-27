/* Include/input_manager.h */
#ifndef INPUT_MANAGER_H
#define INPUT_MANAGER_H

#include <stdint.h>
#include <stdbool.h>

typedef enum {
    EVENT_KEY_DOWN,
    EVENT_KEY_UP,
    EVENT_MOUSE_MOVE,
    EVENT_MOUSE_CLICK
} input_event_type_t;

typedef struct {
    input_event_type_t type;
    char               ascii;
    uint8_t            scancode;
    int32_t            mouse_x;
    int32_t            mouse_y;
    bool               left_button;
    bool               right_button;
} input_event_t;

typedef void (*input_callback_t)(input_event_t event);

/* 👑 HEL-DYNAMISK NODEKONTRAKT: Ingen faste arrays! */
typedef struct input_subscriber_node {
    input_callback_t              callback;
    struct input_subscriber_node* next;
} input_subscriber_node_t;

void input_manager_init(void);

/* Dynamiske registrerings- og avmeldingsfunksjoner */
bool input_subscribe(input_callback_t callback);
bool input_unsubscribe(input_callback_t callback);

void input_manager_dispatch_event(input_event_t event);

#endif /* INPUT_MANAGER_H */
