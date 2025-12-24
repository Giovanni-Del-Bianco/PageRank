#include <stdio.h>
#include <stdlib.h>
#include <pthread.h>
#include <signal.h>
#include <unistd.h>
#include <getopt.h>
#include <math.h>
#include <string.h>
#include <errno.h>

// Numero di mutex da usare per i nodi (aggiornamento parallelo)
#define NUM_NODE_MUTEXES 10

// Dimensione massima buffer circolare per la lettura del file
#define BUFFER_SIZE 1000

// -----------------------------------------------------------------------------
// Struttura per la lista di nodi entranti (in[i]): è una linked list
// Dove "value" è l'indice del nodo sorgente che punta a 'i'.
// -----------------------------------------------------------------------------
typedef struct inmap_node {
    int value;                // Nodo sorgente
    struct inmap_node *next;  // Puntatore al prossimo elemento
} inmap_node;

// -----------------------------------------------------------------------------
// Struttura per il grafo
// Contiene:
// - N (numero di nodi)
// - out: array di dimensione N, out[i] = numero di archi uscenti da i
// - in:  array di dimensione N, in[i] è la lista dei nodi che puntano a i
// -----------------------------------------------------------------------------
typedef struct {
    int N;             // Numero di nodi
    int *out;          // out[i] = numero di archi uscenti
    inmap_node **in;   // in[i] = lista dei nodi che puntano a i
} grafo;

// -----------------------------------------------------------------------------
// Struttura per rappresentare un arco tail->head
// -----------------------------------------------------------------------------
typedef struct {
    int tail;
    int head;
} arco;

// -----------------------------------------------------------------------------
// Struttura per memorizzare (index, rank) per stampare top-k
// -----------------------------------------------------------------------------
typedef struct {
    int index;
    double rank;
} node_rank;

// -----------------------------------------------------------------------------
// Struttura di contesto (app_context) che racchiude TUTTE le info, evitando
// le variabili globali. Sarà passato ai vari thread come "void* arg".
// -----------------------------------------------------------------------------
typedef struct app_context {
    // ---- Parametri di input
    FILE *input_file;       // File di input in formato Matrix Market
    int num_threads;        // Numero di thread ausiliari
    int k_global;           // Quanti nodi stampare in top_k
    double d_global;        // Damping factor
    double eps_global;      // Tolleranza per la convergenza
    int maxiter_global;     // Numero massimo di iterazioni

    // ---- Struttura del grafo
    grafo *g;               // Il grafo
    int num_arcs;           // Numero di archi validi nel grafo
    int dead_ends;          // Numero di nodi "dead-end" (out[i] == 0)

    // ---- Buffer circolare per la lettura del file in parallelo
    arco buffer[BUFFER_SIZE];
    int buffer_count;       // Quanti archi sono attualmente nel buffer
    int buffer_in;          // Indice dove inserire un nuovo arco nel buffer
    int buffer_out;         // Indice dove estrarre l'arco successivo dal buffer
    int buffer_done;        // 1 se il thread di lettura ha finito di inserire archi

    // ---- PageRank
    double *ranks;          // ranks correnti (dimensione N)
    double *ranks_next;     // ranks futuri   (dimensione N)
    int pagerank_started;   // 1 se i thread di PageRank sono partiti
    int iteration_count;    // Contatore di iterazioni
    int converged;          // 1 se è avvenuta la convergenza

    // ---- Thread ausiliari per il PageRank
    pthread_t *worker_threads;

    // ---- Coda di lavoro (lista di nodi [0..N-1]) per assegnare compiti dinamici
    int *work_queue;
    int  work_queue_size;
    int  work_queue_index;

    // ---- Variabili per il calcolo della convergenza
    double total_dangling_sum; // Somma dei rank dei dead-end a ogni iterazione
    double total_error;        // Errore totale (somma delle differenze)

    // ---- Thread per la gestione dei segnali
    pthread_t signal_thread;
    int signal_received;

    // ---- Mutex e condition variables

    // 10 mutex per aggiornare i nodi in parallelo: node_mutexes[i % 10]
    pthread_mutex_t node_mutexes[NUM_NODE_MUTEXES];

    // Proteggono buffer, coda di lavoro e variabili di convergenza
    pthread_mutex_t buffer_mutex;       
    pthread_mutex_t work_queue_mutex;   
    pthread_mutex_t convergence_mutex;  
    pthread_mutex_t signal_mutex;       
    pthread_mutex_t mutex_out;          

    // Condition vars per buffer e convergenza
    pthread_cond_t buffer_not_empty;
    pthread_cond_t buffer_not_full;
    pthread_cond_t convergence_cond;
    pthread_cond_t signal_cond;

    // Barriere per le varie fasi del PageRank:
    // 1) barrier_dangling_sum
    // 2) barrier_ranks_next
    // 3) barrier_error
    // 4) barrier_converged
    pthread_barrier_t barrier_dangling_sum;
    pthread_barrier_t barrier_ranks_next;
    pthread_barrier_t barrier_error;
    pthread_barrier_t barrier_converged;

} app_context;

