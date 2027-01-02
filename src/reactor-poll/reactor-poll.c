#define _GNU_SOURCE
#include "reactor-poll/reactor-poll.h"
#include "log.h"
#include <arpa/inet.h>
#include <netinet/in.h>
#include <stdlib.h>
#include <sys/epoll.h>
#include <sys/eventfd.h>
#include <sys/socket.h>
#include <unistd.h>

#define MAX_EVENTS 10

typedef enum { RS_OK, RS_FULL, RS_ERROR, RS_CLOSED } ReadSocketStatus;

ReadSocketStatus read_socket(Conn *c) {
  ssize_t n;
  while (true) {
    if (c->readLen == 0) {
      c->readBuf = malloc(sizeof(char) * MAX_BUFF);
      if (c->readBuf == NULL) {
        LOG(LOG_WARN, "Error en malloc(readBuf)");
        return RS_ERROR;
      }
      c->readCap = MAX_BUFF;
    }

    if (c->readLen == c->readCap)
      // Buffer lleno. Necesario redimensionar
      return RS_FULL;

    n = read(c->fd, c->readBuf += c->readLen, c->readCap - c->readLen);

    if (n > 0) {
      // Se leyó contenido. Se repite el ciclo
      c->readLen += n;
      continue;
    }

    if (n == 0) {
      // Se cerró el cliente
      return RS_CLOSED;
    }

    if (errno == EINTR)
      // Reintentar
      continue;
    if (errno == EAGAIN || errno == EWOULDBLOCK)
      // Se leyó todo el contenido
      return RS_OK;

    // Ocurrió un error
    return RS_ERROR;
  }
}

