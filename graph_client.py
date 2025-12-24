#!/usr/bin/env python3
import socket
import threading
import logging
import sys

# Configurazione del logging
logging.basicConfig(filename='client.log', level=logging.DEBUG,
                    format='%(asctime)s %(levelname)s %(message)s')

# Impostazioni del server a cui connettersi
HOST = '127.0.0.1'
PORT = 56115  # Porta su cui il server è in ascolto

# Funzione per gestire la connessione con il server per ogni file di input
def handle_file(filename):
    try:
        # Lettura del file .mtx e parsing dei dati del grafo
        n = 0  # Numero di nodi
        edges = []  # Lista degli archi

        # Apertura del file e lettura dei dati
        with open(filename, 'r') as f:
            for line in f:
                line = line.strip()
                # Ignora le linee che iniziano con '%' o vuote
                if line.startswith('%') or line == '':
                    continue
                if n == 0:
                    # Prima linea non commento con r, c, n
                    parts = line.split()
                    if len(parts) != 3:
                        logging.error(f"Formato della linea dimensioni non corretto nel file {filename}")
                        return
                    nrows, ncols, nedges = map(int, parts)
                    n = nrows  # Supponiamo che nrows == ncols == n
                else:
                    # Linee con gli archi
                    parts = line.split()
                    if len(parts) != 2:
                        continue  # Ignora linee malformate
                    i, j = map(int, parts)
                    edges.append((i, j))

        # Numero effettivo di archi raccolti
        a = len(edges)
        if a == 0:
            logging.error(f"Nessun arco valido trovato nel file {filename}")
            return

        # Creazione della connessione al server
        with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as client_socket:
            client_socket.connect((HOST, PORT))
            logging.info(f"Connesso al server {HOST}:{PORT} per il file {filename}")

            # Invia n (numero di nodi) e a (numero di archi)
            client_socket.sendall(n.to_bytes(4, byteorder='big'))
            client_socket.sendall(a.to_bytes(4, byteorder='big'))

            # Invia gli archi al server in blocchi di massimo 10 archi
            batch_size = 10
            total_edges = len(edges)
            index = 0
            while index < total_edges:
                batch = edges[index:index+batch_size]
                batch_data = b''
                for edge in batch:
                    source, destination = edge
                    # Converte gli interi in bytes (4 byte per intero, big-endian)
                    batch_data += source.to_bytes(4, byteorder='big')
                    batch_data += destination.to_bytes(4, byteorder='big')
                client_socket.sendall(batch_data)
                index += batch_size
            # Chiusura della scrittura per segnalare al server che non ci sono più dati
            client_socket.shutdown(socket.SHUT_WR)

            # Ricezione della risposta dal server
            response = b''
            while True:
                chunk = client_socket.recv(4096)
                if not chunk:
                    break
                response += chunk
                logging.debug(f"{filename}: Ricevuto chunk di dimensione {len(chunk)} bytes")

            logging.debug(f"{filename}: Ricevuta risposta totale di dimensione {len(response)} bytes")

            # Elaborazione della risposta
            if len(response) >= 4:
                # Estrae l'exit code (4 byte iniziali)
                exit_code = int.from_bytes(response[:4], 'big')
                # Estrae il messaggio (resto dei dati)
                message = response[4:].decode()
                # Stampa l'output come richiesto, aggiungendo il nome del file all'inizio di ogni riga
                print(f"{filename} Exit code: {exit_code}")
                for line in message.strip().split('\n'):
                    print(f"{filename} {line}")
                print(f"{filename} Bye")
            else:
                print(f"{filename} Risposta dal server non valida")

    except Exception as e:
        logging.error(f"Errore durante la gestione del file {filename}: {e}")

# Funzione principale per il client
def main():
    if len(sys.argv) < 2:
        logging.error("Uso: python3 graph_client.py <file1.mtx> <file2.mtx> ...")
        return

    # Lista dei nomi dei file passati come argomenti
    filenames = sys.argv[1:]
    threads = []

    # Creazione di un thread per ogni file di input
    for filename in filenames:
        thread = threading.Thread(target=handle_file, args=(filename,))
        thread.start()
        threads.append(thread)

    # Attesa che tutti i thread terminino
    for thread in threads:
        thread.join()

if __name__ == "__main__":
    try:
        main()
    except KeyboardInterrupt:
        logging.error("Client interrotto dall'utente.")

