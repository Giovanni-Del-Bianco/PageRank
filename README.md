## **RELAZIONE PROGETTO COMPLETO LABORATORIO II**

### **Giovanni Del Bianco**

### **Numero di matricola: 636115**

### **Relazione del codice PageRank in C**

### **PagerRank.c**

**Introduzione**\
Il programma analizzato implementa un algoritmo di PageRank su un grafo
orientato di grandi dimensioni, sfruttando la parallelizzazione
multithread. Il PageRank, originariamente concepito per valutare
l'importanza delle pagine web in un motore di ricerca, è un algoritmo
iterativo che assegna a ogni nodo un valore di rank proporzionale alla
quantità e alla qualità dei nodi che lo puntano.\
L'implementazione in questione mira a ottimizzare le prestazioni grazie
alla suddivisione del lavoro tra più thread, utilizzando strutture dati
adeguate, meccanismi di sincronizzazione avanzati e un approccio
modulare che separa i compiti di input/output, costruzione della
struttura del grafo, calcolo iterativo e gestione dei segnali esterni.

**Inclusione delle librerie**

Il codice fa uso di librerie standard del C e di librerie POSIX per la
gestione del multithreading e dei segnali. Le principali includono:

-   **stdio.h**: Funzioni di I/O standard (printf, fprintf, fopen, ecc.)
    per la stampa a schermo, la scrittura e la lettura da file.

-   **stdlib.h**: Funzioni per la gestione della memoria dinamica
    (malloc, free) e per la terminazione controllata del programma.

-   **pthread.h**: Strutture dati e primitive per il multithreading
    POSIX (pthread_create, mutex, cond, barrier) che consentono la
    creazione e il coordinamento di thread multipli.

-   **signal.h**: Gestione di segnali asincroni, per reagire a eventi
    esterni come richieste di interruzione o segnalazioni di stato.

-   **math.h**: Funzioni matematiche (fabs, ecc.) necessarie per
    calcolare le metriche di convergenza e gestire i valori di PageRank.

-   **string.h**: Funzioni per la manipolazione di stringhe (strcmp,
    strcpy, strlen), utili per il parsing della linea di comando, la
    gestione del nome di file di input e altre operazioni testuali.

-   **unistd.h** e **getopt.h**: Gestione della linea di comando,
    lettura di opzioni e parametri, funzioni POSIX di base come sleep o
    read.

-   **errno.h**: Macros e variabili per diagnosticare errori di sistema,
    consentendo la gestione robusta delle eccezioni run-time.

Queste librerie forniscono gli strumenti fondamentali per l'intero
flusso di esecuzione: dal parsing degli argomenti di input, alla lettura
del file del grafo, passando per la sincronizzazione dei thread durante
il calcolo iterativo del PageRank, fino alla stampa dell'output finale.

**Costanti e definizioni globali**

Le costanti globali definite all'inizio del programma configurano i
limiti operativi delle strutture dati e ottimizzano l'esecuzione
parallela:

-   **NUM_NODE_MUTEXES**: Definisce il numero di mutex utilizzati per
    proteggere l'aggiornamento parallelo dei nodi del grafo. Ogni mutex
    è associato a un sottoinsieme di nodi, identificati dall\'operazione
    modulo 10, per migliorare le prestazioni riducendo il contention.

-   **BUFFER_SIZE**: Specifica la capacità massima del buffer circolare
    per la lettura e la gestione degli archi del grafo. Questa costante
    regola il flusso di dati tra thread produttori e consumatori,
    prevenendo sovraccarichi o blocchi dovuti a operazioni asincrone non
    bilanciate.

**Strutture dati fondamentali**

-   **Struttura inmap_node**: Questa struttura rappresenta una lista
    collegata per memorizzare i nodi entranti in un nodo specifico del
    grafo. Include:

    -   **value**: Indice del nodo sorgente che punta al nodo corrente.
        Rappresenta il contributo specifico alla topologia del grafo da
        parte di un nodo entrante.

    -   **next**: Puntatore al prossimo elemento della lista. Questo
        approccio consente di costruire dinamicamente la lista degli
        archi entranti durante la lettura del grafo o il suo
        aggiornamento.

Questa struttura consente di risalire le connessioni in ingresso,
cruciali per algoritmi come il PageRank, che si basano sul contributo
dei nodi entranti.

-   **Struttura grafo**: Modella la topologia del grafo e contiene:

    -   **N**: Numero totale di nodi.

    -   **out**: Array in cui out\[i\] rappresenta il numero di archi
        uscenti dal nodo i.

    -   **in**: Array di liste di nodi entranti, in cui in\[i\] è un
        puntatore alla lista dei nodi che puntano a i.

La struttura utilizza una combinazione di array e liste per ottimizzare
l\'accesso e la modifica delle connessioni, garantendo efficienza sia
nella rappresentazione che nelle operazioni di aggiornamento.

-   **Struttura arco**: Rappresenta un arco con:

    -   **tail**: Nodo sorgente.

    -   **head**: Nodo destinazione.

Utilizzata principalmente per la gestione del buffer circolare. Questa
rappresentazione compatta semplifica il passaggio di informazioni tra
thread produttori e consumatori.

-   **Struttura node_rank**: Associa a ogni nodo un indice e il suo
    valore di rank, necessario per ordinare i nodi in base al PageRank.
    Include:

    -   **index**: Identificatore univoco del nodo.

    -   **rank**: Valore calcolato del PageRank per quel nodo,
        utilizzato per la stampa finale o l\'analisi dei risultati.