// -----------------------------------------------------------------------------
// Dichiarazioni delle funzioni
// -----------------------------------------------------------------------------
void termina(const char *msg);
void *signal_handler_thread(void *arg);
void *read_graph(void *arg);
void *process_buffer(void *arg);

double *pagerank(grafo *g, double d, double eps, int maxiter, int num_threads,
                 int *numiter, app_context *ctx);

void *worker_thread(void *arg);

int get_next_node(app_context *ctx);

void print_top_k_nodes(int k, double *ranks, app_context *ctx);
int compare_ranks(const void *a, const void *b);

// -----------------------------------------------------------------------------
// Funzione di terminazione errori: stampa su stderr e exit.
// -----------------------------------------------------------------------------
void termina(const char *msg) {
    fprintf(stderr, "%s\n", msg);
    exit(EXIT_FAILURE);
}

// -----------------------------------------------------------------------------
// Thread per gestire SIGUSR1: usa sigwait() e, se PageRank non è iniziato,
// stampa un messaggio; altrimenti calcola nodo max rank.
// -----------------------------------------------------------------------------
void *signal_handler_thread(void *arg) {
    app_context *ctx = (app_context *)arg;

    sigset_t set;
    sigemptyset(&set);
    sigaddset(&set, SIGUSR1);

    while (1) {
        int sig;
        if (sigwait(&set, &sig) != 0) {
            termina("Errore in sigwait");
        }

        if (sig == SIGUSR1) {
            // Proteggiamo iteration_count con un mutex
            pthread_mutex_lock(&ctx->convergence_mutex);
            int current_iter = ctx->iteration_count;
            pthread_mutex_unlock(&ctx->convergence_mutex);

            if (!ctx->pagerank_started) {
                // PageRank non è ancora iniziato
                fprintf(stderr,
                    "Segnale SIGUSR1 ricevuto: PageRank non è ancora iniziato.\n");
            } else {
                // Se PageRank è in corso, troviamo il nodo col rank più alto
                double max_rank = 0.0;
                int max_index = 0;
                for (int i = 0; i < ctx->g->N; i++) {
                    if (ctx->ranks[i] > max_rank) {
                        max_rank = ctx->ranks[i];
                        max_index = i;
                    }
                }
                fprintf(stderr,
                    "Iterazione: %d, Nodo max rank: %d, Valore: %.6f\n",
                    current_iter, max_index, max_rank);
            }
        }
    }
    return NULL;
}

