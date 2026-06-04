# Práctica Final - Sistemas Distribuidos (3º curso)

## Descripción

Proyecto desarrollado para la asignatura de **Sistemas Distribuidos** cuyo objetivo es implementar una aplicación distribuida basada en una arquitectura cliente-servidor complementada con servicios RPC y SOAP.

El sistema integra diferentes mecanismos de comunicación distribuidos para gestionar usuarios, procesar operaciones remotas y ofrecer servicios auxiliares de normalización de datos.

## Autores

* Fernández González, Diego
* Peña Moñino, Blanca

## Tecnologías utilizadas

* Lenguaje C
* Python
* Sockets TCP/IP
* RPC (Remote Procedure Call)
* SOAP Web Services
* GCC
* Linux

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

## Instalación

Para instalar las dependencias necesarias en un entorno local:

```bash
./instalar.sh
```

## Compilación

```bash
make
```

Este comando genera automáticamente los ficheros RPC necesarios mediante `rpcgen` y compila los ejecutables principales del proyecto:

* `server`: servidor principal de la aplicación.
* `log_op_server`: servidor RPC encargado del registro de operaciones.

## Ejecución

Para ejecutar el sistema completo son necesarias cuatro terminales.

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

## Arquitectura

La aplicación combina tres mecanismos de comunicación distribuidos:

* **Sockets TCP** para la comunicación entre clientes y servidor principal.
* **RPC** para el registro y gestión de operaciones remotas.
* **SOAP** para el servicio de normalización de datos.

Esta arquitectura permite desacoplar funcionalidades y distribuir responsabilidades entre distintos componentes del sistema.

## Limpieza

Para eliminar los ejecutables y ficheros generados durante la compilación:

```bash
make clean
```

## Resultados

La práctica implementa una aplicación distribuida funcional que integra comunicación mediante sockets, RPC y servicios web SOAP, permitiendo la interacción coordinada entre múltiples componentes distribuidos.