-   **Struttura app_context**: Incapsula tutte le variabili condivise
    tra i thread, eliminando la necessità di variabili globali. Include:

    -   **Parametri di input**:

        -   **input_file**: Puntatore al file contenente il grafo in
            formato Matrix Market.

        -   **num_threads**: Numero di thread utilizzati per il calcolo
            parallelo.

        -   **k_global**: Numero di nodi da includere nella classifica
            finale dei PageRank più alti.

        -   **d_global**: Damping factor, un parametro chiave del
            PageRank.

        -   **eps_global**: Soglia di tolleranza per determinare la
            convergenza.

        -   **maxiter_global**: Numero massimo di iterazioni consentite.

    -   **Struttura del grafo**:

        -   **g**: Puntatore alla struttura del grafo.

        -   **num_arcs**: Numero totale di archi validi nel grafo.

        -   **dead_ends**: Numero di nodi senza archi uscenti, che
            richiedono una gestione speciale per evitare perdite di
            rank.

    -   **Buffer circolare**:

        -   **buffer**: Array di strutture arco per la gestione
            parallela degli archi.

        -   Variabili come **buffer_count**, **buffer_in**,
            **buffer_out** e **buffer_done** per coordinare l\'accesso e
            lo stato del buffer tra thread produttori e consumatori.

    -   **PageRank**:

        -   **ranks**: Array dei valori correnti di PageRank per ciascun
            nodo.

        -   **ranks_next**: Array dei valori futuri calcolati durante
            l\'iterazione corrente.

        -   Variabili di stato come **pagerank_started**,
            **iteration_count** e **converged** per tracciare
            l\'avanzamento del calcolo.

    -   **Thread ausiliari**:

        -   **worker_threads**: Array di thread per l\'elaborazione
            parallela.

        -   **signal_thread**: Thread dedicato alla gestione dei segnali
            esterni.

    -   **Sincronizzazione**:

        -   Mutex e variabili di condizione per proteggere le strutture
            condivise e coordinare le fasi di lavoro.

        -   Barriere per sincronizzare i thread durante le fasi
            iterative del calcolo.

**Gestione del multithreading**

L'architettura multithread si basa su primitive POSIX, tra cui:

-   **Mutex**: Ogni mutex protegge una risorsa condivisa specifica, ad
    esempio il buffer circolare, le liste di nodi entranti o le
    variabili di convergenza. Ad esempio, **buffer_mutex** impedisce
    accessi simultanei al buffer da parte di produttori e consumatori.

-   **Variabili di condizione**: Consentono ai thread di sincronizzarsi
    in modo efficiente, evitando il busy-waiting. Ad esempio,
    **buffer_not_empty** e **buffer_not_full** regolano l'accesso al
    buffer circolare, sbloccando i thread quando il buffer è in uno
    stato utilizzabile.

-   **Barriere**: Implementano una sincronizzazione a livello di fase,
    garantendo che tutti i thread completino un compito prima di
    procedere al successivo. Le barriere come **barrier_dangling_sum**
    assicurano che i calcoli dei dead-end siano completati prima
    dell\'aggiornamento dei PageRank.

Questa organizzazione consente una parallelizzazione ottimale, riducendo
i conflitti e garantendo coerenza nelle operazioni su dati condivisi.

**Funzione void termina(const char \*msg)**

Questa funzione ha il compito di gestire errori critici durante
l\'esecuzione del programma e di terminare il processo in modo
controllato. Essa:

-   Utilizza **fprintf** per stampare un messaggio descrittivo su
    **stderr**, consentendo all\'utente di identificare la causa
    dell\'errore.

-   Chiama **exit(EXIT_FAILURE**) per terminare immediatamente
    l\'esecuzione con un codice di errore standard, indicando un
    fallimento dell\'applicazione.

-   La funzione è pensata per essere utilizzata in situazioni
    irreversibili, garantendo che tutte le risorse allocate vengano
    rilasciate.

**Funzione void \*signal_handler_thread(void \*arg)**

Questo thread dedicato si occupa della gestione dei segnali asincroni,
in particolare del segnale **SIGUSR1**. I suoi dettagli operativi
includono:

-   Creazione di un set di segnali (**sigset_t**) che include solo
    **SIGUSR1**.

-   Chiamata a **sigwait** per attendere passivamente l\'arrivo del
    segnale senza consumare risorse di CPU.

-   Protezione dell\'accesso a **ctx-\>iteration_count** tramite un
    mutex, per prevenire condizioni di gara.

A seconda dello stato del programma:

1.  **PageRank non avviato**: Se **ctx-\>pagerank_started** è falso, il
    thread stampa un messaggio informativo su stderr, segnalando che
    l\'algoritmo non è ancora iniziato.

2.  **PageRank in corso**: Il thread scansiona l\'array **ctx-\>ranks**
    per identificare il nodo con il valore massimo di PageRank. Stampa
    l\'indice di tale nodo, il valore corrispondente e l\'iterazione
    corrente su **stderr**.

Il thread funziona in un ciclo infinito, rimanendo in attesa di segnali
per tutta la durata del programma.

**Funzione void \*read_graph(void \*arg)**

Questo thread legge gli archi da un file di input e li inserisce in un
buffer circolare condiviso. Il suo funzionamento è il seguente:

1.  Utilizza getline per leggere ogni riga del file, garantendo un
    parsing robusto anche per linee di lunghezza variabile.

2.  Ignora linee di commento (iniziano con %) e linee mal formattate.

3.  Converte gli indici dei nodi da base 1 a base 0 per compatibilità
    con le strutture dati interne.

4.  Esclude archi auto-anello (i == j) per evitare ridondanze non
    necessarie.