// -----------------------------------------------------------------------------
// read_graph: legge righe (i, j) dal file e le mette nel buffer. Scarta archi
//             self-loop. Usa getline(), non fgets().
// -----------------------------------------------------------------------------
void *read_graph(void *arg) {
    app_context *ctx = (app_context *)arg;
    FILE *f = ctx->input_file;  // file di input già aperto dal main

    char *line = NULL;
    size_t len = 0;
    ssize_t read_chars;

    int i, j;

    // NON rileggiamo "r c n", perché già fatto nel main.
    // Ignoriamo linee che iniziano con '%'
    while ((read_chars = getline(&line, &len, f)) != -1) {
        if (line[0] == '%') {
            // Riga di commento, ignoriamo
            continue; 
        }
        // Proviamo a leggere i, j
        if (sscanf(line, "%d %d", &i, &j) != 2) {
            // Riga mal formattata, ignoriamo
            continue; 
        }
        // Se i == j è self-loop, lo scartiamo
        if (i != j) {
            // Mettiamo l'arco nel buffer circolare
            pthread_mutex_lock(&ctx->buffer_mutex);
            while (ctx->buffer_count == BUFFER_SIZE) {
                pthread_cond_wait(&ctx->buffer_not_full, &ctx->buffer_mutex);
            }
            // Salvato in base 0
            ctx->buffer[ctx->buffer_in].tail = i - 1;
            ctx->buffer[ctx->buffer_in].head = j - 1;
            // Avanziamo l'indice in modo circolare
            ctx->buffer_in = (ctx->buffer_in + 1) % BUFFER_SIZE;
            ctx->buffer_count++;
            // Notifichiamo che il buffer non è vuoto
            pthread_cond_signal(&ctx->buffer_not_empty);
            pthread_mutex_unlock(&ctx->buffer_mutex);
        }
    }
    free(line);

    return NULL;
}

// -----------------------------------------------------------------------------
// process_buffer: consuma archi dal buffer e li inserisce nel grafo
// -----------------------------------------------------------------------------
void *process_buffer(void *arg) {
    app_context *ctx = (app_context *)arg;

    while (1) {
        // Preleviamo un arco dal buffer
        pthread_mutex_lock(&ctx->buffer_mutex);
        // Se il buffer è vuoto ma la lettura non è finita, attendiamo
        while (ctx->buffer_count == 0 && !ctx->buffer_done) {
            pthread_cond_wait(&ctx->buffer_not_empty, &ctx->buffer_mutex);
        }
        // Se il buffer è vuoto E la lettura è conclusa, usciamo
        if (ctx->buffer_count == 0 && ctx->buffer_done) {
            pthread_mutex_unlock(&ctx->buffer_mutex);
            break;
        }
        arco a = ctx->buffer[ctx->buffer_out];
        ctx->buffer_out = (ctx->buffer_out + 1) % BUFFER_SIZE;
        ctx->buffer_count--;
        pthread_cond_signal(&ctx->buffer_not_full);
        pthread_mutex_unlock(&ctx->buffer_mutex);

        // Verifichiamo che i nodi siano validi
        if (a.tail < 0 || a.tail >= ctx->g->N || 
            a.head < 0 || a.head >= ctx->g->N) {
            continue; // Arco fuori range
        }

        // Aggiungiamo "tail" alla lista in[head], se non duplicato
        int head_mutex_id = a.head % NUM_NODE_MUTEXES;
        pthread_mutex_lock(&ctx->node_mutexes[head_mutex_id]);

        inmap_node *curr = ctx->g->in[a.head];
        int duplicate = 0;
        while (curr) {
            if (curr->value == a.tail) {
                // Già presente: scartiamo
                duplicate = 1;
                break;
            }
            curr = curr->next;
        }
        if (!duplicate) {
            // Inseriamo il nuovo nodo in testa alla lista
            inmap_node *new_node = (inmap_node *)malloc(sizeof(inmap_node));
            new_node->value = a.tail;
            new_node->next = ctx->g->in[a.head];
            ctx->g->in[a.head] = new_node;
        }
        pthread_mutex_unlock(&ctx->node_mutexes[head_mutex_id]);

        // Se non è duplicato, incrementiamo out[tail]
        if (!duplicate) {
            int tail_mutex_id = a.tail % NUM_NODE_MUTEXES;
            pthread_mutex_lock(&ctx->node_mutexes[tail_mutex_id]);
            ctx->g->out[a.tail]++;
            // Aggiorniamo il conteggio archi validi
            __sync_fetch_and_add(&ctx->num_arcs, 1);
            pthread_mutex_unlock(&ctx->node_mutexes[tail_mutex_id]);
        }
    }
    return NULL;
}

