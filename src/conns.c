#include "conns.h"
#include <stdlib.h>
#include <unistd.h>

#define MAX_CLIENTS 512

Conn *conn_create(int fd, uint64_t id) {
  Conn *c = malloc(sizeof(Conn));
  if (c == NULL) {
    return NULL;
  }
  c->fd = fd;
  c->id = id;
  c->readBuf = c->writeBuf = NULL;
  c->readLen = c->readCap = 0;
  c->writeLen = c->writeSent = c->writeCap = 0;

  return c;
}

void conn_free(Conn *c) {
  close(c->fd);
  free(c->readBuf);
  free(c->writeBuf);
  free(c);
  return;
}

typedef struct Casilla {
  Conn *conn;
  bool tombstone;
} Casilla;

struct ConnTable {
  Casilla elems[MAX_CLIENTS];
  size_t cap;
};

ConnTable *conn_table_create(void) {
  ConnTable *t = malloc(sizeof(ConnTable));
  if (t == NULL) {
    return NULL;
  }
  for (int i = 0; i < MAX_CLIENTS; i++) {
    t->elems[i].conn = NULL;
    t->elems[i].tombstone = false;
  }
  t->cap = 0;
  return t;
}

void conn_table_free(ConnTable *t) {
  for (int i = 0; i < MAX_CLIENTS; i++) {
    if (t->elems[i].conn != NULL && !t->elems[i].tombstone)
      conn_free(t->elems[i].conn);
  }
  free(t);
  return;
}

bool conn_table_insert(ConnTable *t, Conn *c) {
  if (t->cap == MAX_CLIENTS)
    return false;
  uint64_t idx = c->id % MAX_CLIENTS;
  while (t->elems[idx].conn != NULL) {
    if (t->elems[idx].conn->id == c->id)
      return false;
    idx = (idx + 1) % MAX_CLIENTS;
  }

  t->elems[idx] = (Casilla){.conn = c, .tombstone = false};
  t->cap++;

  return true;
}

void conn_table_remove(ConnTable *t, uint64_t id) {
  if (t->cap == 0)
    return;

  uint64_t idx = id % MAX_CLIENTS;
  for (int i = 0; i < MAX_CLIENTS; i++) {
    if (t->elems[idx].conn != NULL && t->elems[idx].conn->id == id) {
      t->elems[idx].tombstone = true;
      t->elems[idx].conn = NULL;
      return;
    }
    idx = (idx + 1) % MAX_CLIENTS;
  }
  return;
}

Conn *conn_table_search(ConnTable *t, uint64_t id) {
  if (t->cap == 0)
    return NULL;

  uint64_t idx = id % MAX_CLIENTS;
  for (int i = 0; i < MAX_CLIENTS; i++) {
    if (t->elems[idx].conn == NULL && !t->elems[idx].tombstone)
      return NULL;
    else if (t->elems[idx].tombstone)
      continue;
    else if (t->elems[idx].conn->id == id)
      return t->elems[idx].conn;

    idx = (idx + 1) % MAX_CLIENTS;
  }

  return NULL;
}