5.  Inserisce gli archi validi nel buffer circolare:

    -   Protegge l\'accesso con **pthread_mutex_lock**.

    -   Attende tramite **pthread_cond_wait** se il buffer è pieno, per
        garantire il coordinamento tra produttore e consumatori.

    -   Aggiorna gli indici circolari **buffer_in** e incrementa
        **buffer_count**.

    -   Segnala ai consumatori che il buffer non è vuoto tramite
        **pthread_cond_signal**.

6.  Alla fine, rilascia la memoria allocata per le righe lette.

**Funzione void \*process_buffer(void \*arg)**

Questo thread consuma gli archi dal buffer circolare e li integra nella
struttura dati del grafo. Le sue operazioni includono:

1.  Protezione dell\'accesso al buffer tramite **pthread_mutex_lock**.

2.  Attesa su **pthread_cond_wait** se il buffer è vuoto e la lettura
    degli archi non è conclusa.

3.  Uscita dal ciclo se il buffer è vuoto e **ctx-\>buffer_done** è
    impostato.

4.  Verifica della validità degli indici dei nodi (**tail, head**) per
    prevenire errori.

5.  Utilizzo di mutex specifici per:

    -   Aggiornare le liste di nodi entranti (in\[head\]).

    -   Incrementare il grado uscente dei nodi sorgenti (out\[tail\]).

6.  Rilevazione ed esclusione di duplicati nella lista di nodi entranti.

7.  Incremento del conteggio globale degli archi validi tramite
    un\'operazione atomica.

Questa funzione garantisce coerenza nella costruzione del grafo anche in
presenza di accessi concorrenti.

**Funzione int get_next_node(app_context \*ctx)**

Questa funzione fornisce un meccanismo thread-safe per ottenere il
prossimo nodo dalla coda di lavoro. La sua logica include:

1.  Protezione dell\'accesso alla coda tramite **pthread_mutex_lock**.

2.  Verifica dell\'indice corrente (**ctx-\>work_queue_index**) rispetto
    alla dimensione della coda (**ctx-\>work_queue_size**).

3.  Incremento sicuro dell\'indice dopo aver assegnato un nodo.

4.  Restituzione di -1 se tutti i nodi sono stati già processati.

La funzione è essenziale per il bilanciamento del carico tra i thread
durante l\'esecuzione del calcolo del PageRank.

**Funzione void \*worker_thread(void \*arg)**

Questa funzione rappresenta il cuore computazionale del calcolo del
PageRank. Viene eseguita in parallelo da più thread, ognuno dei quali
gestisce una porzione del lavoro richiesto per ogni iterazione. La
funzione è altamente sincronizzata attraverso mutex e barriere per
garantire coerenza e accuratezza. Di seguito, una descrizione
dettagliata delle sue fasi operative, che mettono in evidenza il ruolo
di ciascun thread nel processo globale:

1.  **Reset delle variabili globali**:

    -   Il primo thread (**worker_threads\[0\]**) è responsabile
        dell\'azzeramento delle variabili **total_dangling_sum** e
        **total_error**, che rappresentano rispettivamente la somma dei
        rank dei nodi dead-end e l\'errore totale accumulato durante
        l\'iterazione corrente.

    -   Per evitare condizioni di gara, l\'accesso a queste variabili
        globali è rigorosamente protetto utilizzando
        **ctx-\>convergence_mutex**.

    -   Dopo il reset, tutti i thread si sincronizzano alla barriera
        **barrier_converged**, assicurando che questa operazione
        preliminare sia completata prima di iniziare altre attività.

2.  **Calcolo della somma dei rank dei nodi dead-end**:

    -   Ogni thread estrae un nodo dalla coda di lavoro utilizzando la
        funzione **get_next_node(ctx)**. Questa funzione garantisce
        l\'assegnazione dinamica dei nodi in modo thread-safe.

    -   I nodi senza archi uscenti (**ctx-\>g-\>out\[i\] == 0**) vengono
        identificati come dead-end, e il loro rank corrente viene
        accumulato nella variabile locale **local_dangling** del thread.

    -   Al termine della fase, ciascun thread aggiorna
        **total_dangling_sum** aggiungendo il proprio contributo locale.
        Questo aggiornamento è protetto da mutex per garantire coerenza.

    -   Una barriera aggiuntiva, **barrier_dangling_sum**, sincronizza i
        thread prima di procedere alla fase successiva, assicurando che
        tutti abbiano completato i calcoli relativi ai dead-end.

3.  **Calcolo dei nuovi rank (ranks_next)**:

    -   In questa fase, ogni thread calcola i nuovi valori di PageRank
        per i nodi assegnati. Le operazioni includono:

        -   Inizializzazione del rank base come (1 - d)/N, dove d è il
            damping factor e N è il numero totale di nodi nel grafo.

        -   Inclusione del contributo proveniente dai nodi dead-end,
            distribuito uniformemente su tutti i nodi.

        -   Calcolo del contributo dai nodi entranti, sommando i valori
            rank_sorgente / **out_degree_sorgente** per ogni nodo
            entrante.

    -   I nuovi valori di rank vengono memorizzati in
        **ctx-\>ranks_next**. Questo array è separato da **ctx-\>ranks**
        per evitare conflitti durante l\'aggiornamento parallelo.

    -   Una barriera, **barrier_ranks_next**, sincronizza tutti i thread
        al completamento di questa fase, garantendo che nessun thread
        prosegua fino a quando i calcoli non siano stati completati per
        tutti i nodi.

