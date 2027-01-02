#ifndef CONN_H
#define CONN_H

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>

#define MAX_BUFF 2056
#define MAX_TOTAL (MAX_BUFF * 10)

// Conexiones

typedef struct {
  uint64_t id;
  int fd;
  char *readBuf;
  size_t readLen;
  size_t readCap;
  char *writeBuf;
  size_t writeLen;
  size_t writeSent;
  size_t writeCap;
} Conn;

Conn *conn_create(int fd, uint64_t id);

void conn_free(Conn *c);

// Tabla de conexiones

typedef struct ConnTable ConnTable;

ConnTable *conn_table_create(void);

void conn_table_free(ConnTable *t);

bool conn_table_insert(ConnTable *t, Conn *c);

void conn_table_remove(ConnTable *t, uint64_t id);

Conn* conn_table_search(ConnTable *t, uint64_t id);

void conn_table_shutoff(ConnTable *t);

#endif
