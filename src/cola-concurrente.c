#include "cola-concurrente.h"
#include <pthread.h>
#include <stdlib.h>

#define N 1024

struct CQueue {
  Conn *elems[N];
  size_t cap;
  int head, tail;
  pthread_mutex_t m;
  pthread_cond_t notEmpty, notFull;
};

CQueue *queue_create(void) {
  CQueue *q = malloc(sizeof(CQueue));
  if (q == NULL) {
    return NULL;
  }
  for (int i = 0; i < N; i++) {
    q->elems[i] = NULL;
  }
  q->head = q->tail = 0;
  q->cap = 0;
  if (pthread_mutex_init(&q->m, NULL) != 0) {
    free(q);
    return NULL;
  }
  if (pthread_cond_init(&q->notEmpty, NULL) != 0) {
    pthread_mutex_destroy(&q->m);
    free(q);
    return NULL;
  }
  if (pthread_cond_init(&q->notFull, NULL) != 0) {
    pthread_mutex_destroy(&q->m);
    pthread_cond_destroy(&q->notEmpty);
    free(q);
    return NULL;
  }
  return q;
}

void queue_free(CQueue *q) {
  // Se considera una tabla externa de conexiones que se encarga de cerrarlas
  // todas cuando es necesario Por ello, sólo se libera los elementos creados
  // anteriormente
  pthread_mutex_destroy(&q->m);
  pthread_cond_destroy(&q->notEmpty);
  pthread_cond_destroy(&q->notFull);
  free(q);
  return;
}

void queue_push(CQueue *q, Conn *c) {
  pthread_mutex_lock(&q->m);
  while (q->cap == N) {
    pthread_cond_wait(&q->notFull, &q->m);
  }

  q->elems[q->tail] = c;
  q->tail = (q->tail + 1) % N;
  q->cap++;

  pthread_cond_signal(&q->notEmpty);

  pthread_mutex_unlock(&q->m);
}

Conn *queue_pop(CQueue *q) {
  pthread_mutex_lock(&q->m);

  while (q->cap == 0) {
    pthread_cond_wait(&q->notEmpty, &q->m);
  }

  Conn *c = q->elems[q->head];
  q->head = (q->head + 1) % N;
  q->cap--;

  pthread_cond_signal(&q->notFull);
  pthread_mutex_unlock(&q->m);

  return c;
}

void queue_try_push(CQueue* q, Conn *c) {
  pthread_mutex_lock(&q->m);
  
  if (q->cap == N) {
    pthread_mutex_unlock(&q->m);
    return;
  }

  q->elems[q->tail] = c;
  q->tail = (q->tail + 1) % N;
  q->cap++;

  pthread_cond_signal(&q->notEmpty);

  pthread_mutex_unlock(&q->m);
}

Conn* queue_try_pop(CQueue* q) {
  pthread_mutex_lock(&q->m);
  
  if (q->cap == 0) {
    pthread_mutex_unlock(&q->m);
    return NULL;
  }

  Conn* c = q->elems[q->head];
  q->head = (q->head + 1) % N;
  q->cap--;
  
  pthread_cond_signal(&q->notFull);

  pthread_mutex_unlock(&q->m);

  return c;
}