4.  **Calcolo dell\'errore e aggiornamento dei rank**:

    -   Ogni thread calcola l\'errore locale come la somma delle
        differenze assolute tra i nuovi valori di rank (**ranks_next**)
        e quelli precedenti (**ranks**) per i nodi assegnati.

    -   I nuovi valori di rank vengono copiati da **ranks_next** a
        **ranks**, aggiornando così lo stato del grafo per l\'iterazione
        successiva.

    -   Gli errori locali calcolati da ciascun thread vengono aggregati
        in **ctx-\>total_error**, un\'operazione anch\'essa protetta da
        mutex.

    -   Una barriera, **barrier_error**, sincronizza tutti i thread
        prima della fase di controllo finale.

5.  **Verifica della convergenza**:

    -   Il primo thread verifica se l\'errore totale
        (**ctx-\>total_error**) è inferiore alla soglia di tolleranza
        **ctx-\>eps_global**. Se questa condizione è soddisfatta, la
        convergenza viene segnalata impostando **ctx-\>converged** a 1 e
        notificando tutti i thread tramite **pthread_cond_signal**.

    -   Se non è stata raggiunta la convergenza, il thread verifica se è
        stato raggiunto il numero massimo di iterazioni
        (**ctx-\>maxiter_global**), nel qual caso la condizione viene
        notificata.

6.  **Termine o nuova iterazione**:

    -   I thread verificano se devono continuare o terminare il calcolo
        in base allo stato di **ctx-\>converged** e al numero di
        iterazioni effettuate.

    -   Se il calcolo deve proseguire, la coda di lavoro viene resettata
        e si avvia una nuova iterazione.

La funzione termina quando il calcolo raggiunge la convergenza o supera
il limite massimo di iterazioni, garantendo l\'accuratezza dei risultati
attraverso un approccio altamente sincronizzato e parallelo.

**Funzione double \*pagerank(grafo \*g, double d, double eps, int
maxiter, int num_threads, int \*numiter, app_context \*ctx)**

Questa funzione rappresenta il motore principale del calcolo del
PageRank. Coordina la creazione dei thread worker, l\'inizializzazione
delle strutture dati e l\'attesa della convergenza. I suoi passi
principali includono:

1.  **Inizializzazione delle strutture dati**:

    -   Gli array **ranks** e **ranks_next** vengono allocati, ciascuno
        con dimensione pari al numero di nodi N. Questi array
        rappresentano rispettivamente i valori di rank correnti e quelli
        calcolati per l\'iterazione successiva.

    -   Ogni nodo viene inizializzato uniformemente con un valore di
        rank pari a 1/N.

    -   La coda di lavoro (**work_queue**) viene preparata con gli
        indici dei nodi \[0, \..., N-1\].

    -   Le variabili globali, tra cui **total_dangling_sum**,
        **total_error**, e **iteration_count**, vengono inizializzate ai
        valori di default.

2.  **Creazione e avvio dei thread worker**:

    -   Un array di thread worker (**worker_threads**) viene allocato
        per ospitare **num_threads** thread.

    -   Ogni thread viene avviato invocando la funzione
        **worker_thread**, passando il contesto ctx come argomento.

3.  **Attesa della convergenza**:

    -   Il thread principale entra in un ciclo in cui attende la
        segnalazione di convergenza o il raggiungimento del limite
        massimo di iterazioni. Questa attesa è implementata utilizzando
        **pthread_cond_wait**, che sospende il thread fino a quando una
        condizione viene notificata.

4.  **Terminazione dei thread e rilascio delle risorse**:

    -   Dopo che il calcolo è terminato, il thread principale esegue una
        **pthread_join** per ciascun worker, garantendo che tutti
        abbiano completato le loro operazioni.

    -   Le risorse allocate, inclusi **work_queue** e
        **worker_threads**, vengono liberate per evitare perdite di
        memoria.

5.  **Restituzione del risultato**:

    -   Il numero di iterazioni completate viene salvato nella variabile
        puntata da numiter.

    -   L\'array **ranks** contenente i valori finali di PageRank viene
        restituito al chiamante, permettendo ulteriori analisi o
        elaborazioni.

**Funzione void print_top_k_nodes(int k, double \*ranks, app_context
\*ctx)**

Questa funzione si occupa di identificare e stampare i k nodi con i
valori di PageRank più alti. I dettagli:

1.  **Preparazione dei dati**:

    -   Viene allocato un array di strutture **node_rank**, ognuna delle
        quali memorizza l\'indice di un nodo e il corrispondente valore
        di PageRank.

    -   L\'array viene popolato con i dati estratti dall\'array
        **ranks**.

2.  **Ordinamento**:

    -   L\'array viene ordinato in ordine decrescente di PageRank
        utilizzando la funzione **qsort**. La funzione di confronto
        **compare_ranks** è progettata per facilitare questo
        ordinamento.

3.  **Stampa dei risultati**:

    -   Vengono stampati i primi k nodi, includendo il loro indice e il
        valore di PageRank con una precisione fino a sei cifre decimali.

    -   La funzione garantisce che il numero di nodi stampati non superi
        il totale disponibile.

4.  **Rilascio delle risorse**:

    -   Dopo l\'utilizzo, l\'array **node_rank** viene liberato per
        prevenire perdite di memoria.

**Funzione int compare_ranks(const void \*a, const void \*b)**

Questa funzione di utilità è utilizzata per confrontare due nodi in base
al loro valore di PageRank:

-   Converte i puntatori generici passati come argomenti in puntatori a
    **node_rank**.

-   Restituisce 1 se il rank del secondo nodo è maggiore, -1 se è
    minore, e 0 in caso di uguaglianza.

-   È progettata per supportare un ordinamento decrescente, che è
    essenziale per identificare i nodi con il rank più alto.

**Funzione int main(int argc, char \*\*argv)**

