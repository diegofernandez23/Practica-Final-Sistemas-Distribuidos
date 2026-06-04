# Variables del compilador y flags
CC = gcc
CFLAGS = -Wall -g -I. -fPIC -I/usr/include/tirpc
LDLIBS = -lpthread -ltirpc

# Generador RPC
RPCGEN = rpcgen

# Fichero RPC
RPC_SRC = log_op.x

# Ficheros generados por rpcgen
RPC_GEN = log_op.h log_op_clnt.c log_op_svc.c log_op_xdr.c

# Ejecutable servidor RPC
RPC_SERVER = log_op_server

# Nombre del ejecutable final del servidor
TARGET = server

# Archivos objeto del servidor principal
OBJS = servidor-sock.o srv_users.o lines.o

# Regla principal: generar RPC y compilar todo
all: rpcgen_files $(TARGET) $(RPC_SERVER)

# Enlazado del servidor principal
$(TARGET): $(OBJS) log_op_clnt.o log_op_xdr.o
	$(CC) $(CFLAGS) -o $(TARGET) $(OBJS) log_op_clnt.o log_op_xdr.o $(LDLIBS)

# Compilacion de objetos del servidor principal
servidor-sock.o: servidor-sock.c srv_users.h lines.h log_op.h
	$(CC) $(CFLAGS) -c servidor-sock.c

srv_users.o: srv_users.c srv_users.h
	$(CC) $(CFLAGS) -c srv_users.c

lines.o: lines.c lines.h
	$(CC) $(CFLAGS) -c lines.c


# RPC

# Servidor RPC
$(RPC_SERVER): log_op_server.o log_op_svc.o log_op_xdr.o
	$(CC) $(CFLAGS) -o $(RPC_SERVER) log_op_server.o log_op_svc.o log_op_xdr.o $(LDLIBS)

# Generar automaticamente los archivos RPC necesarios
rpcgen_files: $(RPC_GEN)

# Cabecera RPC
log_op.h: $(RPC_SRC)
	$(RPCGEN) -N -M -h -o log_op.h $(RPC_SRC)

# Stub cliente RPC
log_op_clnt.c: $(RPC_SRC)
	$(RPCGEN) -N -M -l -o log_op_clnt.c $(RPC_SRC)

# Stub servidor RPC TCP
log_op_svc.c: $(RPC_SRC)
	$(RPCGEN) -N -M -s tcp -o log_op_svc.c $(RPC_SRC)

# Funciones XDR
log_op_xdr.c: $(RPC_SRC)
	$(RPCGEN) -N -M -c -o log_op_xdr.c $(RPC_SRC)

# Objetos RPC
log_op_server.o: log_op_server.c log_op.h
	$(CC) $(CFLAGS) -c log_op_server.c

log_op_clnt.o: log_op_clnt.c log_op.h
	$(CC) $(CFLAGS) -c log_op_clnt.c

log_op_svc.o: log_op_svc.c log_op.h
	$(CC) $(CFLAGS) -c log_op_svc.c

log_op_xdr.o: log_op_xdr.c log_op.h
	$(CC) $(CFLAGS) -Wno-unused-variable -c log_op_xdr.c

# Antes de compilar RPC, generar automaticamente los archivos
log_op_server.o log_op_clnt.o log_op_svc.o log_op_xdr.o: rpcgen_files


# SERVICIO WEB
ws:
	python3.11 ws-normalizer.py


# LIMPIEZA
clean:
	rm -f $(TARGET) $(RPC_SERVER) *.o
	rm -f log_op.h log_op_clnt.c log_op_svc.c log_op_xdr.c


# Reglas que no representan archivos
.PHONY: all clean rpcgen_files ws