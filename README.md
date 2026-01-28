

# Parallel-PageRank-Engine: High-Performance Graph Processing

> **University Project, Laboratory II**
> **High-Performance Computing & Systems Programming**
> A hybrid computational system designed to compute PageRank on massive sparse graphs, featuring a C-based multi-threaded engine and a Python-based distributed network layer.

| Info | Details |
| :--- | :--- |
| **👤 Author** | **Giovanni Del Bianco** (Matricola: 636115) |
| **⚙️ Core Engine** | **C99**, **POSIX Threads (pthreads)**, **GCC -O2** |
| **🌐 Network Layer** | **Python 3**, **Raw Sockets**, **Binary Protocol** |
| **🧠 Key Concepts** | **Fine-Grained Locking**, **Synchronization Barriers**, **Producer-Consumer Pattern**, **IPC**. |
| **🎯 Goal** | Efficiently compute iterative convergence on large datasets (.mtx) by maximizing CPU throughput and minimizing I/O latency. |

---

## 🧠 Purpose and Motivation

### The Challenge: Web-Scale Graph Analysis

The **PageRank** algorithm is the backbone of modern information retrieval, used to determine the importance of nodes within a graph based on their incoming links. However, calculating PageRank on real-world datasets (containing millions of nodes and edges) presents significant computational challenges:
1.  **Memory Constraints:** Storing adjacency matrices for sparse graphs requires optimized data structures.
2.  **Computational Cost:** The algorithm is iterative and requires recalculating probability distributions for the entire graph until convergence ($\epsilon < 10^{-7}$).
3.  **Concurrency Hazards:** Parallelizing graph updates requires managing race conditions without destroying performance via excessive locking.

### The Solution: A Hybrid Architecture

This project solves these challenges by implementing a **Hybrid Client-Server Architecture** that delegates tasks to the most appropriate language:

*   **The Orchestrator (Python):** Handles the flexibility of network communication. A Client/Server pair manages the transmission of graph data over TCP sockets using an optimized binary stream, ensuring that data moves efficiently between machines.
*   **The Number Cruncher (C):** Handles the raw computation. The core engine is a highly optimized C program that uses **low-level POSIX threads** to parallelize the algebra. It employs advanced synchronization techniques—such as **Mutex Sharding** and **Cyclic Barriers**—to utilize 100% of the available CPU cores while ensuring mathematical correctness.

### Key Objectives Achieved

*   **True Parallelism:** Unlike Python threads (limited by GIL), the C engine creates native OS threads that run simultaneously on multiple cores.
*   **I/O Latency Hiding:** Implements a **Producer-Consumer** pattern with a circular buffer, allowing the main thread to parse the input file while worker threads build the graph in memory simultaneously.
*   **Robust Signal Handling:** The system can intercept OS signals (`SIGUSR1`) to provide real-time snapshots of the current iteration and highest-ranking nodes without interrupting the calculation.

---

## 🏗️ Hybrid System Architecture

The project is structured around a three-tier pipeline designed to decouple the data transmission logic from the intensive computational core. This separation of concerns allows the system to remain modular and scalable.

### 1. The Network Layer (Python)
The communication infrastructure is built on raw TCP sockets to ensure maximum throughput.
*   **The Client (`graph_client.py`):**
    *   **Parallel Submission:** Uses Python's `threading` module to handle multiple `.mtx` input files concurrently. Each file is processed in its own thread.
    *   **Binary Serialization:** Instead of sending bulky text strings, the client packs integers (nodes, edges) into **4-byte Big-Endian** binary chunks before transmission. This significantly reduces network overhead.
    *   **Batching:** Edges are sent in batches (e.g., 10 edges per packet) to optimize TCP packet usage.

*   **The Server (`graph_server.py`):**
    *   **Concurrent Handling:** Uses a `ThreadPoolExecutor` to manage incoming connections (up to `MAX_WORKERS`), ensuring the server remains responsive even under load.
    *   **Seamless Hand-off:** The server acts as a bridge. It streams received binary data directly into a **Named Temporary File** on the disk. Once the transfer is complete, it spawns the C executable (`subprocess.run(['./pagerank', ...])`) to process that specific file, capturing its `stdout` and `stderr` to send back to the client.