// -----------------------------------------------------------------------------
// get_next_node: ottiene in modo thread-safe un indice di nodo dalla coda
// di lavoro (usato per il calcolo dinamico del PageRank).
// -----------------------------------------------------------------------------
int get_next_node(app_context *ctx) {
    int idx = -1;
    pthread_mutex_lock(&ctx->work_queue_mutex);
    if (ctx->work_queue_index < ctx->work_queue_size) {
        idx = ctx->work_queue[ctx->work_queue_index];
        ctx->work_queue_index++;
    }
    pthread_mutex_unlock(&ctx->work_queue_mutex);
    return idx;
}

// -----------------------------------------------------------------------------
// worker_thread: esegue il calcolo del PageRank "vero" con barriere e damping.
// Questa funzione viene chiamata in parallelo da num_threads worker.
// -----------------------------------------------------------------------------
void *worker_thread(void *arg) {
    app_context *ctx = (app_context *)arg;

    int N = ctx->g->N;
    double one_over_N = 1.0 / N;

    while (1) {
        // Un solo thread (quello con "worker_threads[0]") azzera total_dangling_sum e total_error
        if (pthread_self() == ctx->worker_threads[0]) {
            pthread_mutex_lock(&ctx->convergence_mutex);
            ctx->total_dangling_sum = 0.0; 
            ctx->total_error        = 0.0;
            pthread_mutex_unlock(&ctx->convergence_mutex);
        }

        // barrier_converged: usata qui per sincronizzare la fase di reset
        pthread_barrier_wait(&ctx->barrier_converged);

        // 1) Calcolo della somma dei rank dei nodi dead-end
        double local_dangling = 0.0;
        while (1) {
            int i = get_next_node(ctx);
            if (i == -1) break; // Non ci sono più nodi da processare
            if (ctx->g->out[i] == 0) {
                local_dangling += ctx->ranks[i];
            }
        }

        // Aggiungiamo la somma locale al contesto globale
        pthread_mutex_lock(&ctx->convergence_mutex);
        ctx->total_dangling_sum += local_dangling;
        pthread_mutex_unlock(&ctx->convergence_mutex);

        // barrier_dangling_sum: aspettiamo tutti i thread prima di procedere
        pthread_barrier_wait(&ctx->barrier_dangling_sum);

        // Reset coda di lavoro per la fase successiva
        pthread_mutex_lock(&ctx->work_queue_mutex);
        ctx->work_queue_index = 0;
        pthread_mutex_unlock(&ctx->work_queue_mutex);

        // 2) Calcolo ranks_next
        while (1) {
            int i = get_next_node(ctx);
            if (i == -1) break;

            // Rank base: (1 - d)/N
            double rank_val = (1.0 - ctx->d_global)*one_over_N;
            // Aggiunta del contributo dai dead-end
            rank_val += ctx->d_global * ctx->total_dangling_sum * one_over_N;

            // Contributo dai nodi entranti
            inmap_node *c = ctx->g->in[i];
            while (c) {
                int in_node = c->value;
                rank_val += ctx->d_global * ctx->ranks[in_node] / ctx->g->out[in_node];
                c = c->next;
            }
            ctx->ranks_next[i] = rank_val;
        }
        pthread_barrier_wait(&ctx->barrier_ranks_next);

        // Reset coda di lavoro per il calcolo dell'errore
        pthread_mutex_lock(&ctx->work_queue_mutex);
        ctx->work_queue_index = 0;
        pthread_mutex_unlock(&ctx->work_queue_mutex);

        // 3) Calcolo dell'errore locale e aggiornamento di ranks
        double local_error = 0.0;
        while (1) {
            int i = get_next_node(ctx);
            if (i == -1) break;
            local_error += fabs(ctx->ranks_next[i] - ctx->ranks[i]);
            ctx->ranks[i] = ctx->ranks_next[i];
        }

        // Aggiorniamo total_error
        pthread_mutex_lock(&ctx->convergence_mutex);
        ctx->total_error += local_error;
        pthread_mutex_unlock(&ctx->convergence_mutex);

        pthread_barrier_wait(&ctx->barrier_error);

        // Thread 0 verifica la convergenza
        if (pthread_self() == ctx->worker_threads[0]) {
            pthread_mutex_lock(&ctx->convergence_mutex);
            ctx->iteration_count++;
            // Se l'errore è sotto eps, convergiamo
            if (ctx->total_error < ctx->eps_global) {
                ctx->converged = 1;
                pthread_cond_signal(&ctx->convergence_cond);
            } else if (ctx->iteration_count >= ctx->maxiter_global) {
                // Raggiunto limite di iterazioni
                pthread_cond_signal(&ctx->convergence_cond);
            }
            pthread_mutex_unlock(&ctx->convergence_mutex);
        }

        pthread_barrier_wait(&ctx->barrier_converged);

        // Controlliamo se dobbiamo fermarci
        pthread_mutex_lock(&ctx->convergence_mutex);
        int done = (ctx->converged || ctx->iteration_count >= ctx->maxiter_global);
        pthread_mutex_unlock(&ctx->convergence_mutex);

        if (done) {
            break;
        }

        // Reset coda di lavoro per prossima iterazione
        pthread_mutex_lock(&ctx->work_queue_mutex);
        ctx->work_queue_index = 0;
        pthread_mutex_unlock(&ctx->work_queue_mutex);
    }

    return NULL;
}

