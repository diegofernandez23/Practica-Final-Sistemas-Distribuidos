#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <netdb.h>
#include <netinet/in.h>
#include <unistd.h>
#include <pthread.h>
#include <signal.h>
#include <arpa/inet.h>
#include <sys/types.h>
#include <sys/socket.h>
#include "lines.h"
#include "srv_users.h"
#include "log_op.h"

#define MAX_STRING_LEN 256
#define IP_LEN 16
#define PORT_LEN 6
#define ID_LEN 11

struct thread_args {
    int socket;
    char ip[IP_LEN];
};

// Socket principal del servidor
int sd_servidor;

// Mutex para proteger la lista de usuarios
pthread_mutex_t mutex_operaciones;

// Libera todos los usuarios registrados
void liberar_usuarios() {
    struct UserNode *curr = user_list;

    // Recorrer toda la lista global
    while (curr != NULL) {
        struct UserNode *aux = curr;

        // Avanzar antes de liberar el nodo actual
        curr = curr->next;

        // Liberar tambien sus mensajes pendientes
        liberar_mensajes_pendientes(aux->user.pending_msgs);

        // Liberar el nodo del usuario
        free(aux);
    }

    // Dejar la lista vacia
    user_list = NULL;
}

// Gestiona Ctrl+C para cerrar el servidor
void manejador_sigint(int sig) {
    printf("\ns> Cerrando servidor\n");

    (void)sig; // Evitar warning de parametro no usado

    // Cerrar el socket principal
    close(sd_servidor);

    // Proteger la lista antes de liberarla
    pthread_mutex_lock(&mutex_operaciones);
    liberar_usuarios();
    pthread_mutex_unlock(&mutex_operaciones);

    // Destruir el mutex antes de salir
    pthread_mutex_destroy(&mutex_operaciones);

    exit(0);
}

// Avisa al servidor RPC de una operacion realizada
void avisar_rpc(const char *user, const char *operation, const char *filename) {
    CLIENT *clnt;
    log_data data;
    char *rpc_ip;

    // Leer IP del servidor RPC desde variable de entorno
    rpc_ip = getenv("LOG_RPC_IP");

    if (rpc_ip == NULL) {
        return;
    }

    // Crear cliente RPC usando TCP
    clnt = clnt_create(rpc_ip, LOG_OP_PROG, LOG_OP_VERS, "tcp");

    if (clnt == NULL) {
        return;
    }

    // Rellenar datos
    data.user = (char *)user;
    data.operation = (char *)operation;
    data.filename = (char *)filename;

    // Llamar al RPC
    log_operation_1(data, NULL, clnt);

    // Destruir cliente RPC
    clnt_destroy(clnt);
}


// Marca un usuario como desconectado
void marcar_desconectado(User *u) {
    // Cambiar el estado del usuario
    u->status = 0;

    // Borrar la ip almacenada
    memset(u->ip, 0, sizeof(u->ip));

    // Borrar el puerto almacenado
    memset(u->port, 0, sizeof(u->port));
}

// Elimina un mensaje pendiente despues de entregarlo
int eliminar_mensaje_pendiente(User *u, const char *sender, unsigned int id) {
    Message *curr = u->pending_msgs;
    Message *prev = NULL;

    // Recorrer la lista de mensajes pendientes
    while (curr != NULL) {

        // Buscar por id y remitente
        if (curr->id == id && strcmp(curr->sender, sender) == 0) {

            // Si era el primer mensaje de la lista
            if (prev == NULL) {
                u->pending_msgs = curr->next;
            } else {
                prev->next = curr->next;
            }

            // Liberar el mensaje entregado
            free(curr);
            return 0;
        }

        // Avanzar en la lista
        prev = curr;
        curr = curr->next;
    }

    return -1;
}

// Entrega un mensaje al socket de escucha de un cliente
int entregar_a_cliente(const char *ip, const char *port, const char *sender, unsigned int id, const char *text) {
    int sc;
    struct sockaddr_in client_addr;
    char id_str[ID_LEN];

    // Crear socket para conectar con el cliente destino
    sc = socket(AF_INET, SOCK_STREAM, 0);
    if (sc < 0) {
        return -1;
    }

    // Preparar la direccion del cliente
    memset(&client_addr, 0, sizeof(client_addr));
    client_addr.sin_family = AF_INET;
    client_addr.sin_addr.s_addr = inet_addr(ip);
    client_addr.sin_port = htons(atoi(port));

    // Conectar con el hilo de escucha del cliente
    if (connect(sc, (struct sockaddr *)&client_addr, sizeof(client_addr)) < 0) {
        close(sc);
        return -1;
    }

    // Pasar el id a string porque el protocolo envia cadenas
    snprintf(id_str, sizeof(id_str), "%u", id);

    // Enviar operacion y campos en el orden del protocolo
    if (send_string(sc, "SEND_MESSAGE") < 0 ||
        send_string(sc, sender) < 0 ||
        send_string(sc, id_str) < 0 ||
        send_string(sc, text) < 0) {
        close(sc);
        return -1;
    }

    // Cerrar la conexion de esta operacion
    close(sc);
    return 0;
}

