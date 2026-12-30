#include "reactor-poll/reactor-poll.h"
#include <sys/epoll.h>
#include <sys/socket.h>
#include <sys/eventfd.h>
#include <stdlib.h>
#include <unistd.h>

#define MAX_EVENTS 10

/** 
 * Como valores especiales, el socket de escucha tiene el ID de valor 0, y estos no se cierran sino hasta que se apague todo el servidor
 */

struct Reactor {
  CQueue* cola_entrada;
  CQueue* cola_salida;
  int efd;
  int epfd;
};

Reactor* reactor_create(CQueue* cola_entrada, CQueue* cola_salida, int efd) {
  Reactor* r = malloc(sizeof(Reactor));
  if (r == NULL) {
    return NULL;
  }
  r->cola_entrada = cola_entrada;
  r->cola_salida = cola_salida;
  r->efd = efd;
  
  int epfd;
  if ((epfd = epoll_create1(0)) == -1) {
    free(r);
    return NULL;
  }
  r->epfd = epfd;

  struct epoll_event ev;
  ev.data.fd = efd;
  ev.events = EPOLLIN;

  if (epoll_ctl(epfd, EPOLL_CTL_ADD, efd, &ev) == -1) {
    close(r->epfd);
    free(r);
    return NULL;
  }
  
  /** 
   * TODO: Crear la conexión de escucha y pedir registro de la misma en epoll
   */
  return r;
}

void reactor_use(Reactor* r) {
  struct epoll_event events[MAX_EVENTS];
  int nfds;
  while(true) {
    nfds = epoll_wait(r->epfd, events, MAX_EVENTS, -1);
    if (nfds == -1) {
      exit(EXIT_FAILURE);
    }
    for (int n = 0; n < nfds; n++) {
      
    }
  }
}
