#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include "lines.h"

/* Envia una cadena completa incluyendo el caracter '\0'
Se usa send en bucle porque puede enviar menos bytes de los pedidos */
int send_string(int sd, const char *str)
{
    size_t total = strlen(str) + 1;
    size_t sent = 0;

    while (sent < total) {

        ssize_t n = send(sd, str + sent, total - sent, 0);

        if (n <= 0) {
            return -1;
        }

        sent += (size_t)n;
    }

    return 0;
}

/* Recibe una cadena byte a byte hasta encontrar '\0'
Si la cadena no cabe en el buffer devuelve error */
int recv_string(int sd, char *buffer, int max_len)
{
    int i = 0;
    char c;

    if (max_len <= 0) {
        return -1;
    }

    while (1) {

        ssize_t n = recv(sd, &c, 1, 0);

        if (n <= 0) {
            return -1;
        }

        if (i >= max_len) {
            return -1;
        }

        buffer[i++] = c;

        if (c == '\0') {
            return 0;
        }
    }
}

// Envia un unico byte por el socket
int send_byte(int sd, unsigned char value)
{
    ssize_t n = send(sd, &value, 1, 0);

    if (n != 1) {
        return -1;
    }

    return 0;
}

// Recibe un unico byte del socket
int recv_byte(int sd, unsigned char *value)
{
    ssize_t n = recv(sd, value, 1, 0);

    if (n != 1) {
        return -1;
    }

    return 0;
}