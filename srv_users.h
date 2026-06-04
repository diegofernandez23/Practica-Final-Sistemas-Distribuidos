#ifndef SRV_USERS_H
#define SRV_USERS_H

#define USER_NAME_LEN 256
#define USER_IP_LEN 16
#define USER_PORT_LEN 6
#define MESSAGE_LEN 256
#define FILE_NAME_LEN 256

// Mensaje pendiente de entregar a un usuario desconectado
typedef struct Message {
    unsigned int id;
    char sender[USER_NAME_LEN];
    char text[MESSAGE_LEN];
    char filename[FILE_NAME_LEN];  // vacio si no hay fichero adjunto
    int has_file;                  // 0 sin fichero 1 con fichero
    struct Message *next;
} Message;

// Informacion que guarda el servidor de cada usuario
typedef struct User {
    char name[USER_NAME_LEN];
    int status;                    // 0: Desconectado, 1: Conectado
    char ip[USER_IP_LEN];          // direccion IP
    char port[USER_PORT_LEN];      // puerto de escucha del cliente
    unsigned int last_id;          // ultimo ID de mensaje asignado a este usuario
    struct Message *pending_msgs;  // lista de mensajes para entregar al conectar
} User;

// Nodo de la lista enlazada de usuarios
struct UserNode {
    User user;
    struct UserNode *next;
};

// Lista global de usuarios, se define en srv_users.c pero se declara aqui para poder usarla en otros archivos
extern struct UserNode *user_list;

// Busca un usuario por nombre
struct UserNode *find_user(const char *name);

// Inserta un mensaje pendiente al final de la lista del usuario
int anyadir_mensajes_pendientes(User *u, const char *sender, unsigned int id, const char *text, const char *filename);

// Libera todos los mensajes pendientes de una lista
void liberar_mensajes_pendientes(Message *msg);

#endif