### 2. The Computational Core (C Engine)
This is where the heavy lifting happens. The `pagerank` executable is a standalone, high-performance binary.
*   **Graph Representation:** Utilizes a custom adjacency list structure optimized for sparse graphs (`inmap_node`), drastically reducing memory footprint compared to a full matrix.
*   **Circular Buffer I/O:** To prevent I/O bottlenecks, a dedicated **Reader Thread** parses the input file and feeds a thread-safe **Circular Buffer**. Multiple **Consumer Threads** simultaneously pull edges from this buffer and build the graph in memory. This effectively hides the disk latency.

### 📶 Data Flow Diagram
```text
[Input .mtx] --> (Python Client) --[Binary Stream]--> (Python Server) --> [Temp File]
                                                                             |
                                                                             v
(Client Output) <-- [Result Stream] <-- (Python Server) <== [Subprocess] == (C Engine)
```

---

## 🧠 Deep Dive: The C Computational Engine

The `pagerank` executable is engineered for maximum parallelism on multi-core systems. It bypasses the limitations of high-level interpreters by managing memory and threads directly via the OS API.

### 1. Fine-Grained Synchronization (Mutex Sharding)
Building a graph in parallel is dangerous: multiple threads might try to add an edge to the same node's incoming list simultaneously.
*   **Naive Approach:** Use a single global mutex for the whole graph. *Result: High contention, essentially serial execution.*
*   **My Implementation:** I implemented a **Mutex Sharding** strategy defined by `NUM_NODE_MUTEXES` (set to 10).
    *   Each node `i` is protected by `mutex[i % 10]`.
    *   This statistically reduces thread contention by 90%, allowing multiple workers to update different parts of the graph graph simultaneously without blocking each other.

### 2. Algorithmic Synchronization (Cyclic Barriers)
The PageRank algorithm is iterative: step `t+1` depends entirely on the results of step `t`. This requires strict synchronization between threads.
Instead of joining and recreating threads at every iteration (which is expensive), the system uses **Persistent Threads** synchronized via **POSIX Barriers** (`pthread_barrier_t`).

The workflow inside `worker_thread` is a precise synchronized dance:
1.  **Phase A (Dangling Nodes):** All threads calculate the sum of dead-end nodes. -> **`barrier_dangling_sum`** waits for completion.
2.  **Phase B (Rank Update):** Threads compute the new rank for their assigned subset of nodes. -> **`barrier_ranks_next`** ensures no one reads the new array before it's ready.
3.  **Phase C (Error Check):** Threads compute the local error ($\Delta$). -> **`barrier_error`** synchronizes the final convergence check.
4.  **Phase D (Decision):** Thread 0 checks if total error $< \epsilon$. If converged, it signals everyone to stop.

### 3. Asynchronous Signal Handling
To monitor long-running computations without interrupting them, the engine spawns a dedicated **Signal Handler Thread**.
*   It masks `SIGUSR1` in all worker threads using `pthread_sigmask`.
*   It uses `sigwait()` to passively listen for the signal.
*   **On Trigger:** It safely reads the current shared state (protected by mutexes) and prints the current iteration number and the highest-ranking node to `stderr`.

### 4. Memory Management
The system uses a custom Linked List structure (`inmap_node`) to store the graph.
*   **Why?** An adjacency matrix for web-scale graphs (sparse) would consume $O(N^2)$ memory, leading to immediate overflow.
*   **Solution:** Adjacency lists consume memory proportional to edges $O(E)$, making the system capable of handling massive graphs with millions of nodes on standard hardware.

---

## 🌐 The Python Network Layer

While C handles the raw math, Python provides the distributed infrastructure. The network layer is designed to be robust and efficient, acting as the glue between the user and the computational core.

### Custom Binary Protocol
Instead of using standard text protocols (like HTTP or JSON) which introduce significant parsing overhead, this project implements a **raw binary protocol** over TCP sockets:
1.  **Header:** The client sends graph metadata (Number of Nodes `N`, Number of Archi `A`) packed as **4-byte Big-Endian integers**.
2.  **Payload:** Edges are transmitted as a continuous stream of binary pairs `(source, destination)`.
3.  **Response:** The server returns a 4-byte exit code followed by the raw text output from the C engine.

