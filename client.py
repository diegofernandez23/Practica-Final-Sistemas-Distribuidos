from enum import Enum
import argparse
import socket
import threading
import sys
import zeep
import os
import requests

class client:

    class RC(Enum):
        OK = 0
        ERROR = 1
        USER_ERROR = 2

    # Datos del servidor
    _server = None
    _port = -1
    _soap = None

    # Datos locales del cliente conectado
    _listen_sock = None
    _listen_port = -1
    _listen_thread = None
    _connected_user = None

    # Usuarios conectados 
    _connected_users = {}

    # Inicializa el cliente SOAP
    @staticmethod
    def init_web_service():
        try:
            wsdl_url = f"http://{client._server}:42424/?wsdl"

            # para ignorar el proxy de Guernika
            session = requests.Session()
            session.trust_env = False

            transport = zeep.Transport(session=session)
            client._soap = zeep.Client(wsdl=wsdl_url, transport=transport)

            return True

        except Exception:
            print("c> WEB SERVICE FAIL")
            return False


    # Normaliza un mensaje usando el servicio web
    @staticmethod
    def normalize_message(message):
        try:
            # Si el servicio no esta inicializado
            if client._soap is None:
                if not client.init_web_service():
                    return message

            # Llamar al servicio SOAP
            normalized = client._soap.service.normalize(message)

            return normalized

        except Exception:
            return message


    # Envia una cadena terminada en '\0'
    @staticmethod
    def _send_string(sock, s):
        sock.sendall(s.encode("utf-8") + b'\0')

    # Recibe una cadena hasta encontrar '\0'
    @staticmethod
    def _recv_string(sock):
        data = bytearray()

        while True:
            b = sock.recv(1)

            if not b:
                return None

            if b == b'\0':
                return data.decode("utf-8")

            data.extend(b)

    # Recibe un byte de resultado
    @staticmethod
    def _recv_byte(sock):
        b = sock.recv(1)

        if not b:
            return None

        return b[0]

    # Cierra el socket de escucha local
    @staticmethod
    def _close_listener():
        client._connected_user = None

        if client._listen_sock:
            try:
                client._listen_sock.close()
            except Exception:
                pass

        client._listen_sock = None
        client._listen_port = -1
        client._listen_thread = None

    # Hilo que acepta conexiones del servidor
    @staticmethod
    def _listener_worker():
        while True:
            try:
                conn, addr = client._listen_sock.accept()

                # Crear un hilo por cada mensaje recibido
                threading.Thread(
                    target=client._handle_async_connection,
                    args=(conn,),
                    daemon=True
                ).start()

            except Exception:
                break

    # Gestiona mensajes recibidos del servidor
    @staticmethod
    def _handle_async_connection(conn):
        try:
            # Recibir operacion enviada por el servidor
            op = client._recv_string(conn)

            if op == "SEND_MESSAGE":

                # Recibir remitente
                sender = client._recv_string(conn)

                # Recibir id del mensaje
                msg_id = client._recv_string(conn)

                # Recibir contenido
                content = client._recv_string(conn)

                # Mostrar mensaje siguiendo el formato del protocolo
                print(f"\ns> MESSAGE {msg_id} FROM {sender}")
                print(content)
                print("END")
                print("c> ", end="", flush=True)

            elif op == "SEND_MESS_ACK":

                # Recibir id confirmado
                msg_id = client._recv_string(conn)

                print(f"\nc> SEND MESSAGE {msg_id} OK")
                print("c> ", end="", flush=True)
            
            elif op == "SEND_MESSAGE_ATTACH":

                # Recibir remitente
                sender = client._recv_string(conn)

                # Recibir id del mensaje
                msg_id = client._recv_string(conn)

                # Recibir contenido
                content = client._recv_string(conn)

                # Recibir nombre del fichero adjunto
                filename = client._recv_string(conn)

                # Mostrar mensaje con fichero
                print(f"\nc> MESSAGE {msg_id} FROM {sender}")
                print(content)
                print("END")
                print(f"FILE {filename}")
                print("c> ", end="", flush=True)

            elif op == "SEND_MESS_ATTACH_ACK":

                # Recibir id confirmado
                msg_id = client._recv_string(conn)

                # Recibir fichero confirmado
                filename = client._recv_string(conn)

                print(f"\nc> SENDATTACH MESSAGE {msg_id} {filename} OK")
                print("c> ", end="", flush=True)

            elif op == "GET_FILE":

                # Recibir usuario que pide el fichero
                requester = client._recv_string(conn)

                # Recibir nombre del fichero solicitado
                filename = client._recv_string(conn)

                try:
                    # Abrir fichero en binario
                    f = open(filename, "rb")

                    # Leer y enviar el fichero por bloques
                    while True:
                        data = f.read(4096)

                        if not data:
                            break

                        conn.sendall(data)

                    f.close()

                except Exception:
                    pass

        except Exception:
            pass

        finally:
            conn.close()

    # Registra un usuario
    @staticmethod
    def register(user):
        try:
            # Crear socket TCP
            sock = socket.socket(socket.AF_INET, socket.SOCK_STREAM)

            # Conectar con el servidor
            sock.connect((client._server, client._port))

            # Enviar operacion
            client._send_string(sock, "REGISTER")

            # Enviar nombre de usuario
            client._send_string(sock, user)

            # Recibir resultado
            res = client._recv_byte(sock)

            sock.close()

            if res == 0:
                print("c> REGISTER OK")
                return client.RC.OK

            elif res == 1:
                print("c> USERNAME IN USE")
                return client.RC.USER_ERROR

            else:
                print("c> REGISTER FAIL")
                return client.RC.ERROR

        except Exception:
            print("c> REGISTER FAIL")
            return client.RC.ERROR

    # Elimina un usuario registrado
    @staticmethod
    def unregister(user):
        try:
            sock = socket.socket(socket.AF_INET, socket.SOCK_STREAM)

            sock.connect((client._server, client._port))

            client._send_string(sock, "UNREGISTER")
            client._send_string(sock, user)

            res = client._recv_byte(sock)

            sock.close()

            if res == 0:
                print("c> UNREGISTER OK")

                if user == client._connected_user:
                    client._close_listener()

                return client.RC.OK

            elif res == 1:
                print("c> USER DOES NOT EXIST")
                return client.RC.USER_ERROR

            else:
                print("c> UNREGISTER FAIL")
                return client.RC.ERROR

        except Exception:
            print("c> UNREGISTER FAIL")
            return client.RC.ERROR

    # Conecta un usuario al servidor
    @staticmethod
    def connect(user):
        if client._connected_user is not None:
            print("c> CONNECT FAIL")
            return client.RC.ERROR

        try:
            # Crear socket de escucha local
            client._listen_sock = socket.socket(socket.AF_INET, socket.SOCK_STREAM)

            # Pedir puerto libre al sistema
            client._listen_sock.bind(("", 0))

            # Poner el socket en escucha
            client._listen_sock.listen(5)

            # Guardar el puerto asignado
            client._listen_port = client._listen_sock.getsockname()[1]

            # Crear hilo de escucha
            client._listen_thread = threading.Thread(
                target=client._listener_worker,
                daemon=True
            )

            client._listen_thread.start()

            # Crear socket cliente-servidor
            sock = socket.socket(socket.AF_INET, socket.SOCK_STREAM)

            sock.connect((client._server, client._port))

            # Enviar operacion CONNECT
            client._send_string(sock, "CONNECT")

            # Enviar usuario
            client._send_string(sock, user)

            # Enviar puerto de escucha
            client._send_string(sock, str(client._listen_port))

            # Recibir resultado
            res = client._recv_byte(sock)

            sock.close()

            if res == 0:
                client._connected_user = user

                print("c> CONNECT OK")
                return client.RC.OK

            elif res == 1:
                print("c> CONNECT FAIL, USER DOES NOT EXIST")

                client._close_listener()
                return client.RC.USER_ERROR

            elif res == 2:
                print("c> USER ALREADY CONNECTED")

                client._close_listener()
                return client.RC.USER_ERROR

            else:
                print("c> CONNECT FAIL")

                client._close_listener()
                return client.RC.ERROR

        except Exception:
            print("c> CONNECT FAIL")

            client._close_listener()
            return client.RC.ERROR

    # Pide la lista de usuarios conectados
    @staticmethod
    def users():
        if client._connected_user is None:
            print("c> CONNECTED USERS FAIL, USER IS NOT CONNECTED")
            return client.RC.ERROR

        try:
            sock = socket.socket(socket.AF_INET, socket.SOCK_STREAM)

            sock.connect((client._server, client._port))

            # Enviar operacion USERS
            client._send_string(sock, "USERS")

            # Enviar usuario conectado
            client._send_string(sock, client._connected_user)

            # Recibir resultado
            res = client._recv_byte(sock)

            if res == 0:

                # Recibir numero de usuarios conectados
                count_str = client._recv_string(sock)

                count = int(count_str)

                print(f"c> CONNECTED USERS ({count} users connected) OK")

                # Vaciar tabla antes de guardar la informacion nueva
                client._connected_users = {}

                # Recibir cada usuario conectado con ip y puerto
                for _ in range(count):
                    u = client._recv_string(sock)
                    print(u)

                    parts = u.split(" :: ")

                    if len(parts) == 3:
                        name = parts[0]
                        ip = parts[1]
                        port = parts[2]

                        client._connected_users[name] = (ip, int(port))

                sock.close()
                return client.RC.OK

            elif res == 1:
                sock.close()

                print("c> CONNECTED USERS FAIL, USER IS NOT CONNECTED")
                return client.RC.USER_ERROR

            else:
                sock.close()

                print("c> CONNECTED USERS FAIL")
                return client.RC.ERROR

        except Exception:
            print("c> CONNECTED USERS FAIL")
            return client.RC.ERROR

    # Desconecta un usuario
    @staticmethod
    def disconnect(user):
        try:
            sock = socket.socket(socket.AF_INET, socket.SOCK_STREAM)

            sock.connect((client._server, client._port))

            # Enviar operacion DISCONNECT
            client._send_string(sock, "DISCONNECT")

            # Enviar usuario
            client._send_string(sock, user)

            # Recibir resultado
            res = client._recv_byte(sock)

            sock.close()

            if res is None:
                print("c> DISCONNECT FAIL")

                if user == client._connected_user:
                    client._close_listener()

                return client.RC.ERROR

            elif res == 0:
                print("c> DISCONNECT OK")

                # Cerrar listener local si era el usuario conectado
                if user == client._connected_user:
                    client._close_listener()

                return client.RC.OK

            elif res == 1:
                print("c> DISCONNECT FAIL, USER DOES NOT EXIST")

                if user == client._connected_user:
                    client._close_listener()

                return client.RC.USER_ERROR

            elif res == 2:
                print("c> DISCONNECT FAIL, USER NOT CONNECTED")

                if user == client._connected_user:
                    client._close_listener()

                return client.RC.USER_ERROR

            else:
                print("c> DISCONNECT FAIL")

                if user == client._connected_user:
                    client._close_listener()

                return client.RC.ERROR

        except Exception:
            print("c> DISCONNECT FAIL")

            if user == client._connected_user:
                client._close_listener()

            return client.RC.ERROR

    # Envia un mensaje a otro usuario
    @staticmethod
    def send(user, message):
        if client._connected_user is None:
            print("c> SEND FAIL")
            return client.RC.ERROR

        try:
            sock = socket.socket(socket.AF_INET, socket.SOCK_STREAM)

            sock.connect((client._server, client._port))

            # Enviar operacion SEND
            client._send_string(sock, "SEND")

            # Enviar remitente
            client._send_string(sock, client._connected_user)

            # Enviar destinatario
            client._send_string(sock, user)

            # Normalizar mensaje usando el servicio web
            message = client.normalize_message(message)

            # Comprobar tamaño máximo (255 + '\0')
            if len(message.encode("utf-8")) > 255:
                print("c> SEND FAIL")
                sock.close()
                return client.RC.ERROR

            # Enviar mensaje
            client._send_string(sock, message)

            # Recibir resultado
            res = client._recv_byte(sock)

            if res == 0:

                # Recibir id asignado al mensaje
                msg_id = client._recv_string(sock)

                print(f"c> SEND OK - MESSAGE {msg_id}")

                sock.close()
                return client.RC.OK

            elif res == 1:
                print("c> SEND FAIL, USER DOES NOT EXIST")

                sock.close()
                return client.RC.ERROR

            else:
                print("c> SEND FAIL")

                sock.close()
                return client.RC.ERROR

        except Exception:
            print("c> SEND FAIL")
            return client.RC.ERROR

    # Envia un mensaje con fichero adjunto
    @staticmethod
    def sendAttach(user, file, message):
        if client._connected_user is None:
            print("c> SENDATTACH FAIL")
            return client.RC.ERROR

        try:
            # Comprobar que el fichero existe
            f = open(file, "rb")
            f.close()

        except Exception:
            print("c> SENDATTACH FAIL")
            return client.RC.ERROR
        
        # El fichero debe tener path absoluto
        if not os.path.isabs(file):
            print("c> SENDATTACH FAIL")
            return client.RC.ERROR

        # Comprobar tamaño máximo del nombre del fichero
        if len(file.encode("utf-8")) > 255:
            print("c> SENDATTACH FAIL")
            return client.RC.ERROR

        try:
            sock = socket.socket(socket.AF_INET, socket.SOCK_STREAM)

            sock.connect((client._server, client._port))

            # Enviar operacion SENDATTACH
            client._send_string(sock, "SENDATTACH")

            # Enviar remitente
            client._send_string(sock, client._connected_user)

            # Enviar destinatario
            client._send_string(sock, user)

            # Normalizar mensaje usando el servicio web
            message = client.normalize_message(message)

            # Comprobar tamaño máximo (255 + '\0')
            if len(message.encode("utf-8")) > 255:
                print("c> SENDATTACH FAIL")
                sock.close()
                return client.RC.ERROR

            # Enviar mensaje
            client._send_string(sock, message)

            # Enviar nombre del fichero
            client._send_string(sock, file)

            # Recibir resultado
            res = client._recv_byte(sock)

            if res == 0:

                # Recibir id asignado
                msg_id = client._recv_string(sock)

                print(f"c> SENDATTACH OK - MESSAGE {msg_id}")

                sock.close()
                return client.RC.OK

            elif res == 1:
                print("c> SENDATTACH FAIL, USER DOES NOT EXIST")

                sock.close()
                return client.RC.ERROR

            else:
                print("c> SENDATTACH FAIL")

                sock.close()
                return client.RC.ERROR

        except Exception:
            print("c> SENDATTACH FAIL")
            return client.RC.ERROR
    
    # Solicita un fichero a otro usuario conectado
    @staticmethod
    def getFile(user, remote_file, local_file):
        try:
            # Si no conocemos la ip y puerto del usuario, refrescar USERS
            if user not in client._connected_users:
                client.users()

            # Si sigue sin aparecer, el usuario no esta conectado
            if user not in client._connected_users:
                print("c> FILE TRANSFER FAILED, user not connected.")
                return client.RC.ERROR

            ip, port = client._connected_users[user]

            # Crear conexion directa con el cliente que tiene el fichero
            sock = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
            sock.connect((ip, port))

            # Pedir fichero al otro cliente
            client._send_string(sock, "GET_FILE")
            client._send_string(sock, client._connected_user)
            client._send_string(sock, remote_file)

            # Guardar contenido recibido en fichero local
            with open(local_file, "wb") as f:
                while True:
                    data = sock.recv(4096)

                    if not data:
                        break

                    f.write(data)

            sock.close()
            return client.RC.OK

        except Exception:
            print("c> FILE TRANSFER FAILED")
            return client.RC.ERROR

    # Interprete de comandos
    @staticmethod
    def shell():
        while True:
            try:
                command = input("c> ")

                line = command.split(" ")

                if len(line) > 0:

                    # Pasar el comando principal a mayusculas
                    line[0] = line[0].upper()

                    if line[0] == "REGISTER":
                        if len(line) == 2:
                            client.register(line[1])
                        else:
                            print("Syntax error. Usage: REGISTER <userName>")

                    elif line[0] == "UNREGISTER":
                        if len(line) == 2:
                            client.unregister(line[1])
                        else:
                            print("Syntax error. Usage: UNREGISTER <userName>")

                    elif line[0] == "CONNECT":
                        if len(line) == 2:
                            client.connect(line[1])
                        else:
                            print("Syntax error. Usage: CONNECT <userName>")

                    elif line[0] == "DISCONNECT":
                        if len(line) == 2:
                            client.disconnect(line[1])
                        else:
                            print("Syntax error. Usage: DISCONNECT <userName>")

                    elif line[0] == "USERS":
                        if len(line) == 1:
                            client.users()
                        else:
                            print("Syntax error. Usage: USERS")

                    elif line[0] == "SEND":
                        if len(line) >= 3:

                            # Permitir mensajes con espacios
                            message = ' '.join(line[2:])

                            client.send(line[1], message)

                        else:
                            print("Syntax error. Usage: SEND <userName> <message>")

                    elif line[0] == "SENDATTACH":
                        if len(line) >= 4:

                            # El ultimo campo es el fichero
                            file = line[-1]

                            # Todo lo que hay entre usuario y fichero es el mensaje
                            message = ' '.join(line[2:-1])

                            client.sendAttach(line[1], file, message)

                        else:
                            print("Syntax error. Usage: SENDATTACH <userName> <message> <fileName>")

                    elif line[0] == "GETFILE":
                        if len(line) == 4:
                            client.getFile(line[1], line[2], line[3])
                        else:
                            print("Syntax error. Usage: GETFILE <userName> <remoteFileName> <localFileName>")

                    elif line[0] == "QUIT":
                        if len(line) == 1:
                            if client._connected_user is not None:
                                client.disconnect(client._connected_user)
                            break
                        else:
                            print("Syntax error. Usage: QUIT")

                    else:
                        print("Error: command " + line[0] + " not valid")

            except Exception as e:
                print("Exception: " + str(e))

    # Muestra uso correcto del programa
    @staticmethod
    def usage():
        print("Usage: python3 client.py -s <server> -p <port>")

    # Procesa argumentos de entrada
    @staticmethod
    def parseArguments(argv):
        parser = argparse.ArgumentParser()

        parser.add_argument('-s', type=str, required=True, help='Server IP')
        parser.add_argument('-p', type=int, required=True, help='Server Port')

        args = parser.parse_args(argv)

        if args.p < 1024 or args.p > 65535:
            parser.error("Error: Port must be in the range 1024 <= port <= 65535")
            return False

        client._server = args.s
        client._port = args.p

        return True

    # Funcion principal
    @staticmethod
    def main(argv):
        if not client.parseArguments(argv):
            client.usage()
            return

        client.shell()

        print("+++ FINISHED +++")

if __name__ == "__main__":
    client.main(sys.argv[1:])