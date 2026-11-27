/* Kernel/Graphics/input_manager.c */
#include "input_manager.h"
#include <stddef.h>

/* Henter dine eksisterende, trygge minnebehandlingsverktøy */
extern void* memory_manager_allocate(uint32_t bytes);
extern void  memory_manager_free(void* ptr);

/* Det dynamiske hode-pekeren for abonnentlisten */
static input_subscriber_node_t* subscriber_list_head = NULL;

void input_manager_init(void) {
    subscriber_list_head = NULL;
}

/**
 * @brief Melder en modul på input-strømmen dynamisk (Legges til i listen)
 */
bool input_subscribe(input_callback_t callback) {
    if (callback == NULL) return false;

    // Alloker en ny node på kjerneheapen live
    input_subscriber_node_t* new_node = (input_subscriber_node_t*)memory_manager_allocate(sizeof(input_subscriber_node_t));
    if (new_node == NULL) return false; // Heapen er full

    new_node->callback = callback;
    new_node->next = subscriber_list_head; // Legg øverst i listen (Z-order prinsipp)
    subscriber_list_head = new_node;

    return true;
}

/**
 * @brief Melder en modul av input-strømmen og frigjør minnet kirurgisk
 */
bool input_unsubscribe(input_callback_t callback) {
    if (callback == NULL || subscriber_list_head == NULL) return false;

    input_subscriber_node_t* current = subscriber_list_head;
    input_subscriber_node_t* previous = NULL;

    while (current != NULL) {
        if (current->callback == callback) {
            // Koble noden ut av den lenkede listen
            if (previous != NULL) {
                previous->next = current->next;
            } else {
                subscriber_list_head = current->next;
            }

            // Frigjør minnet på kjerneheapen live – 0% minnelekkasje
            memory_manager_free(current);
            return true;
        }
        previous = current;
        current = current->next;
    }

    return false; // Callback ble ikke funnet i listen
}

/**
 * @brief Itererer over den dynamiske listen og dytter hendelsen live til alle abonnenter
 */
void input_manager_dispatch_event(input_event_t event) {
    input_subscriber_node_t* current = subscriber_list_head;
    while (current != NULL) {
        if (current->callback != NULL) {
            current->callback(event);
        }
        current = current->next;
    }
}


int input_manager_init_core(void) {
    subscriber_list_head = NULL;
    return 1; /* INIT_OK */
}
