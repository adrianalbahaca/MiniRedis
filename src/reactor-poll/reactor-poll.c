#define _GNU_SOURCE
#include "reactor-poll/reactor-poll.h"
#include "log.h"
#include <arpa/inet.h>
#include <netinet/in.h>
#include <stdio.h>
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

    if (c->readLen == c->readCap) {
      LOG(LOG_INFO, "Buffer lleno");
      return RS_FULL;
    }
    // Buffer lleno. Necesario redimensionar

    n = read(c->fd, c->readBuf + c->readLen, c->readCap - c->readLen);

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
      LOG(LOG_DEBUG, "Contenido leído");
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

uint64_t id = 1;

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
  ev.data.u64 = 0;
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
  ev.data.u64 = listenconn->id;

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

      if (events[n].data.u64 == listenconn->id) {
        LOG(LOG_INFO, "Nueva conexión inminente");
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

          if (!conn_table_insert(t, newconn)) {
            LOG(LOG_DEBUG, "No se insertó en la tabla");
          }

          ev.events = EPOLLIN | EPOLLONESHOT;
          ev.data.u64 = newconn->id;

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

      else if (events[n].data.u64 == 0) {
        LOG(LOG_INFO, "Cola de salida llena");
        /**
         * TODO: Descargar la cola de salida y mandar mensajes
         */
      } else {
        LOG(LOG_INFO, "Mensaje inminente de cliente");
        Conn *readconn = conn_table_search(t, events[n].data.u64);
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
          fprintf(stdout, "Msg: %.*s\n", (int)readconn->readLen, readconn->readBuf);
          LOG(LOG_DEBUG, "Estatus de lectura: RS_OK");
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
          LOG(LOG_DEBUG, "Estatus de lectura: RS_CLOSED");
          break;
        case RS_ERROR:
          if (errno == ECONNRESET || errno == ETIMEDOUT ||
              errno == EHOSTUNREACH || errno == ENOMEM) {
            // Acá son errores de la conexión. Se cierra y se continúa
            conn_table_remove(t, readconn->id);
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
          // Buffer lleno. Se expande e inserta de vuelta en epoll para intentar
          // de nuevo

          ev.events = EPOLLIN | EPOLLONESHOT;
          ev.data.u64 = readconn->id;

          if ((readconn->readCap * 2) >= MAX_TOTAL) {
            // El buffer ya es demasiado grande!!. QUE CHUCHAS ESTÁ MANDANDO EL
            // CLIENTE Bombardea la conexión
            if (epoll_ctl(r->epfd, EPOLL_CTL_DEL, readconn->fd, NULL) == -1) {
              LOG_ERRNO("epoll_ctl(DEL, readconn->fd)");
              conn_table_free(t);
              conn_free(listenconn);
              reactor_free(r);
              exit(EXIT_FAILURE);
            }
            conn_table_remove(t, readconn->id);
          } else {
            // Se redimensiona el buffer y mitiga errores si es necesario
            readconn->readCap *= 2;
            if (readconn->readCap > MAX_TOTAL)
              readconn->readCap = MAX_TOTAL;

            char *newspace = realloc(readconn->readBuf, readconn->readCap);
            if (newspace == NULL) {
              // No es posible redimensionar. Intentar más tarde
              if (epoll_ctl(r->epfd, EPOLL_CTL_MOD, readconn->fd, &ev) == -1) {
                LOG_ERRNO("epoll_ctl(MOD, readconn->fd)");
                conn_table_free(t);
                conn_free(listenconn);
                reactor_free(r);
                exit(EXIT_FAILURE);
              }
            }
            readconn->readBuf = newspace;

            if (epoll_ctl(r->epfd, EPOLL_CTL_MOD, readconn->fd, &ev) == -1) {
              LOG_ERRNO("epoll_ctl(MOD, readconn->fd)");
              conn_table_free(t);
              conn_free(listenconn);
              reactor_free(r);
              exit(EXIT_FAILURE);
            }
          }
          LOG(LOG_DEBUG, "Estatus de lectura: RS_FULL");
          break;
        default:
          break;
        }
      }
    }
  }
}