// Entrega un mensaje con fichero adjunto al cliente destino
int entregar_a_cliente_attach(const char *ip, const char *port, const char *sender, unsigned int id, const char *text, const char *filename) {
    int sc;
    struct sockaddr_in client_addr;
    char id_str[ID_LEN];

    // Crear socket TCP para conectar con el cliente
    sc = socket(AF_INET, SOCK_STREAM, 0);
    if (sc < 0) {
        return -1;
    }

    // Preparar direccion del cliente destino
    memset(&client_addr, 0, sizeof(client_addr));
    client_addr.sin_family = AF_INET;
    client_addr.sin_addr.s_addr = inet_addr(ip);
    client_addr.sin_port = htons(atoi(port));

    // Conectar con el hilo de escucha del cliente
    if (connect(sc, (struct sockaddr *)&client_addr, sizeof(client_addr)) < 0) {
        close(sc);
        return -1;
    }

    // Convertir id numerico a cadena
    snprintf(id_str, sizeof(id_str), "%u", id);

    // Enviar operacion y campos siguiendo el protocolo
    if (send_string(sc, "SEND_MESSAGE_ATTACH") < 0 ||
        send_string(sc, sender) < 0 ||
        send_string(sc, id_str) < 0 ||
        send_string(sc, text) < 0 ||
        send_string(sc, filename) < 0) {
        close(sc);
        return -1;
    }

    // Cerrar conexion tras enviar el mensaje
    close(sc);
    return 0;
}

// Envia al remitente la confirmacion de entrega
int envio_mensaje_ack(const char *ip, const char *port, unsigned int id) {
    int sc;
    struct sockaddr_in client_addr;
    char id_str[ID_LEN];

    // Crear socket para conectar con el remitente
    sc = socket(AF_INET, SOCK_STREAM, 0);
    if (sc < 0) {
        return -1;
    }

    // Preparar la direccion del remitente
    memset(&client_addr, 0, sizeof(client_addr));
    client_addr.sin_family = AF_INET;
    client_addr.sin_addr.s_addr = inet_addr(ip);
    client_addr.sin_port = htons(atoi(port));

    // Conectar al hilo de escucha del remitente
    if (connect(sc, (struct sockaddr *)&client_addr, sizeof(client_addr)) < 0) {
        close(sc);
        return -1;
    }

    // Convertir el identificador a cadena
    snprintf(id_str, sizeof(id_str), "%u", id);

    // Enviar el ack siguiendo el protocolo
    if (send_string(sc, "SEND_MESS_ACK") < 0 ||
        send_string(sc, id_str) < 0) {
        close(sc);
        return -1;
    }

    // Cerrar la conexion
    close(sc);
    return 0;
}

// Envia al remitente la confirmacion de entrega de un mensaje con fichero
int envio_mensaje_attach_ack(const char *ip, const char *port, unsigned int id, const char *filename) {
    int sc;
    struct sockaddr_in client_addr;
    char id_str[ID_LEN];

    // Crear socket TCP para conectar con el remitente
    sc = socket(AF_INET, SOCK_STREAM, 0);
    if (sc < 0) {
        return -1;
    }

    // Preparar direccion del cliente remitente
    memset(&client_addr, 0, sizeof(client_addr));
    client_addr.sin_family = AF_INET;
    client_addr.sin_addr.s_addr = inet_addr(ip);
    client_addr.sin_port = htons(atoi(port));

    // Conectar con el hilo de escucha del remitente
    if (connect(sc, (struct sockaddr *)&client_addr, sizeof(client_addr)) < 0) {
        close(sc);
        return -1;
    }

    // Convertir id numerico a cadena
    snprintf(id_str, sizeof(id_str), "%u", id);

    // Enviar ack con el id y el nombre del fichero
    if (send_string(sc, "SEND_MESS_ATTACH_ACK") < 0 ||
        send_string(sc, id_str) < 0 ||
        send_string(sc, filename) < 0) {
        close(sc);
        return -1;
    }

    // Cerrar conexion
    close(sc);
    return 0;
}

