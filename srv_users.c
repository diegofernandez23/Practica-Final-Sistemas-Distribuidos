#include <stdlib.h>
#include <string.h>
#include "srv_users.h"

// Lista global de usuarios registrados
struct UserNode *user_list = NULL;

// Busca un usuario por nombre en la lista global
struct UserNode *find_user(const char *name) {
    struct UserNode *curr = user_list;

    while (curr != NULL) {
        if (strcmp(curr->user.name, name) == 0) {
            return curr;
        }

        curr = curr->next;
    }

    return NULL;
}

// Guarda un mensaje pendiente
int anyadir_mensajes_pendientes(User *u, const char *sender, unsigned int id, const char *text, const char *filename) {
    Message *nuevo = malloc(sizeof(Message));

    if (nuevo == NULL) {
        return -1;
    }

    memset(nuevo, 0, sizeof(*nuevo));

    nuevo->id = id;
    strncpy(nuevo->sender, sender, sizeof(nuevo->sender) - 1);
    strncpy(nuevo->text, text, sizeof(nuevo->text) - 1);

    // Si filename es NULL o vacio, el mensaje no tiene fichero
    if (filename != NULL && filename[0] != '\0') {
        strncpy(nuevo->filename, filename, sizeof(nuevo->filename) - 1);
        nuevo->has_file = 1;
    } else {
        nuevo->filename[0] = '\0';
        nuevo->has_file = 0;
    }

    nuevo->next = NULL;

    if (u->pending_msgs == NULL) {
        u->pending_msgs = nuevo;
    } else {
        Message *curr = u->pending_msgs;

        while (curr->next != NULL) {
            curr = curr->next;
        }

        curr->next = nuevo;
    }

    return 0;
}

// Libera la memoria de todos los mensajes pendientes
void liberar_mensajes_pendientes(Message *msg) {
    while (msg != NULL) {
        Message *aux = msg;
        msg = msg->next;
        free(aux);
    }
}
