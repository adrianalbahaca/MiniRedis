#ifndef REACTOR_POLL_H
#define REACTOR_POLL_H

#include "cola-concurrente.h"

typedef struct Reactor Reactor;

Reactor* reactor_create(CQueue* cola_entrada, CQueue* cola_salida, int efd);

void reactor_use(Reactor *r);

#endif