int create_listen_socket(uint16_t port) {

  int listensock = socket(AF_INET, SOCK_STREAM | SOCK_NONBLOCK, 0);
  if (listensock < 0) {
    LOG_ERRNO("socket");
    return -1;
  }

  int opt = 1;
  if (setsockopt(listensock, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof opt) < 0) {
    LOG_ERRNO("setsockopt(SO_REUSEADDR)");
    return -1;
  }

  struct sockaddr_in addr = {.sin_family = AF_INET,
                             .sin_port = htons(port),
                             .sin_addr = {htonl(INADDR_LOOPBACK)}};

  if (bind(listensock, (struct sockaddr *)&addr, sizeof addr) < 0) {
    LOG_ERRNO("bind");
    return -1;
  }

  if (listen(listensock, SOMAXCONN) < 0) {
    LOG_ERRNO("listen");
    return -1;
  }

  return listensock;
}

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
    LOG(LOG_ERROR, "malloc");
    return NULL;
  }
  r->cola_entrada = cola_entrada;
  r->cola_salida = cola_salida;
  r->efd = efd;

  int epfd;
  if ((epfd = epoll_create1(0)) == -1) {
    LOG_ERRNO("epoll_create1");
    free(r);
    return NULL;
  }
  r->epfd = epfd;

  struct epoll_event ev;
  ev.data.fd = efd;
  ev.events = EPOLLIN;

  if (epoll_ctl(epfd, EPOLL_CTL_ADD, efd, &ev) == -1) {
    LOG_ERRNO("epoll_ctl(EPOLL_CTL_ADD, efd)");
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
  int listensock = create_listen_socket(port);
  if (listensock < 0) {
    reactor_free(r);
    exit(EXIT_FAILURE);
  }

  Conn *listenconn = conn_create(listensock, id++);
  if (listenconn == NULL) {
    conn_free(listenconn);
    reactor_free(r);
    exit(EXIT_FAILURE);
  }

  struct epoll_event ev;
  ev.events = EPOLLIN;
  ev.data.fd = listenconn->fd;

  if (epoll_ctl(r->epfd, EPOLL_CTL_ADD, listenconn->fd, &ev) == -1) {
    LOG_ERRNO("epoll_ctl(ADD, listenconn->fd)");
    conn_free(listenconn);
    reactor_free(r);
    exit(EXIT_FAILURE);
  }

  struct epoll_event events[MAX_EVENTS];
  int nfds;
  while (true) {
    nfds = epoll_wait(r->epfd, events, MAX_EVENTS, -1);
    if (nfds == -1) {
      if (errno == EINTR)
        continue;
      LOG_ERRNO("epoll_wait");
      conn_table_free(t);
      conn_free(listenconn);
      reactor_free(r);
      return;
    }
    for (int n = 0; n < nfds; n++) {

      if (events[n].data.fd == listenconn->fd) {
        int newsock;
        Conn *newconn;

        while (true) {
          newsock =
              accept4(listenconn->fd, NULL, NULL, SOCK_NONBLOCK | SOCK_CLOEXEC);
          if (newsock < 0) {
            if (errno == EAGAIN || errno == EWOULDBLOCK)
              break;
            else if (errno == EINTR || errno == ECONNABORTED)
              continue;
            LOG_ERRNO("accept4(listenconn->fd)");
            conn_free(listenconn);
            reactor_free(r);
            return;
          }

          newconn = conn_create(newsock, id++);
          if (newconn == NULL) {
            conn_free(listenconn);
            close(listensock);
            reactor_free(r);
            return;
          }

          conn_table_insert(t, newconn);

          ev.events = EPOLLIN | EPOLLONESHOT;
          ev.data.fd = newconn->fd;

          if (epoll_ctl(r->epfd, EPOLL_CTL_ADD, newconn->fd, &ev) == -1) {
            if (errno == ENOMEM || errno == ENOSPC) {
              // No hay recursos. Se pierde la conexión
              LOG_ERRNO("epoll_ctl(ADD, newconn->fd)");
              conn_free(newconn);
            }
            conn_table_free(t);
            conn_free(listenconn);
            reactor_free(r);
            exit(EXIT_FAILURE);
          }
        }
      }

      else if (events[n].data.fd == r->efd) {
        /**
         * TODO: Descargar la cola de salida y mandar mensajes
         */
      } else {
        Conn *readconn = conn_table_search(t, events[n].data.fd);
        if (readconn == NULL) {
          // Conexión no registrada. Se habrá cerrado
          LOG(LOG_WARN, "La conexión no está más en la tabla");
          continue;
        }
        ReadSocketStatus status;
        status = read_socket(readconn);
        switch (status) {
        case RS_OK:
          // Se leyó lo recibido por el socket
          /**
           * TODO: Procesar el mensaje y el comando dado
           */
          break;
        case RS_CLOSED:
          // El cliente cerró la conexión. Por ahora, se va a cerrar el socket
          // inmediatamente
          if (epoll_ctl(r->epfd, EPOLL_CTL_DEL, readconn->fd, NULL) == -1) {
            LOG_ERRNO("epoll_ctl(DEL, readconn->fd)");
            conn_table_free(t);
            conn_free(listenconn);
            reactor_free(r);
            exit(EXIT_FAILURE);
          }

          conn_table_remove(t, readconn->fd);
          conn_free(readconn);
          break;
        case RS_ERROR:
          if (errno == ECONNRESET || errno == ETIMEDOUT ||
              errno == EHOSTUNREACH || errno == ENOMEM) {
            // Acá son errores de la conexión. Se cierra y se continúa
            conn_table_remove(t, readconn->fd);
            conn_free(readconn);
          } else {
            // Error de invariante. Algo salió mal
            // Se explota el programa
            LOG(LOG_ERROR, "Error de invariante");
            conn_table_free(t);
            conn_free(listenconn);
            reactor_free(r);
            exit(EXIT_FAILURE);
          }
          break;
        case RS_FULL:
          // No hay espacio en el buffer. Se tiene que guardar e intentar más
          // tarde
          break;
        default:
          break;
        }
      }
    }
  }
}
