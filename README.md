## Autores

- 100522219 - Fernández González, Diego
- 100522293 - Peña Moñino, Blanca

## Estructura del proyecto

```text
.
├── client.py             # Cliente de la aplicación
├── servidor-sock.c       # Servidor principal basado en sockets
├── log_op.x              # Definición RPC
├── log_op_server.c       # Implementación del servidor RPC
├── ws-normalizer.py      # Servicio web SOAP de normalización
├── srv_users.c/.h        # Gestión de usuarios
├── lines.c/.h            # Utilidades auxiliares
├── Makefile              # Compilación y limpieza del proyecto
├── instalar.sh           # Instalación de dependencias en local
└── autores.txt           # Datos de los autores
```



## Instalación de dependencias (para local)

```bash
./instalar.sh
```

## Compilación

```bash
make
```

Este comando genera automáticamente los ficheros RPC necesarios con `rpcgen` y
compila los ejecutables:

- `server`: servidor principal de la aplicación.
- `log_op_server`: servidor RPC encargado del registro de operaciones.

## Ejecución

Para ejecutar el sistema completo hacen falta cuatro terminales

### 1. Servicio web SOAP

```bash
make ws
```

El servicio web queda disponible en:

```text
http://0.0.0.0:42424/?wsdl
```

### 2. Servidor RPC

```bash
./log_op_server
```

### 3. Servidor principal

```bash
export LOG_RPC_IP=<ip_rpc> && ./server -p <puerto>
```

### 4. Cliente

```bash
python3.11 client.py -s <ip_servidor> -p <puerto>
```

## Limpieza

```bash
make clean
```
