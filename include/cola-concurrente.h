#ifndef COLA_CONCURRENTE_H
#define COLA_CONCURRENTE_H

/**
 * Estructura principal de la cola concurrente
 */

#include "conns.h"

typedef struct CQueue CQueue;

CQueue *queue_create(void);

void queue_free(CQueue *q);

void queue_push(CQueue *q, Conn *c);

Conn *queue_pop(CQueue *q);

void queue_try_push(CQueue *q, Conn *c);

Conn *queue_try_pop(CQueue *q);

#endif