// Entrega todos los mensajes pendientes al conectar un usuario
void entregar_pendientes(const char *username) {
    while (1) {
        struct UserNode *usuario;
        struct UserNode *remitente;
        Message *msg;

        char dest_ip[IP_LEN];
        char dest_port[PORT_LEN];
        char sender[USER_NAME_LEN];
        char text[MESSAGE_LEN];
        char sender_ip[IP_LEN];
        char sender_port[PORT_LEN];
        char filename[FILE_NAME_LEN];
        int has_file;

        unsigned int id;
        int sender_connected = 0;

        

        // Proteger la lista para consultar mensajes pendientes
        pthread_mutex_lock(&mutex_operaciones);

        // Buscar al usuario que se acaba de conectar
        usuario = find_user(username);

        // Si no existe, no esta conectado o no tiene pendientes, terminar
        if (usuario == NULL || usuario->user.status == 0 || usuario->user.pending_msgs == NULL) {
            pthread_mutex_unlock(&mutex_operaciones);
            break;
        }

        // Tomar el primer mensaje pendiente
        msg = usuario->user.pending_msgs;

        // Copiar datos necesarios antes de soltar el mutex
        strncpy(dest_ip, usuario->user.ip, sizeof(dest_ip) - 1);
        dest_ip[sizeof(dest_ip) - 1] = '\0';

        strncpy(dest_port, usuario->user.port, sizeof(dest_port) - 1);
        dest_port[sizeof(dest_port) - 1] = '\0';

        strncpy(sender, msg->sender, sizeof(sender) - 1);
        sender[sizeof(sender) - 1] = '\0';

        strncpy(text, msg->text, sizeof(text) - 1);
        text[sizeof(text) - 1] = '\0';

        id = msg->id;

        strncpy(filename, msg->filename, sizeof(filename) - 1);
        filename[sizeof(filename) - 1] = '\0';

        has_file = msg->has_file;

        // Soltar el mutex antes de hacer conexiones de red
        pthread_mutex_unlock(&mutex_operaciones);

        // Intentar entregar el mensaje al destinatario
        int entrega_ok;

        if (has_file) {
            entrega_ok = entregar_a_cliente_attach(dest_ip, dest_port, sender, id, text, filename);
        } else {
            entrega_ok = entregar_a_cliente(dest_ip, dest_port, sender, id, text);
        }

        if (entrega_ok < 0) {

            // Si falla, el usuario se considera desconectado
            pthread_mutex_lock(&mutex_operaciones);

            usuario = find_user(username);
            if (usuario != NULL) {
                marcar_desconectado(&usuario->user);
            }

            pthread_mutex_unlock(&mutex_operaciones);
            break;
        }

        // Si se entrego, eliminarlo de pendientes
        pthread_mutex_lock(&mutex_operaciones);

        usuario = find_user(username);
        if (usuario != NULL) {
            eliminar_mensaje_pendiente(&usuario->user, sender, id);
        }

        // Buscar al remitente para enviarle el ack si esta conectado
        remitente = find_user(sender);
        if (remitente != NULL && remitente->user.status == 1) {
            strncpy(sender_ip, remitente->user.ip, sizeof(sender_ip) - 1);
            sender_ip[sizeof(sender_ip) - 1] = '\0';

            strncpy(sender_port, remitente->user.port, sizeof(sender_port) - 1);
            sender_port[sizeof(sender_port) - 1] = '\0';

            sender_connected = 1;
        }

        pthread_mutex_unlock(&mutex_operaciones);

        // Mostrar la entrega en la consola del servidor
        printf("s> SEND MESSAGE %u FROM %s TO %s\n", id, sender, username);

        // Enviar confirmacion al remitente si sigue conectado
        if (sender_connected) {
            int ack_ok;

            if (has_file) {
                ack_ok = envio_mensaje_attach_ack(sender_ip, sender_port, id, filename);
            } else {
                ack_ok = envio_mensaje_ack(sender_ip, sender_port, id);
            }

            if (ack_ok < 0) {

                // Si falla el ack, marcar al remitente como desconectado
                pthread_mutex_lock(&mutex_operaciones);

                remitente = find_user(sender);
                if (remitente != NULL) {
                    marcar_desconectado(&remitente->user);
                }

                pthread_mutex_unlock(&mutex_operaciones);
            }
        }
    }
}