// -----------------------------------------------------------------------------
// pagerank: crea i thread worker e attende la convergenza
// -----------------------------------------------------------------------------
double *pagerank(grafo *g, double d, double eps, int maxiter, 
                 int num_threads, int *numiter, app_context *ctx)
{
    int N = g->N;
    // Allochiamo i due vettori ranks e ranks_next (ognuno di dimensione N)
    ctx->ranks = (double *)malloc(N*sizeof(double));
    ctx->ranks_next = (double *)malloc(N*sizeof(double));
    if (!ctx->ranks || !ctx->ranks_next) {
        termina("Impossibile allocare ranks");
    }

    // Inizializziamo ranks in modo uniforme
    for (int i = 0; i < N; i++) {
        ctx->ranks[i] = 1.0 / N;
    }

    // Creiamo la coda di lavoro con i nodi [0..N-1]
    ctx->work_queue_size   = N;
    ctx->work_queue_index  = 0;
    ctx->work_queue = (int *)malloc(N*sizeof(int));
    if (!ctx->work_queue) {
        termina("Errore alloc work_queue");
    }
    for (int i = 0; i < N; i++) {
        ctx->work_queue[i] = i;
    }

    // Variabili di contesto per l'iterazione
    ctx->pagerank_started   = 1;
    ctx->iteration_count    = 0;
    ctx->converged          = 0;
    ctx->total_dangling_sum = 0.0;
    ctx->total_error        = 0.0;

    // Creiamo i thread worker
    ctx->worker_threads = (pthread_t *)malloc(num_threads*sizeof(pthread_t));
    if (!ctx->worker_threads) {
        termina("Errore alloc worker_threads");
    }

    // Avviamo i worker_thread
    for (int i = 0; i < num_threads; i++) {
        if (pthread_create(&ctx->worker_threads[i], NULL, worker_thread, ctx) != 0) {
            termina("Errore creazione thread worker");
        }
    }

    // Attendiamo la convergenza o il maxiter
    pthread_mutex_lock(&ctx->convergence_mutex);
    while (!ctx->converged && ctx->iteration_count < ctx->maxiter_global) {
        pthread_cond_wait(&ctx->convergence_cond, &ctx->convergence_mutex);
    }
    pthread_mutex_unlock(&ctx->convergence_mutex);

    // Facciamo la join di tutti i worker
    for (int i = 0; i < num_threads; i++) {
        pthread_join(ctx->worker_threads[i], NULL);
    }

    // Liberiamo la work_queue
    free(ctx->work_queue);

    // Restituiamo l'array di rank finali
    *numiter = ctx->iteration_count;
    return ctx->ranks;
}

