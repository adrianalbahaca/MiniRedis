#include "reactor-poll/reactor-poll.h"

int main(void) {
  uint16_t port = 6380;
  ConnTable *t = conn_table_create();
  Reactor* r = reactor_create(NULL, NULL, 0);
  reactor_use(r, t, port);
}