// Atiende una conexion de cliente
void *tratar_cliente(void *arg) {
    int sc;
    char client_ip[IP_LEN];
    char op[MAX_STRING_LEN];
    char username[MAX_STRING_LEN];
    unsigned char res;

    struct thread_args *args = (struct thread_args *)arg;

    // Recuperar el socket de la conexion aceptada
    sc = args->socket;

    // Copiar la ip del cliente que hizo la peticion
    strncpy(client_ip, args->ip, sizeof(client_ip) - 1);
    client_ip[sizeof(client_ip) - 1] = '\0';

    // Liberar argumentos porque ya se han copiado
    free(arg);

    // Recibir la operacion
    if (recv_string(sc, op, MAX_STRING_LEN) < 0) {
        close(sc);
        pthread_exit(NULL);
    }

    if (strcmp(op, "REGISTER") == 0) {

        // Recibir nombre de usuario
        if (recv_string(sc, username, MAX_STRING_LEN) < 0) {
            close(sc);
            pthread_exit(NULL);
        }

        // Proteger la lista de usuarios
        pthread_mutex_lock(&mutex_operaciones);

        // Comprobar si el usuario ya existe
        if (find_user(username) == NULL) {

            // Crear nuevo nodo de usuario
            struct UserNode *newNode = malloc(sizeof(struct UserNode));

            if (newNode == NULL) {
                res = 2;
                printf("s> REGISTER %s FAIL\n", username);
            } else {

                // Inicializar todos los campos del usuario
                memset(newNode, 0, sizeof(*newNode));

                strncpy(newNode->user.name, username, USER_NAME_LEN - 1);
                newNode->user.status = 0;
                newNode->user.last_id = 0;
                newNode->user.pending_msgs = NULL;

                // Insertar al principio de la lista
                newNode->next = user_list;
                user_list = newNode;

                res = 0;
                printf("s> REGISTER %s OK\n", username);
            }
        } else {

            // El nombre ya esta registrado
            res = 1;
            printf("s> REGISTER %s FAIL\n", username);
        }

        pthread_mutex_unlock(&mutex_operaciones);

        // Avisar al servidor RPC si se registro el usuario
        if (res == 0) {
            avisar_rpc(username, "REGISTER", "");
        }

        // Enviar codigo de resultado
        send_byte(sc, res);

    } else if (strcmp(op, "UNREGISTER") == 0) {
        struct UserNode *curr;
        struct UserNode *prev;
        int found = 0;

        // Recibir nombre del usuario a borrar
        if (recv_string(sc, username, MAX_STRING_LEN) < 0) {
            close(sc);
            pthread_exit(NULL);
        }

        pthread_mutex_lock(&mutex_operaciones);

        curr = user_list;
        prev = NULL;

        // Buscar el usuario en la lista
        while (curr != NULL) {
            if (strcmp(curr->user.name, username) == 0) {
                found = 1;

                // Sacar el nodo de la lista
                if (prev == NULL) {
                    user_list = curr->next;
                } else {
                    prev->next = curr->next;
                }

                // Borrar mensajes pendientes del usuario
                liberar_mensajes_pendientes(curr->user.pending_msgs);

                // Liberar el usuario
                free(curr);

                break;
            }

            prev = curr;
            curr = curr->next;
        }

        // Devolver resultado segun si se encontro
        if (found) {
            res = 0;
            printf("s> UNREGISTER %s OK\n", username);
        } else {
            res = 1;
            printf("s> UNREGISTER %s FAIL\n", username);
        }

        pthread_mutex_unlock(&mutex_operaciones);

        // Avisar al servidor RPC si se borro el usuario
        if (res == 0) {
            avisar_rpc(username, "UNREGISTER", "");
        }

        send_byte(sc, res);

    } else if (strcmp(op, "CONNECT") == 0) {
        char port[PORT_LEN];
        int ok_connect = 0;

        // Recibir nombre de usuario
        if (recv_string(sc, username, MAX_STRING_LEN) < 0) {
            close(sc);
            pthread_exit(NULL);
        }

        // Recibir puerto de escucha del cliente
        if (recv_string(sc, port, PORT_LEN) < 0) {
            close(sc);
            pthread_exit(NULL);
        }

        pthread_mutex_lock(&mutex_operaciones);

        // Buscar usuario registrado
        struct UserNode *usuario = find_user(username);

        if (usuario == NULL) {

            // Usuario no registrado
            res = 1;
            printf("s> CONNECT %s FAIL\n", username);
        } else if (usuario->user.status == 1) {

            // Usuario ya conectado
            res = 2;
            printf("s> CONNECT %s FAIL\n", username);
        } else {

            // Guardar ip y puerto para poder enviarle mensajes
            usuario->user.status = 1;

            strncpy(usuario->user.ip, client_ip, USER_IP_LEN - 1);
            usuario->user.ip[USER_IP_LEN - 1] = '\0';

            strncpy(usuario->user.port, port, USER_PORT_LEN - 1);
            usuario->user.port[USER_PORT_LEN - 1] = '\0';

            res = 0;
            ok_connect = 1;
            printf("s> CONNECT %s OK\n", username);
        }

        pthread_mutex_unlock(&mutex_operaciones);

        // Avisar al servidor RPC si se conecto el usuario
        if (res == 0) {
            avisar_rpc(username, "CONNECT", "");
        }

        // Contestar al cliente antes de enviar pendientes
        send_byte(sc, res);

        // Si conecto bien, entregar mensajes pendientes
        if (ok_connect) {
            entregar_pendientes(username);
        }

    } else if (strcmp(op, "DISCONNECT") == 0) {

        // Recibir usuario a desconectar
        if (recv_string(sc, username, MAX_STRING_LEN) < 0) {
            close(sc);
            pthread_exit(NULL);
        }

        pthread_mutex_lock(&mutex_operaciones);

        // Buscar usuario
        struct UserNode *usuario = find_user(username);

        if (usuario == NULL) {

            // Usuario no existe
            res = 1;
            printf("s> DISCONNECT %s FAIL\n", username);
        } else if (usuario->user.status == 0) {

            // Usuario existe pero no esta conectado
            res = 2;
            printf("s> DISCONNECT %s FAIL\n", username);
        } else if (strcmp(usuario->user.ip, client_ip) != 0) {

            // La desconexion debe venir desde la misma ip
            res = 3;
            printf("s> DISCONNECT %s FAIL\n", username);
        } else {

            // Desconectar usuario
            marcar_desconectado(&usuario->user);
            res = 0;
            printf("s> DISCONNECT %s OK\n", username);
        }

        pthread_mutex_unlock(&mutex_operaciones);

        // Avisar al servidor RPC si se desconecto el usuario
        if (res == 0) {
            avisar_rpc(username, "DISCONNECT", "");
        }


        send_byte(sc, res);

    } else if (strcmp(op, "SEND") == 0) {
        char dest[MAX_STRING_LEN];
        char msg[MAX_STRING_LEN];

        char dest_ip[IP_LEN];
        char dest_port[PORT_LEN];
        char sender_ip[IP_LEN];
        char sender_port[PORT_LEN];

        unsigned int mid = 0;
        int dest_connected = 0;
        int sender_connected = 0;

        // Recibir usuario remitente
        if (recv_string(sc, username, MAX_STRING_LEN) < 0) {
            close(sc);
            pthread_exit(NULL);
        }

        // Recibir usuario destinatario
        if (recv_string(sc, dest, MAX_STRING_LEN) < 0) {
            close(sc);
            pthread_exit(NULL);
        }

        // Recibir texto del mensaje
        if (recv_string(sc, msg, MAX_STRING_LEN) < 0) {
            close(sc);
            pthread_exit(NULL);
        }

        pthread_mutex_lock(&mutex_operaciones);

        // Buscar remitente y destinatario
        struct UserNode *usuario_remitente = find_user(username);
        struct UserNode *usuario_destinatario = find_user(dest);

        if (usuario_remitente == NULL || usuario_destinatario == NULL) {

            // Si uno de los usuarios no existe
            res = 1;
        } else {

            // Calcular nuevo id de mensaje del remitente
            usuario_remitente->user.last_id++;

            // Si hubo overflow, volver a 1
            if (usuario_remitente->user.last_id == 0) {
                usuario_remitente->user.last_id = 1;
            }

            mid = usuario_remitente->user.last_id;

            // Guardar siempre el mensaje como pendiente primero
            if (anyadir_mensajes_pendientes(&usuario_destinatario->user, username, mid, msg, NULL)< 0) {
                res = 2;
            } else {
                res = 0;

                // Copiar datos del destinatario si esta conectado
                if (usuario_destinatario->user.status == 1) {
                    strncpy(dest_ip, usuario_destinatario->user.ip, sizeof(dest_ip) - 1);
                    dest_ip[sizeof(dest_ip) - 1] = '\0';

                    strncpy(dest_port, usuario_destinatario->user.port, sizeof(dest_port) - 1);
                    dest_port[sizeof(dest_port) - 1] = '\0';

                    dest_connected = 1;
                }

                // Copiar datos del remitente para enviar ack si esta conectado
                if (usuario_remitente->user.status == 1) {
                    strncpy(sender_ip, usuario_remitente->user.ip, sizeof(sender_ip) - 1);
                    sender_ip[sizeof(sender_ip) - 1] = '\0';

                    strncpy(sender_port, usuario_remitente->user.port, sizeof(sender_port) - 1);
                    sender_port[sizeof(sender_port) - 1] = '\0';

                    sender_connected = 1;
                }
            }
        }

        pthread_mutex_unlock(&mutex_operaciones);

        // Enviar codigo de resultado al cliente remitente
        send_byte(sc, res);

        if (res == 0) {
            char mid_char[ID_LEN];

            // Enviar id como cadena
            snprintf(mid_char, sizeof(mid_char), "%u", mid);
            send_string(sc, mid_char);

            // Avisar al servidor RPC
            avisar_rpc(username, "SEND", "");

            // Si el destinatario esta conectado, intentar entregar ahora
            if (dest_connected) {
                if (entregar_a_cliente(dest_ip, dest_port, username, mid, msg) < 0) {

                    // Si falla, se mantiene pendiente y se marca desconectado
                    pthread_mutex_lock(&mutex_operaciones);

                    usuario_destinatario = find_user(dest);
                    if (usuario_destinatario != NULL) {
                        marcar_desconectado(&usuario_destinatario->user);
                    }

                    pthread_mutex_unlock(&mutex_operaciones);

                    printf("s> MESSAGE %u FROM %s TO %s STORED\n", mid, username, dest);
                } else {

                    // Si se entrego, eliminar de pendientes
                    pthread_mutex_lock(&mutex_operaciones);

                    usuario_destinatario = find_user(dest);
                    if (usuario_destinatario != NULL) {
                        eliminar_mensaje_pendiente(&usuario_destinatario->user, username, mid);
                    }

                    pthread_mutex_unlock(&mutex_operaciones);

                    printf("s> SEND MESSAGE %u FROM %s TO %s\n", mid, username, dest);

                    // Enviar ack al remitente si esta conectado
                    if (sender_connected) {
                        if (envio_mensaje_ack(sender_ip, sender_port, mid) < 0) {

                            // Si falla el ack, marcar remitente desconectado
                            pthread_mutex_lock(&mutex_operaciones);

                            usuario_remitente = find_user(username);
                            if (usuario_remitente != NULL) {
                                marcar_desconectado(&usuario_remitente->user);
                            }

                            pthread_mutex_unlock(&mutex_operaciones);
                        }
                    }
                }
            } else {

                // Si no esta conectado, queda almacenado
                printf("s> MESSAGE %u FROM %s TO %s STORED\n", mid, username, dest);
            }
        } else {

            // Error en el envio del mensaje
            printf("s> SEND MESSAGE FROM %s TO %s FAIL\n", username, dest);
        }
    
    } else if (strcmp(op, "SENDATTACH") == 0) {

        char dest[MAX_STRING_LEN];
        char msg[MAX_STRING_LEN];
        char filename[FILE_NAME_LEN];

        char dest_ip[IP_LEN];
        char dest_port[PORT_LEN];
        char sender_ip[IP_LEN];
        char sender_port[PORT_LEN];

        unsigned int mid = 0;
        int dest_connected = 0;
        int sender_connected = 0;

        // Recibir usuario remitente
        if (recv_string(sc, username, MAX_STRING_LEN) < 0) {
            close(sc);
            pthread_exit(NULL);
        }

        // Recibir usuario destinatario
        if (recv_string(sc, dest, MAX_STRING_LEN) < 0) {
            close(sc);
            pthread_exit(NULL);
        }

        // Recibir texto del mensaje
        if (recv_string(sc, msg, MAX_STRING_LEN) < 0) {
            close(sc);
            pthread_exit(NULL);
        }

        // Recibir nombre del fichero adjunto
        if (recv_string(sc, filename, FILE_NAME_LEN) < 0) {
            close(sc);
            pthread_exit(NULL);
        }

        pthread_mutex_lock(&mutex_operaciones);

        // Buscar remitente y destinatario
        struct UserNode *usuario_remitente = find_user(username);
        struct UserNode *usuario_destinatario = find_user(dest);

        if (usuario_remitente == NULL || usuario_destinatario == NULL) {

            // Si uno de los usuarios no existe
            res = 1;
        } else {

            // Calcular nuevo id de mensaje del remitente
            usuario_remitente->user.last_id++;

            // Si hubo overflow, volver a 1
            if (usuario_remitente->user.last_id == 0) {
                usuario_remitente->user.last_id = 1;
            }

            mid = usuario_remitente->user.last_id;

            // Guardar siempre el mensaje con fichero como pendiente primero
            if (anyadir_mensajes_pendientes(&usuario_destinatario->user, username, mid, msg, filename) < 0) {
                res = 2;
            } else {
                res = 0;

                // Copiar datos del destinatario si esta conectado
                if (usuario_destinatario->user.status == 1) {
                    strncpy(dest_ip, usuario_destinatario->user.ip, sizeof(dest_ip) - 1);
                    dest_ip[sizeof(dest_ip) - 1] = '\0';

                    strncpy(dest_port, usuario_destinatario->user.port, sizeof(dest_port) - 1);
                    dest_port[sizeof(dest_port) - 1] = '\0';

                    dest_connected = 1;
                }

                // Copiar datos del remitente para enviar ack si esta conectado
                if (usuario_remitente->user.status == 1) {
                    strncpy(sender_ip, usuario_remitente->user.ip, sizeof(sender_ip) - 1);
                    sender_ip[sizeof(sender_ip) - 1] = '\0';

                    strncpy(sender_port, usuario_remitente->user.port, sizeof(sender_port) - 1);
                    sender_port[sizeof(sender_port) - 1] = '\0';

                    sender_connected = 1;
                }
            }
        }

        pthread_mutex_unlock(&mutex_operaciones);

        // Enviar codigo de resultado al cliente remitente
        send_byte(sc, res);

        if (res == 0) {
            char mid_char[ID_LEN];

            // Enviar id como cadena
            snprintf(mid_char, sizeof(mid_char), "%u", mid);
            send_string(sc, mid_char);

            // Avisar al servidor RPC
            avisar_rpc(username, "SENDATTACH", filename);

            // Si el destinatario esta conectado, intentar entregar ahora
            if (dest_connected) {
                if (entregar_a_cliente_attach(dest_ip, dest_port, username, mid, msg, filename) < 0) {

                    // Si falla, se mantiene pendiente y se marca desconectado
                    pthread_mutex_lock(&mutex_operaciones);

                    usuario_destinatario = find_user(dest);
                    if (usuario_destinatario != NULL) {
                        marcar_desconectado(&usuario_destinatario->user);
                    }

                    pthread_mutex_unlock(&mutex_operaciones);

                    printf("s> MESSAGE %u FROM %s TO %s STORED\n", mid, username, dest);
                } else {

                    // Si se entrego, eliminar de pendientes
                    pthread_mutex_lock(&mutex_operaciones);

                    usuario_destinatario = find_user(dest);
                    if (usuario_destinatario != NULL) {
                        eliminar_mensaje_pendiente(&usuario_destinatario->user, username, mid);
                    }

                    pthread_mutex_unlock(&mutex_operaciones);

                    printf("s> SEND MESSAGE %u FROM %s TO %s\n", mid, username, dest);

                    // Enviar ack con fichero al remitente si esta conectado
                    if (sender_connected) {
                        if (envio_mensaje_attach_ack(sender_ip, sender_port, mid, filename) < 0) {

                            // Si falla el ack, marcar remitente desconectado
                            pthread_mutex_lock(&mutex_operaciones);

                            usuario_remitente = find_user(username);
                            if (usuario_remitente != NULL) {
                                marcar_desconectado(&usuario_remitente->user);
                            }

                            pthread_mutex_unlock(&mutex_operaciones);
                        }
                    }
                }
            } else {

                // Si no esta conectado, queda almacenado
                printf("s> MESSAGE %u FROM %s TO %s STORED\n", mid, username, dest);
            }
        } else {

            // Error en el envio del mensaje con fichero
            printf("s> SEND MESSAGE FROM %s TO %s FAIL\n", username, dest);
        }

    } else if (strcmp(op, "USERS") == 0) {

        // Recibir usuario que pide la lista
        if (recv_string(sc, username, MAX_STRING_LEN) < 0) {
            close(sc);
            pthread_exit(NULL);
        }

        pthread_mutex_lock(&mutex_operaciones);

        // Buscar usuario solicitante
        struct UserNode *usuario = find_user(username);

        if (usuario == NULL) {

            // Si no existe se devuelve error tipo 2
            res = 2;
            send_byte(sc, res);
            printf("s> CONNECTEDUSERS FAIL\n");
        } else if (usuario->user.status == 0) {

            // Si existe pero no esta conectado se devuelve error tipo 1
            res = 1;
            send_byte(sc, res);
            printf("s> CONNECTEDUSERS FAIL\n");
        } else {
            int count = 0;
            char count_char[ID_LEN];
            struct UserNode *curr = user_list;

            // Operacion correcta
            res = 0;
            send_byte(sc, res);

            // Contar usuarios conectados
            while (curr != NULL) {
                if (curr->user.status == 1) {
                    count++;
                }

                curr = curr->next;
            }

            // Enviar numero de usuarios conectados como cadena
            snprintf(count_char, sizeof(count_char), "%d", count);
            send_string(sc, count_char);

            curr = user_list;

            char user_info[USER_NAME_LEN + USER_IP_LEN + USER_PORT_LEN + 10];

            // Enviar un nombre, ip y puerto por cada usuario conectado
            while (curr != NULL) {
                if (curr->user.status == 1) {

                    // Formato usuario :: IP :: puerto
                    snprintf(user_info, sizeof(user_info), "%s :: %s :: %s",
                            curr->user.name, curr->user.ip, curr->user.port);

                    send_string(sc, user_info);
                }

                curr = curr->next;
            }

            printf("s> CONNECTEDUSERS OK\n");
        }

        pthread_mutex_unlock(&mutex_operaciones);

        // Avisar al servidor RPC si se envio la lista de usuarios conectados
        if (res == 0) {
            avisar_rpc(username, "USERS", "");
        }


    } else {

        // Operacion no reconocida
        res = 2;
        send_byte(sc, res);
    }

    // Cerrar conexion de esta operacion
    close(sc);
    pthread_exit(NULL);
}