Il main rappresenta il punto di ingresso del programma e coordina tutte
le operazioni necessarie per il calcolo del PageRank, dalla lettura dei
parametri alla gestione dei thread e delle strutture dati. La sua
implementazione è descritta di seguito nei dettagli, arricchita da
ulteriori approfondimenti per chiarire ogni passaggio.

1.  **Inizializzazione del contesto**:

    -   Viene creata una struttura **app_context**, inizializzata a zero
        utilizzando **memset**. Questa struttura centralizza tutti i
        parametri e le variabili condivise tra i vari componenti del
        programma, semplificando la gestione e l\'organizzazione delle
        risorse.

    -   I parametri di default includono:

        -   **num_threads**: numero di thread ausiliari (default 3).

        -   **k_global**: numero di nodi da stampare nella classifica
            finale (default 3).

        -   **maxiter_global**: numero massimo di iterazioni (default
            100).

        -   **eps_global**: soglia di tolleranza per la convergenza
            (default ).

        -   **d_global**: damping factor per il PageRank (default 0.9).

    -   Questi valori di default possono essere sovrascritti dai
        parametri forniti dall\'utente tramite la riga di comando.

2.  **Parsing delle opzioni**:

    -   Attraverso **getopt**, vengono processate opzioni della riga di
        comando per modificare i parametri di default. Le opzioni
        disponibili sono:

        -   **-k**: aggiorna **k_global**, specificando il numero di
            nodi da stampare.

        -   **-m**: aggiorna **maxiter_global**, indicando il massimo
            numero di iterazioni consentite.

        -   **-d**: aggiorna **d_global**, modificando il damping factor
            utilizzato nel calcolo del PageRank.

        -   **-e**: aggiorna **eps_global**, che definisce la soglia di
            tolleranza per considerare la convergenza raggiunta.

        -   **-t**: aggiorna **num_threads**, specificando il numero di
            thread ausiliari da utilizzare.

    -   Se l\'utente non specifica un file di input, il programma
        termina con un messaggio di errore per evitare comportamenti
        indefiniti.

3.  **Lettura del file di input**:

    -   Il file di input viene aperto utilizzando **fopen**. Eventuali
        errori durante l\'apertura, come la mancanza del file o permessi
        insufficienti, causano la terminazione del programma con un
        messaggio appropriato.

    -   Le dimensioni del grafo (numero di righe, colonne e archi)
        vengono lette dal formato Matrix Market, ignorando le righe
        iniziali che contengono commenti (%). Questo assicura che solo i
        dati rilevanti siano processati.

    -   Il programma verifica che la matrice rappresentata sia quadrata,
        un requisito fondamentale per la corretta esecuzione del
        PageRank. Eventuali discrepanze tra righe e colonne terminano il
        programma.

4.  **Creazione e inizializzazione del grafo**:

    -   Una struttura grafo viene allocata dinamicamente per
        rappresentare il grafo. Include due elementi principali:

        -   **out**: un array di interi che tiene traccia del numero di
            archi uscenti per ogni nodo.

        -   **in**: un array di puntatori che rappresenta le liste
            collegate dei nodi entranti per ciascun nodo del grafo.

    -   Entrambi gli array vengono allocati utilizzando **calloc**,
        garantendo che tutti i valori iniziali siano impostati a zero.

5.  **Inizializzazioni del contesto**:

    -   Variabili condivise come **buffer_count**, **pagerank_started**,
        **total_error** e altre sono inizializzate con valori
        predefiniti.

    -   Il numero di thread ausiliari (**num_threads**) viene verificato
        per assicurarsi che non ecceda il numero di nodi nel grafo,
        garantendo un utilizzo efficiente delle risorse.

6.  **Creazione delle primitive di sincronizzazione**:

    -   Vengono inizializzati mutex e variabili di condizione per il
        controllo delle risorse condivise, come il buffer circolare e le
        variabili di convergenza.

    -   Quattro barriere vengono create per sincronizzare i thread
        durante le varie fasi del calcolo del PageRank, assicurando che
        tutti completino le loro operazioni prima di procedere alla fase
        successiva.

    -   Vengono creati dieci mutex per gestire in modo sicuro
        l\'aggiornamento parallelo dei nodi del grafo, riducendo i
        conflitti tra thread.

7.  **Gestione dei segnali**:

    -   Un thread separato viene creato per gestire il segnale
        **SIGUSR1**, che consente agli utenti di monitorare lo stato
        dell\'algoritmo durante l\'esecuzione.

    -   Per evitare interferenze asincrone, il segnale **SIGUSR1** viene
        bloccato nel thread principale e in tutti gli altri thread,
        limitando la sua gestione esclusivamente al thread dedicato.

8.  **Creazione dei thread di lettura e buffer**:

    -   Un thread separato (**reader_tid**) legge gli archi dal file di
        input e li inserisce in un buffer circolare per l\'elaborazione.

    -   Vengono creati **ctx.num_threads** thread per consumare gli
        archi dal buffer e costruire progressivamente la struttura del
        grafo. Questo approccio consente una gestione parallela
        efficiente dei dati.

9.  **Sincronizzazione e completamento della lettura**:

    -   Il thread principale attende la terminazione del thread di
        lettura (**reader_tid**) utilizzando **pthread_join**. Questo
        assicura che tutti i dati necessari siano stati letti
        correttamente prima di proseguire.

    -   Una volta completata la lettura, il flag **buffer_done** viene
        impostato, e tutti i thread consumatori vengono notificati per
        terminare le loro operazioni.

    -   Il main attende la terminazione di tutti i thread consumatori,
        garantendo che la struttura del grafo sia completamente
        costruita.