**Why this matters:** This approach minimizes network bandwidth usage and allows the server to read data directly into memory buffers without executing complex string parsing logic, preserving CPU cycles for the actual PageRank calculation.

### Concurrency Model
*   **Client Side:** Uses `threading.Thread` to spin up a separate connection for every `.mtx` file provided in the arguments. This simulates a real-world scenario where multiple datasets are submitted to the cluster simultaneously.
*   **Server Side:** Uses `concurrent.futures.ThreadPoolExecutor` to handle incoming client connections. This ensures that long-running PageRank jobs do not block the acceptance of new graph submissions.

---

## 🛠️ Tech Stack & Requirements

This project leverages a mix of low-level system programming and high-level scripting to achieve the best balance between raw performance and development flexibility.

*   **Core Engine:**
    *   **Language:** C (Standard C99).
    *   **Concurrency:** `pthread` (POSIX Threads) for mutexes, barriers, and condition variables.
    *   **System API:** `signal.h` for asynchronous process monitoring.
    *   **Compiler:** GCC with `-O2` optimization level.
*   **Distributed Layer:**
    *   **Language:** Python 3.x.
    *   **Modules:** `socket` (Raw TCP), `threading`, `subprocess`, `struct` (Binary packing).
*   **Build System:** GNU Make.
*   **OS:** Linux (Strict requirement due to `pthread_barrier` usage).

---

## 📂 Repository Structure

The project is organized as a flat directory structure for ease of compilation and execution.

```text
Parallel-PageRank-Engine/
├── PageRank.c            # The main C computational engine source code
├── graph_server.py       # Python Server (Orchestrator and Subprocess manager)
├── graph_client.py       # Python Client (Concurrent data submitter)
├── Makefile              # Build automation script
├── 9nodi.mtx             # Sample small dataset for testing and validation
└── README.md             # This documentation file
```

---

## 🚀 Installation and Usage

### Prerequisites
Ensure you have the following installed on your Linux machine:
*   **GCC Compiler** (support for C99 standard).
*   **Python 3.6+**.
*   **Make** build tool.

### 1. Compilation
The project includes a `Makefile` for automated building. Simply run the following command in the root directory:
```bash
make
```
This will compile `PageRank.c` with the `-O2` optimization flag and link the necessary `pthread` and `math` libraries, generating the `pagerank` executable.

### 2. Standalone Execution (Local)
You can run the C engine directly on a local graph file without invoking the network layer. This is useful for debugging or performance profiling.

**Syntax:**
```bash
./pagerank [-k K] [-m M] [-d D] [-e E] [-t T] <input_file.mtx>
```
*   `-k`: Number of top nodes to display (default: 3).
*   `-t`: Number of worker threads (default: 3).
*   `-m`: Max iterations (default: 100).
*   `-e`: Epsilon convergence threshold (default: 1.0e-7).
*   `-d`: Damping factor (default: 0.9).

**Example:**
```bash
./pagerank -k 5 -t 4 -e 1e-9 9nodi.mtx
```

### 3. Distributed Execution (Client-Server)
To simulate the full distributed environment where clients submit graphs to a central processing node:

**Step A: Start the Server**
Open a terminal and launch the server. It will listen on `127.0.0.1:56115`.
```bash
python3 graph_server.py
```

**Step B: Run the Client**
Open a **new** terminal window and submit one or more graph files. The client will connect, send the binary data, and print the result returned by the server.
```bash
# Submit a single graph
python3 graph_client.py 9nodi.mtx

# Submit multiple graphs concurrently
python3 graph_client.py 9nodi.mtx web-Stanford.mtx
```

### 4. Real-time Monitoring (Signals)
While the C engine is running (especially on large graphs), you can inspect its internal state without stopping the computation.
Send a `SIGUSR1` signal to the process ID:

```bash
kill -SIGUSR1 <pid_of_pagerank>
```
The process will intercept the signal and print the current iteration number and the highest-ranking node to `stderr`, then continue working uninterrupted.

---

## 📜 License

This project is released under the MIT License. For full details, please consult the LICENSE file included in the repository.