// -----------------------------------------------------------------------------
// print_top_k_nodes: stampa i top K nodi in ordine decrescente di rank
// -----------------------------------------------------------------------------
void print_top_k_nodes(int k, double *ranks, app_context *ctx) {
    int N = ctx->g->N;
    node_rank *nodes = (node_rank *)malloc(N*sizeof(node_rank));
    if (!nodes) {
        termina("Errore alloc node_rank");
    }
    // Riempiamo un array [ (i, rank[i]) ... ]
    for (int i = 0; i < N; i++) {
        nodes[i].index = i;
        nodes[i].rank  = ranks[i];
    }
    // Ordiniamo in ordine decrescente
    qsort(nodes, N, sizeof(node_rank), compare_ranks);

    // Stampiamo i primi k
    for (int i = 0; i < k && i < N; i++) {
        printf("%d %.6f\n", nodes[i].index, nodes[i].rank);
    }
    free(nodes);
}

// -----------------------------------------------------------------------------
// compare_ranks: per ordinare in ordine decrescente
// -----------------------------------------------------------------------------
int compare_ranks(const void *a, const void *b) {
    const node_rank *A = (const node_rank *)a;
    const node_rank *B = (const node_rank *)b;
    if (B->rank > A->rank) return 1;
    else if (B->rank < A->rank) return -1;
    else return 0;
}