10. **Calcolo dei nodi dead-end**:

    -   Iterando sull\'array out del grafo, il programma conta il numero
        di nodi dead-end (nodi senza archi uscenti), un\'informazione
        importante per il calcolo del PageRank.

11. **Esecuzione del PageRank**:

    -   La funzione pagerank viene invocata per calcolare i valori di
        PageRank di tutti i nodi del grafo, utilizzando i parametri
        configurati e le strutture dati inizializzate.

    -   Al termine del calcolo, il programma stampa il numero di
        iterazioni eseguite e lo stato di convergenza raggiunto.

    -   La somma dei valori di PageRank viene calcolata e verificata per
        garantire la coerenza del risultato.

12. **Stampa dei risultati**:

    -   I nodi con i valori di PageRank più alti vengono identificati e
        stampati, fino al massimo specificato da **k_global**,
        utilizzando la funzione **print_top_k_nodes**.

    -   Questo fornisce una visione chiara dei nodi più importanti
        all\'interno del grafo.

13. **Pulizia finale**:

    -   Tutte le strutture allocate dinamicamente, inclusi **ranks**,
        **ranks_next**, **work_queue** e la struttura del grafo, vengono
        deallocate per prevenire perdite di memoria.

    -   Mutex, variabili di condizione e barriere vengono distrutti per
        liberare le risorse del sistema.

    -   Il thread dei segnali viene terminato in modo sicuro utilizzando
        **pthread_cancel** e **pthread_join**.

14. **Terminazione**:

    -   Il programma termina restituendo 0, indicando un\'uscita senza
        errori. Questo segnale di successo consente agli utenti o a
        script automatizzati di sapere che il programma è stato eseguito
        correttamente.

**Conclusione**

In conclusione, l'analisi del codice evidenzia un'architettura
progettuale solida e completa, in grado di supportare il calcolo del
PageRank su grafi di grandi dimensioni in modo efficiente e affidabile.
L'implementazione adotta un modello multithread basato su un rigoroso
uso di primitive di sincronizzazione (mutex, variabili di condizione,
barriere) e strutture dati ben definite, garantendo coerenza e
scalabilità.

Sul piano strutturale, il codice mostra una chiara separazione dei
compiti:

1.  **Costruzione e rappresentazione del grafo**:

    -   La scelta di memorizzare, per ogni nodo, non solo gli out-degree
        ma anche l'elenco dei nodi entranti (**inmap_node**) consente un
        accesso rapido alle informazioni necessarie al calcolo del
        PageRank. Il buffer circolare per l'inserimento parallelo degli
        archi e i mutex specifici per ogni nodo in ingresso, insieme
        alla coda di lavoro e agli array globali, formano
        un'infrastruttura dati completa ed efficace.

2.  **Algoritmo di PageRank multithread**:

    -   L'algoritmo distribuisce il calcolo tra più thread
        (**worker_threads**), che operano in parallelo su subset di
        nodi, sincronizzandosi a fine di ogni fase grazie a barriere
        appositamente create. Tale parallelizzazione sfrutta al meglio
        le risorse di elaborazione disponibili, accelerando il processo
        di convergenza.

    -   La gestione dei nodi dead-end, l'aggiornamento iterativo di
        **ranks** e **ranks_next**, il calcolo e l'aggregazione
        dell'errore, e il controllo della convergenza sono implementati
        in modo chiaro e modulare. Il thread con ruolo di coordinatore
        (solitamente **thread_id == 0**) si occupa di compiti critici
        come l'azzeramento delle variabili globali all'inizio di ogni
        iterazione e il segnale di terminazione per convergenza o
        superamento del numero massimo di iterazioni.

3.  **Gestione degli errori, segnali e output finale**:

    -   Il codice è corredato da funzioni di utilità che ne aumentano
        l'usabilità e la robustezza:

        -   La funzione di terminazione immediata (termina) assicura
            l'uscita controllata da situazioni di errore grave.

        -   Il thread dedicato alla gestione dei segnali
            (**signal_handler_thread**) permette di ricevere e gestire
            in modo asincrono richieste esterne (es. **SIGUSR1**),
            fornendo informazioni dettagliate sullo stato attuale del
            calcolo.

        -   Le funzioni per l'ordinamento e la stampa dei risultati
            finali (**print_top_k_nodes** e **compare_ranks**)
            consentono di presentare l'esito del calcolo in maniera
            chiara, evidenziando i nodi più influenti secondo il
            PageRank.


## **Relazione codice del Client in Python**

### **graph_client.py**

**Introduzione**

Il codice consiste in un client Python per l'interazione con un server remoto, con l'obiettivo di inviare dati di grafi e ricevere elaborazioni. Questo client è progettato per leggere file di testo contenenti la rappresentazione di grafi, inviare questi dati al server e ricevere una risposta elaborata. Il codice implementato nel file **graph_client.py** utilizza la comunicazione di rete tramite socket e la gestione concorrente dei thread per inviare file contenenti grafi rappresentati in formato Matrix Market. In questa relazione verrà descritto in dettaglio il funzionamento del codice, la gestione della concorrenza tramite thread, la struttura modulare del codice, e le caratteristiche specifiche dell'implementazione. Inoltre, saranno discusse considerazioni sull'efficienza, la scalabilità e la gestione degli errori.

**Configurazione Iniziale e Importazioni**

All'inizio del codice, vengono importate le librerie necessarie per l'implementazione del client:

- **socket**: per la gestione della connessione TCP/IP con il server. Questa libreria è fondamentale per creare, gestire e chiudere le connessioni di rete.
- **threading**: per la gestione della concorrenza, creando un thread per ogni file da inviare al server. Questo permette l'esecuzione parallela delle operazioni di rete, migliorando l'efficienza.
- **logging**: per tracciare e registrare gli eventi che accadono durante l'esecuzione del programma, facilitando il debug e la risoluzione di eventuali problemi. I log sono cruciali per monitorare il funzionamento e diagnosticare errori durante l'esecuzione.
- **sys**: per gestire gli argomenti passati al programma tramite la linea di comando, rendendo il client versatile e in grado di gestire input dinamici.

La configurazione del logging è impostata utilizzando **logging.basicConfig()**, che definisce:

- **filename='client.log'**: il nome del file di output per i log.
- **level=logging.DEBUG**: il livello minimo di severità per i messaggi da registrare, che consente di includere messaggi dettagliati per ogni fase dell'esecuzione, utili per il debugging.
- **format='%(asctime)s %(levelname)s %(message)s'**: il formato del messaggio di log, che include il timestamp, il livello di severità e il messaggio vero e proprio. Questo livello di dettaglio è utile per comprendere il contesto e il momento esatto in cui si sono verificati eventi specifici.

**Parametri del Server**

I parametri **HOST** e **PORT** sono definiti come costanti all'inizio del codice per specificare l'indirizzo del server e la porta su cui il server è in ascolto. In questo esempio:

- **HOST** = '127.0.0.1': Indica che il server è in esecuzione localmente, il che facilita il testing senza necessità di un'infrastruttura di rete esterna.
- **PORT** = 56115: Porta sulla quale il server è in ascolto per ricevere connessioni.

**Funzione handle_file(filename)**

La funzione **handle_file(filename)** rappresenta il nucleo dell'applicazione, responsabile della gestione di ogni singolo file .mtx passato come argomento. Questa funzione si occupa di leggere il file, stabilire la connessione con il server, inviare i dati e gestire la risposta.

**Lettura del File e Parsing dei Dati**

La funzione apre e legge il file .mtx, che contiene la rappresentazione del grafo.

I file in formato Matrix Market possono contenere linee di commento che iniziano con %, che vengono ignorate.

- La prima linea non commento del file contiene il numero di righe (**nrows**), colonne (**ncols**) e il numero totale di archi (nedges). Si presume che il grafo sia quadrato (cioè, **nrows == ncols == n**), quindi n viene utilizzato per rappresentare il numero di nodi. Questa assunzione semplifica la gestione dei dati, poiché si tratta di grafi non orientati con una matrice quadrata.
- Le linee successive contengono le informazioni sugli archi del grafo, specificando le coppie di nodi (i, j). Questi dati vengono raccolti nella lista edges, che rappresenta il grafo come una serie di connessioni fra nodi.
- L'intero processo di parsing prevede la lettura sequenziale del file e la verifica della validità dei dati letti. Ogni anomalia, come una riga malformata, viene gestita e registrata tramite il logging per assicurare la coerenza del grafo inviato al server.

Questa fase di parsing è fondamentale per assicurarsi che i dati inviati al server siano corretti e coerenti con il formato atteso. La lista edges è poi utilizzata per preparare i dati per l'invio al server.

**Creazione della Connessione con il Server**

Una volta raccolti i dati, il client crea una connessione TCP con il server utilizzando la funzione **socket()**, specificando i parametri **AF_INET** (per IPv4) e **SOCK_STREAM** (per TCP).

Questi due parametri garantiscono una comunicazione affidabile, basata su connessioni:

- **socket.AF_INET**: specifica l'utilizzo del protocollo IPv4.
- **socket.SOCK_STREAM**: indica che il tipo di socket utilizzato sarà orientato alla connessione, ovvero TCP.

Viene quindi utilizzato il metodo **connect()** per stabilire la connessione al server, e se questa operazione va a buon fine, viene registrato un messaggio di log per tracciare l'avvenuta connessione.

**Invio dei Dati al Server**

Dopo aver stabilito la connessione, il client procede con l'invio dei dati del grafo al server:

1. **Invio del Numero di Nodi e Archi**: Il numero di nodi (n) e il numero di archi (a) vengono inviati al server ciascuno in 4 byte, utilizzando **n.to_bytes(4, byteorder='big')**.

L'uso di 4 byte garantisce una rappresentazione compatibile con il server, indipendentemente dall'architettura della macchina.

1. **Invio degli Archi in Blocchi**: Gli archi vengono inviati in blocchi di massimo 10 archi per ottimizzare l'efficienza della trasmissione. Questa scelta minimizza il numero di chiamate alla funzione **sendall()**, riducendo il sovraccarico di comunicazione:
    - Ogni arco è rappresentato come una coppia di interi (source, destination), ciascuno convertito in 4 byte.
    - Il ciclo while continua a inviare i blocchi finché tutti gli archi non sono stati trasmessi, assicurando che l'intero grafo sia correttamente inviato al server.
2. **Chiusura del Socket in Scrittura**: Dopo l'invio di tutti i dati, viene chiamato il metodo **shutdown(socket.SHUT_WR)** sul socket, per indicare al server che non verranno inviati ulteriori dati. Questo passaggio è importante per segnalare correttamente al server il termine della fase di invio.

**Ricezione della Risposta dal Server**

Il client si mette in attesa della risposta del server utilizzando **recv()**, raccogliendo i dati in blocchi di massimo 4096 byte:

- **Codice di Uscita**: La risposta contiene un codice di uscita (**exit_code**) nei primi 4 byte, che indica lo stato dell'elaborazione da parte del server.
- **Messaggio di Risposta**: Il resto della risposta è interpretato come un messaggio informativo, che può contenere dettagli sull'elaborazione del grafo o segnalazioni di errori.

