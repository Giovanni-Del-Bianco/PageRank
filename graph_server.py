#!/usr/bin/env python3
import socket
import tempfile
import subprocess
import logging
import signal
import os
from concurrent.futures import ThreadPoolExecutor

# Imposta la configurazione del logging
logging.basicConfig(filename='server.log', level=logging.INFO,
                    format='%(asctime)s - %(levelname)s - %(message)s')

# Costanti del server
HOST = '127.0.0.1'
PORT = 56115              # Porta su cui il server è in ascolto
MAX_CONNECTIONS = 5       # Numero massimo di connessioni in coda
MAX_WORKERS = 10          # Numero massimo di thread nel pool

running = True            # Variabile globale per controllare lo stato del server
server_socket = None      # Variabile globale per il socket del server

# Funzione per gestire il segnale SIGINT (Ctrl+C)
def signal_handler(sig, frame):
    global running, server_socket
    logging.info("Ricevuto SIGINT, terminazione del server in corso...")
    running = False
    if server_socket:
        server_socket.close()

# Funzione per gestire il segnale SIGUSR1: ora anche SIGUSR1 causa la terminazione sicura
def signal_handler_usr1(sig, frame):
    global running, server_socket
    logging.info("Ricevuto SIGUSR1, terminazione sicura del server in corso...")
    #print("Segnale SIGUSR1 ricevuto, terminazione sicura del server.")
    running = False
    if server_socket:
        server_socket.close()

# Funzione per gestire la connessione con un client
def handle_client(connection, address):
    try:
        logging.info(f'Connessione stabilita con {address}')

        # Funzione interna per ricevere esattamente n byte dal socket
        def recv_all(conn, nbytes):
            buf = b''
            while len(buf) < nbytes:
                data = conn.recv(nbytes - len(buf))
                if not data:
                    return None
                buf += data
            return buf

        # Riceve il numero di nodi (n) e il numero di archi (a)
        data = recv_all(connection, 8)
        if not data:
            logging.error("Errore durante la ricezione del numero di nodi e archi")
            return

        n = int.from_bytes(data[:4], 'big')
        a = int.from_bytes(data[4:], 'big')
        valid_edges = 0      # Contatore degli archi validi
        discarded_edges = 0  # Contatore degli archi scartati

        # Crea un file temporaneo per scrivere il grafo in formato MatrixMarket
        with tempfile.NamedTemporaryFile(delete=False, mode='w') as temp_file:
            temp_file_name = temp_file.name
            logging.info(f'Numero di nodi: {n}, Nome del file temporaneo: {temp_file_name}')
            # Scrive l'intestazione del file MatrixMarket
            temp_file.write('%%MatrixMarket matrix coordinate pattern general\n')
            temp_file.write(f'{n} {n} {a}\n')

            expected_edges = a
            edges_received = 0
            buffer = b''

            while edges_received < expected_edges:
                edges_to_read = min(10, expected_edges - edges_received)
                bytes_to_read = edges_to_read * 8  # 8 byte per arco
                chunk = recv_all(connection, bytes_to_read)
                if not chunk:
                    break  # Connessione chiusa inaspettatamente
                buffer += chunk
                edges_received += edges_to_read

                offset = 0
                while offset + 8 <= len(buffer):
                    edge_data = buffer[offset:offset+8]
                    offset += 8
                    source = int.from_bytes(edge_data[:4], 'big')
                    destination = int.from_bytes(edge_data[4:], 'big')
                    if 1 <= source <= n and 1 <= destination <= n:
                        temp_file.write(f'{source} {destination}\n')
                        valid_edges += 1
                    else:
                        discarded_edges += 1

                buffer = buffer[offset:]
            temp_file.flush()

        # Invoca il programma pagerank sul file temporaneo
        try:
            result = subprocess.run(['./pagerank', temp_file_name], capture_output=True, text=True)
            if result.returncode == 0:
                connection.sendall((0).to_bytes(4, 'big') + result.stdout.encode())
            else:
                connection.sendall(result.returncode.to_bytes(4, 'big') + result.stderr.encode())
            logging.info(f'Numero di archi validi ricevuti: {valid_edges}, Numero di archi scartati: {discarded_edges}, Exit code: {result.returncode}')
        except Exception as e:
            logging.error(f"Errore durante l'esecuzione di pagerank: {e}")
            connection.sendall((1).to_bytes(4, 'big') + f"Errore durante l'esecuzione di pagerank: {e}".encode())
        finally:
            os.unlink(temp_file_name)

    except Exception as e:
        logging.error(f'Errore durante la gestione del client {address}: {e}')
    finally:
        connection.close()
        logging.info(f'Connessione chiusa con {address}')

# Funzione principale per avviare il server
def start_server():
    global running, server_socket
    running = True

    # Installa gli handler per SIGINT e SIGUSR1
    signal.signal(signal.SIGINT, signal_handler)
    signal.signal(signal.SIGUSR1, signal_handler_usr1)

    server_socket = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    server_socket.bind((HOST, PORT))
    server_socket.listen(MAX_CONNECTIONS)
    logging.info(f'Server in ascolto su {HOST}:{PORT}')

    # Avvia il pool di thread per gestire le connessioni in arrivo
    with ThreadPoolExecutor(max_workers=MAX_WORKERS) as executor:
        try:
            while running:
                try:
                    connection, address = server_socket.accept()
                    executor.submit(handle_client, connection, address)
                except OSError:
                    # Se il socket viene chiuso (ad esempio da un segnale), esce dal loop
                    break
        finally:
            print("Bye dal server")
            logging.info("Server terminato.")

if __name__ == "__main__":
    start_server()