// -----------------------------------------------------------------------------
// MAIN
// -----------------------------------------------------------------------------
int main(int argc, char **argv) {
    // Creiamo la struct di contesto e la azzeriamo
    app_context ctx;
    memset(&ctx, 0, sizeof(app_context));

    // Parametri di default
    ctx.num_threads    = 3;
    ctx.k_global       = 3; 
    ctx.maxiter_global = 100;
    ctx.eps_global     = 1.0e-7;
    ctx.d_global       = 0.9;

    // Parsing delle opzioni con getopt()
    int opt;
    while ((opt = getopt(argc, argv, "k:m:d:e:t:")) != -1) {
        switch (opt) {
            case 'k': ctx.k_global       = atoi(optarg);     break;
            case 'm': ctx.maxiter_global = atoi(optarg);     break;
            case 'd': ctx.d_global       = atof(optarg);     break;
            case 'e': ctx.eps_global     = atof(optarg);     break;
            case 't': ctx.num_threads    = atoi(optarg);     break;
            default:
                termina("Uso: pagerank [-k K] [-m M] [-d D] [-e E] [-t T] infile");
        }
    }
    // Controllo che il file di input sia specificato
    if (optind >= argc) {
        termina("File di input mancante");
    }
    char *infile = argv[optind];

    // Apriamo il file
    FILE *f = fopen(infile, "r");
    if (!f) {
        perror("Errore apertura file");
        exit(EXIT_FAILURE);
    }

    // Leggiamo r, c, n (Matrix Market) saltando eventuali righe di commento iniziali
    int r, c, n;
    {
        char *line = NULL;
        size_t len = 0;
        ssize_t read_chars;
        // Saltiamo le righe con '%'
        do {
            read_chars = getline(&line, &len, f);
            if (read_chars == -1) {
                termina("Errore lettura dimensioni grafo");
            }
        } while (line[0] == '%');

        if (sscanf(line, "%d %d %d", &r, &c, &n) != 3) {
            termina("Formato non valido per dimensioni matrix market");
        }
        if (r != c) {
            termina("Matrice non quadrata, r != c");
        }
        free(line);
    }

    // Allochiamo il grafo
    grafo *G = (grafo *)malloc(sizeof(grafo));
    if (!G) {
        termina("Errore malloc grafo");
    }
    G->N = r;
    // out[] e in[] di dimensione N
    G->out = (int *)calloc(r, sizeof(int));
    G->in  = (inmap_node **)calloc(r, sizeof(inmap_node *));
    if (!G->out || !G->in) {
        termina("Errore calloc out/in del grafo");
    }

    // Riempiamo il contesto
    ctx.g = G;
    ctx.input_file = f;

    // Vari inizializzazioni
    ctx.buffer_count = 0;
    ctx.buffer_in    = 0;
    ctx.buffer_out   = 0;
    ctx.buffer_done  = 0;

    ctx.pagerank_started = 0;
    ctx.iteration_count  = 0;
    ctx.converged        = 0;
    ctx.dead_ends        = 0;
    ctx.num_arcs         = 0;
    ctx.total_dangling_sum = 0.0;
    ctx.total_error        = 0.0;

    // Se num_threads > N, lo riduciamo
    if (ctx.num_threads <= 0) {
        ctx.num_threads = 3;
    }
    if (ctx.num_threads > G->N) {
        ctx.num_threads = G->N;
    }

    // Inizializziamo i mutex e cond
    pthread_mutex_init(&ctx.buffer_mutex, NULL);
    pthread_mutex_init(&ctx.work_queue_mutex, NULL);
    pthread_mutex_init(&ctx.convergence_mutex, NULL);
    pthread_mutex_init(&ctx.signal_mutex, NULL);
    pthread_mutex_init(&ctx.mutex_out, NULL);

    pthread_cond_init(&ctx.buffer_not_empty, NULL);
    pthread_cond_init(&ctx.buffer_not_full, NULL);
    pthread_cond_init(&ctx.convergence_cond, NULL);
    pthread_cond_init(&ctx.signal_cond, NULL);

    // Inizializziamo le barriere (ognuna con "ctx.num_threads" partecipanti)
    pthread_barrier_init(&ctx.barrier_dangling_sum, NULL, ctx.num_threads);
    pthread_barrier_init(&ctx.barrier_ranks_next, NULL, ctx.num_threads);
    pthread_barrier_init(&ctx.barrier_error, NULL, ctx.num_threads);
    pthread_barrier_init(&ctx.barrier_converged, NULL, ctx.num_threads);

    // Creiamo i 10 mutex per l'aggiornamento parallelo del grafo
    for (int i = 0; i < NUM_NODE_MUTEXES; i++) {
        pthread_mutex_init(&ctx.node_mutexes[i], NULL);
    }

    // Creiamo il thread segnali
    if (pthread_create(&ctx.signal_thread, NULL, signal_handler_thread, &ctx) != 0) {
        termina("Errore creazione thread segnali");
    }
    // Blocchiamo SIGUSR1 nel main e negli altri thread
    sigset_t set;
    sigemptyset(&set);
    sigaddset(&set, SIGUSR1);
    pthread_sigmask(SIG_BLOCK, &set, NULL);

    // Creiamo un thread che legge il file e T thread consumatori
    pthread_t reader_tid;
    if (pthread_create(&reader_tid, NULL, read_graph, &ctx) != 0) {
        termina("Errore creazione thread read_graph");
    }

    pthread_t *buffer_threads = (pthread_t *)malloc(ctx.num_threads*sizeof(pthread_t));
    if (!buffer_threads) {
        termina("Errore alloc buffer_threads");
    }
    for (int i = 0; i < ctx.num_threads; i++) {
        if (pthread_create(&buffer_threads[i], NULL, process_buffer, &ctx) != 0) {
            termina("Errore creazione thread process_buffer");
        }
    }

    // Attendiamo la fine del thread di lettura
    if (pthread_join(reader_tid, NULL) != 0) {
        termina("Errore join thread lettura");
    }
    // Ora la lettura è finita
    pthread_mutex_lock(&ctx.buffer_mutex);
    ctx.buffer_done = 1;
    pthread_cond_broadcast(&ctx.buffer_not_empty);
    pthread_mutex_unlock(&ctx.buffer_mutex);

    // Join dei thread consumatori
    for (int i = 0; i < ctx.num_threads; i++) {
        if (pthread_join(buffer_threads[i], NULL) != 0) {
            termina("Errore join thread consumatore");
        }
    }
    free(buffer_threads);

    // A questo punto il grafo è completo. Chiudiamo il file
    fclose(f);

    // Calcoliamo il numero di nodi dead-end (out[i] == 0)
    for (int i = 0; i < G->N; i++) {
        if (G->out[i] == 0) {
            ctx.dead_ends++;
        }
    }

    // Stampiamo info sul grafo
    printf("Numero di nodi: %d\n", G->N);
    printf("Numero di nodi dead-end: %d\n", ctx.dead_ends);
    printf("Numero di archi validi: %d\n", ctx.num_arcs);

    // Eseguiamo il calcolo del PageRank
    int numiter;
    double *final_ranks = pagerank(G, ctx.d_global, ctx.eps_global,
                                   ctx.maxiter_global, ctx.num_threads,
                                   &numiter, &ctx);

    // Stampiamo l'esito
    if (numiter == ctx.maxiter_global) {
        printf("Non convergente dopo %d iterazioni\n", ctx.maxiter_global);
    } else {
        printf("Convergenza raggiunta dopo %d iterazioni\n", numiter);
    }
    double rank_sum = 0.0;
    for (int i = 0; i < G->N; i++) {
        rank_sum += final_ranks[i];
    }
    printf("Somma dei rank: %.4f (dovrebbe essere 1)\n", rank_sum);

    // Stampa i top k nodi
    printf("Primi %d nodi:\n", ctx.k_global);
    print_top_k_nodes(ctx.k_global, final_ranks, &ctx);

    // Pulizia finale
    free(ctx.ranks_next);

    // Libera la struttura del grafo
    for (int i = 0; i < G->N; i++) {
        inmap_node *c = G->in[i];
        while (c) {
            inmap_node *tmp = c;
            c = c->next;
            free(tmp);
        }
    }
    free(G->in);
    free(G->out);
    free(G);

    // Distruggiamo i 10 mutex e tutti i synchronization primitives
    for (int i = 0; i < NUM_NODE_MUTEXES; i++) {
        pthread_mutex_destroy(&ctx.node_mutexes[i]);
    }

    pthread_mutex_destroy(&ctx.buffer_mutex);
    pthread_mutex_destroy(&ctx.work_queue_mutex);
    pthread_mutex_destroy(&ctx.convergence_mutex);
    pthread_mutex_destroy(&ctx.signal_mutex);
    pthread_mutex_destroy(&ctx.mutex_out);

    pthread_cond_destroy(&ctx.buffer_not_empty);
    pthread_cond_destroy(&ctx.buffer_not_full);
    pthread_cond_destroy(&ctx.convergence_cond);
    pthread_cond_destroy(&ctx.signal_cond);

    pthread_barrier_destroy(&ctx.barrier_dangling_sum);
    pthread_barrier_destroy(&ctx.barrier_ranks_next);
    pthread_barrier_destroy(&ctx.barrier_error);
    pthread_barrier_destroy(&ctx.barrier_converged);

    // Chiudiamo il thread segnali
    pthread_cancel(ctx.signal_thread);
    pthread_join(ctx.signal_thread, NULL);

    free(ctx.worker_threads);
    free(ctx.ranks);

    return 0;
}

