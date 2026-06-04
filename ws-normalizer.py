from spyne import Application, ServiceBase, Unicode, rpc
from spyne.protocol.soap import Soap11
from spyne.server.wsgi import WsgiApplication


class Normalizador(ServiceBase):

    # Recibe un string y devuelve otro string
    @rpc(Unicode, _returns=Unicode)
    def normalize(ctx, text):

        # Elimina espacios repetidos
        normalized = ' '.join(text.split())

        return normalized


application = Application(
    services=[Normalizador],
    tns='http://tests.python-zeep.org/',
    in_protocol=Soap11(validator='lxml'),
    out_protocol=Soap11()
)

application = WsgiApplication(application)


if __name__ == '__main__':
    import logging
    import socket
    import signal
    import sys
    from wsgiref.simple_server import make_server

    logging.basicConfig(level=logging.DEBUG)
    logging.getLogger('spyne.protocol.xml').setLevel(logging.DEBUG)

    logging.info("listening to http://0.0.0.0:42424")
    logging.info("wsdl is at: http://localhost:42424/?wsdl")

    server = make_server('0.0.0.0', 42424, application)
    # permitir reutilizar puerto inmediatamente tras hacer ctrl+c
    server.socket.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    
    def signal_handler(sig, frame):
        logging.info('Cerrando...')
        # Exit directly without calling shutdown() from signal handler
        # to avoid deadlock issues with wsgiref.simple_server
        sys.exit(0)
    
    signal.signal(signal.SIGINT, signal_handler)
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        logging.info('Cerrando...')
        sys.exit(0)