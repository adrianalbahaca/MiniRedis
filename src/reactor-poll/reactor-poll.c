#include "reactor-poll/reactor-poll.h"
#include <arpa/inet.h>
#include <netinet/in.h>
#include <stdlib.h>
#include <sys/epoll.h>
#include <sys/eventfd.h>
#include <sys/socket.h>
#include <unistd.h>

#define MAX_EVENTS 10

/**
 * Como valores especiales, el socket de escucha tiene el ID de valor 0, y estos
 * no se cierran sino hasta que se apague todo el servidor
 */

struct Reactor {
  CQueue *cola_entrada;
  CQueue *cola_salida;
  int efd;
  int epfd;
};

uint64_t id = 0;

Reactor *reactor_create(CQueue *cola_entrada, CQueue *cola_salida, int efd) {
  Reactor *r = malloc(sizeof(Reactor));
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

  return r;
}

void reactor_free(Reactor *r) {
  // Se espera que las colas y el eventfd sean cerrados por el main
  close(r->epfd);
  free(r);
  return;
}

void reactor_use(Reactor *r, ConnTable *t, uint16_t port) {
  /**
   * Se crea la conexión de escucha para los otros sockets
   */

  int listensock = socket(AF_INET, SOCK_STREAM | SOCK_NONBLOCK, 0);
  if (listensock < 0) {
    reactor_free(r);
    return;
  }

  int opt = 1;
  if (setsockopt(listensock, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof opt) < 0) {
    reactor_free(r);
    return;
  }

  struct sockaddr_in addr = {.sin_family = AF_INET,
                             .sin_port = htons(port),
                             .sin_addr = {htonl(INADDR_LOOPBACK)}};

  if (bind(listensock, (struct sockaddr *)&addr, sizeof addr) < 0) {
    reactor_free(r);
    return;
  }

  if (listen(listensock, SOMAXCONN) < 0) {
    reactor_free(r);
    return;
  }

  Conn *listenconn = conn_create(listensock, id++);
  if (listenconn == NULL) {
    conn_free(listenconn);
    reactor_free(r);
    return;
  }

  struct epoll_event ev;
  ev.events = EPOLLIN;
  ev.data.fd = listenconn->fd;

  if (epoll_ctl(r->epfd, EPOLL_CTL_ADD, listenconn->fd, &ev) == -1) {
    conn_free(listenconn);
    reactor_free(r);
    return;
  }

  struct epoll_event events[MAX_EVENTS];
  int nfds;
  while (true) {
    nfds = epoll_wait(r->epfd, events, MAX_EVENTS, -1);
    if (nfds == -1) {
      reactor_free(r);
      exit(EXIT_FAILURE);
    }
    for (int n = 0; n < nfds; n++) {
      if (events[n].data.fd == listenconn->fd) {
        /**
         * TODO: Guardar conexiones nuevas en la tabla de conexiones
         */
      }

      else if (events[n].data.fd == r->efd) {
        /**
         * TODO: Descargar la cola de salida y mandar mensajes
         */
      } else {
        /**
         * TODO: Lidiar con mensajes de las conexiones entrantes
         */
      }
    }
  }
}
