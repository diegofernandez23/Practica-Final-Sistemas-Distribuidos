#!/bin/bash

# Servicios web
sudo apt update
sudo apt install -y python3.11

python3.11 -m pip install --upgrade pip setuptools wheel
python3.11 -m pip install --break-system-packages six "spyne>=2.14" zeep

# RPC

# Instalar librerías necesarias
sudo apt install -y libtirpc-dev libtirpc-common libtirpc3 rpcsvc-proto rpcbind

# Crear carpeta
sudo mkdir -p /run/sendsigs.omit.d/

# Reiniciar rpcbind
sudo /etc/init.d/rpcbind restart