int main(int argc, char *argv[]) {
    struct sockaddr_in server_addr;
    struct sockaddr_in client_addr;
    socklen_t size;
    int val;
    int puerto;
    pthread_t thid;
    pthread_attr_t t_attr;

    // Registrar manejador para Ctrl+C
    signal(SIGINT, manejador_sigint);

    // Comprobar argumentos de ejecucion
    if (argc != 3 || strcmp(argv[1], "-p") != 0) {
        fprintf(stderr, "Uso: %s -p puerto\n", argv[0]);
        return -1;
    }

    // Obtener puerto
    puerto = atoi(argv[2]);

    // Comprobar rango del puerto
    if (puerto <= 0 || puerto > 65535) {
        fprintf(stderr, "Error: puerto invalido\n");
        return -1;
    }

    // Crear socket TCP del servidor
    sd_servidor = socket(AF_INET, SOCK_STREAM, 0);
    if (sd_servidor < 0) {
        printf("Error en socket\n");
        return -1;
    }

    // Permitir reutilizar el puerto al reiniciar
    val = 1;
    setsockopt(sd_servidor, SOL_SOCKET, SO_REUSEADDR, (char *)&val, sizeof(int));

    // Preparar direccion del servidor
    memset(&server_addr, 0, sizeof(server_addr));
    server_addr.sin_family = AF_INET;
    server_addr.sin_addr.s_addr = INADDR_ANY;
    server_addr.sin_port = htons(puerto);

    // Asociar socket al puerto
    if (bind(sd_servidor, (const struct sockaddr *)&server_addr, sizeof(server_addr)) < 0) {
        printf("Error en bind\n");
        close(sd_servidor);
        return -1;
    }

    // Poner servidor en modo escucha
    if (listen(sd_servidor, SOMAXCONN) < 0) {
        printf("Error en listen\n");
        close(sd_servidor);
        return -1;
    }

    char hostname[256];
    char local_ip[IP_LEN];
    struct hostent *host_info;

    // Obtener nombre de la maquina
    memset(hostname, 0, sizeof(hostname));
    memset(local_ip, 0, sizeof(local_ip));

    if (gethostname(hostname, sizeof(hostname) - 1) == 0) {

        // Obtener informacion asociada al nombre local
        host_info = gethostbyname(hostname);

        if (host_info != NULL && host_info->h_addr_list[0] != NULL) {
            strncpy(local_ip, inet_ntoa(*(struct in_addr *)host_info->h_addr_list[0]), IP_LEN - 1);
            local_ip[IP_LEN - 1] = '\0';
        } else {
            strncpy(local_ip, "localhost", IP_LEN - 1);
            local_ip[IP_LEN - 1] = '\0';
        }

    } else {
        strncpy(local_ip, "localhost", IP_LEN - 1);
        local_ip[IP_LEN - 1] = '\0';
    }

    printf("s> init server %s:%d\n", local_ip, puerto);

    printf("s>\n");
    fflush(stdout);


    // Inicializar mutex de operaciones
    pthread_mutex_init(&mutex_operaciones, NULL);

    // Crear hilos en modo detached
    pthread_attr_init(&t_attr);
    pthread_attr_setdetachstate(&t_attr, PTHREAD_CREATE_DETACHED);

    while (1) {
        struct thread_args *args = malloc(sizeof(struct thread_args));

        // Reservar estructura para pasar socket e ip al hilo
        if (args == NULL) {
            perror("Error reservando memoria");
            continue;
        }

        size = sizeof(client_addr);

        // Aceptar una nueva conexion
        args->socket = accept(sd_servidor, (struct sockaddr *)&client_addr, &size);
        if (args->socket < 0) {
            perror("Error en accept");
            free(args);
            continue;
        }

        // Guardar ip del cliente que se ha conectado
        strncpy(args->ip, inet_ntoa(client_addr.sin_addr), IP_LEN - 1);
        args->ip[IP_LEN - 1] = '\0';

        // Crear hilo para atender la peticion
        if (pthread_create(&thid, &t_attr, tratar_cliente, (void *)args) != 0) {
            printf("Error en pthread_create\n");
            close(args->socket);
            free(args);
            continue;
        }
    }

    // Codigo normalmente no alcanzado
    close(sd_servidor);
    pthread_attr_destroy(&t_attr);
    pthread_mutex_destroy(&mutex_operaciones);

    return 0;
}