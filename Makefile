# Nome del compilatore
CC = gcc

# Opzioni di compilazione
CFLAGS = -Wall -O2

# File sorgenti e file di output
SOURCES = PageRank.c
OBJECTS = $(SOURCES:.c=.o)
TARGET = pagerank

# Regola principale per costruire il progetto
all: $(TARGET)

$(TARGET): $(OBJECTS)
	$(CC) $(CFLAGS) -o $(TARGET) $(OBJECTS)

# Regola per compilare i file .c in file oggetto .o
%.o: %.c
	$(CC) $(CFLAGS) -c $< -o $@

# Regola per pulire i file di compilazione
clean:
	rm -f $(TARGET) $(OBJECTS)

# Regola di esecuzione con il file di input
run:
	./pagerank 9nodi.mtx