Il client gestisce la risposta estraendo il codice di uscita e decodificando il messaggio in una stringa, che viene poi stampata in output. Qualsiasi problema durante la ricezione viene registrato nel log, facilitando l'identificazione dei problemi di rete o di elaborazione sul lato server.

**Gestione degli Errori**

L'intero processo di gestione del file è racchiuso in un blocco **try-except** per intercettare e gestire eventuali eccezioni. Ogni errore viene registrato nel file di log tramite **logging.error()**, con informazioni dettagliate sul tipo di errore e sul contesto in cui è avvenuto.

Questo approccio garantisce la robustezza dell'applicazione, evitando crash e consentendo di individuare e correggere rapidamente eventuali problemi.

**Funzione Principale main()**

La funzione **main()** è il punto di ingresso del programma e gestisce:

1. **Gestione degli Argomenti**: La funzione verifica che l'utente abbia fornito almeno un file .mtx come argomento. Se non vengono passati file, viene registrato un messaggio di errore e l'esecuzione termina immediatamente.
2. **Creazione dei Thread**: Viene creato un thread separato per ogni file passato come argomento, utilizzando la classe **Thread** del modulo threading. Ogni thread esegue la funzione **handle_file(filename)**:
    - Questo approccio permette al client di gestire più connessioni in parallelo, migliorando notevolmente l'efficienza rispetto a un'elaborazione sequenziale, soprattutto in caso di un elevato numero di file.
3. **Attesa della Terminazione dei Thread**: Utilizzando **thread.join()**, la funzione principale attende che tutti i thread abbiano completato la loro esecuzione prima di terminare il programma. Questo garantisce che tutte le risorse vengano correttamente rilasciate e che tutte le operazioni siano completate.

**Gestione dei Thread**

L'uso del multi-threading è una parte essenziale dell'implementazione di **graph_client.py**. L'implementazione del multi-threading consente al client di gestire più file contemporaneamente, sfruttando la concorrenza per inviare simultaneamente dati al server.

Questo è particolarmente vantaggioso in scenari di rete, in cui i tempi di latenza possono essere significativi:

- Creazione dei Thread: Ogni thread viene creato utilizzando la classe **Thread** del modulo threading. Viene specificata la funzione **handle_file** come target e viene passato il nome del file come argomento. La creazione dei thread avviene nella funzione **main()**, dove ogni file di input viene associato a un nuovo thread. Questo approccio garantisce che ciascun file venga elaborato indipendentemente, permettendo al client di continuare a processare altri file mentre il server elabora le richieste inviate.
- Gestione dell'Esecuzione dei Thread: Una volta creati, i thread vengono avviati utilizzando il metodo **start()**. Questo metodo consente ai thread di iniziare l'esecuzione del loro target (in questo caso, la funzione **handle_file**) in parallelo. Ogni thread viene gestito come un'unità indipendente, consentendo al client di eseguire operazioni di I/O in modo asincrono. Questo significa che, mentre un thread è in attesa della risposta dal server, altri thread possono continuare a inviare dati o iniziare nuove connessioni.
- Isolamento dei Thread: Ogni thread gestisce variabili locali e risorse specifiche per il file che sta elaborando. Questo isolamento è garantito dal fatto che ogni istanza della funzione **handle_file** opera su un proprio set di dati (il file di input associato al thread), evitando così problemi di concorrenza.
- Terminazione dei Thread: La terminazione dei thread viene gestita nella funzione **main()**, dove viene chiamato il metodo **join()** su ciascun thread. Questo metodo blocca l'esecuzione del thread principale fino a quando il thread su cui è chiamato non termina. In questo modo, la funzione principale si assicura che tutti i thread abbiano completato l'elaborazione prima di procedere alla chiusura dell'applicazione. La chiamata a **join()** garantisce che tutte le risorse siano state correttamente rilasciate e che tutte le operazioni di invio e ricezione siano state completate.
- Funzione dei Thread: Ogni thread esegue la funzione **handle_file**, che si occupa di leggere il file di input, stabilire una connessione con il server, inviare i dati del grafo e attendere la risposta. Questo approccio permette di gestire più file contemporaneamente, migliorando l'efficienza complessiva del client. L'uso del multi-threading permette al programma di non restare bloccato in attesa della risposta dal server per un singolo file, ma di continuare ad operare su altri file in parallelo.

**Gestione dei Log**

Il modulo logging viene utilizzato per registrare tutti gli eventi significativi durante l'esecuzione del programma:

- **Livello di Logging**: Il livello **DEBUG** è utilizzato per registrare dettagli completi dell'esecuzione, inclusi i tentativi di connessione, i dati inviati, le risposte ricevute e eventuali errori.
- **File di Log**: Tutte le informazioni vengono salvate nel file **client.log**, che può essere consultato per diagnosticare problemi e comprendere il flusso di esecuzione del programma. La registrazione accurata degli eventi permette non solo di rilevare gli errori, ma anche di analizzare le prestazioni del sistema e ottimizzare il comportamento del client.

**Conclusione**

Il codice di **graph_client.py** è progettato per inviare dati di grafi a un server remoto utilizzando una strategia basata su socket TCP e multi-threading per garantire efficienza e scalabilità.

L'uso del multi-threading migliora l'efficienza nella gestione simultanea di più file di input, sfruttando le capacità di elaborazione parallela dei moderni sistemi multi-core.

La gestione accurata dei log e delle eccezioni garantisce che ogni problema venga registrato per facilitare il debug, mentre l'uso di pratiche di codifica robuste, come la chiusura delle risorse con contesti (**with socket.socket(...) as client_socket**), contribuisce a mantenere la stabilità dell'applicazione anche in presenza di errori.
