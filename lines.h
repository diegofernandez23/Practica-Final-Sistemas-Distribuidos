#ifndef LINES_H
#define LINES_H

// Envia una cadena terminada en \0
int send_string(int sd, const char *str);

// Recibe una cadena terminada en \0
int recv_string(int sd, char *buffer, int max_len);

// Envia un unico byte. Se usa para los codigos de resultado
int send_byte(int sd, unsigned char value);

// Recibe un unico byte del socket. Se usa para los codigos de resultado
int recv_byte(int sd, unsigned char *value);

#endif