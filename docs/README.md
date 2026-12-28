# Mini servidor concurrente de base de datos Redix
---
Este servidor hecho en C pone a prueba mi conocimiento sobre manejo de concurrencia, sockets, threads y estructuras con mutexes o semáforos

## Arquitectura general
---
El servidor se compone de varias partes:
- `main-thread`: Contiene las estructuras a compartir entre los threads. Estos serían las colas de mensajes de llegada y de ida y la estructura principal de la base de datos. Cada estructura contiene bloqueos concurrentes.
- `server-poll`: Se encarga de manejar las conexiones entrantes a partir de una conexión universal. Por cada mensaje que llega a través de una conexión, este envía la estructura de conexión a la cola de llegada para que un worker se encarge de manejar los comandos. Cuando llegan conexiones con mensajes procesados en la cola de salida, se encarga de transmitir el mensaje a la conexión deseada para confirmar los cambios
- `worker-thread`: Se encarga de manejar los comandos recibidos por las conexiones. Al recibir una estructura de conexión en la cola de llegada, parsea el mensaje y procesa la solicitud por orden de escritura, para después solicitar el enviar la respuesta al cliente
- `database-redix`: Contiene la estructura principal de la base de datos, separada con ciertas separaciones por zonas a través de semáforos. Este permite comandos básicos similares a Redix

## Comandos de Redix aceptados
---
- `PING`: Devuelve `PONG` para avisar que el servidor está conectado
- `DEL <clave_1 clave_2 ...>`: Elimina los elementos que contengan tal clave
- `EXISTS <clave_1 clave_2>`: Avisa cuáles de las claves existen y cuales no
- `KEYS <<Patrón>>`: Determina que claves tienen un cierto patrón. Acá entra en juego un estilo de algoritmo que tome patrones generales
- `TYPE <clave>`: Determina qué tipo de elemento está asociado a la clave
- `FLUSHALL`: Borrar todos los datos del sistema. Por si acaso, se buscará confirmación
- Las estructuras base a ser aceptadas van a ser las siguientes:
    - Listas: Será implementada como una lista doblemente enlazada
        - `LPUSH <clave> <valor_1 valor_2 ...>`, `RPUSH <clave> <valor_1 valor_2 ...>`: Inserta elementos al principio o final de la lista
        - `LPOP <clave>`, `RPOP <clave>`: Extrae un elemento al principio o final de la lista
        - `LLEN <clave>`: Largo de la lista
        - `LRANGE <clave> <ind_inicio> <ind_final>`: Retorna la lista con el rango dado. Los índice 0 y -1 resp. indican la lista entera
    - Sets: Será implemetado con un AVL
        - `SADD / SREM <clave> <mem_1 mem_2 ...>`: Inserta o elimina un elemento del set
        - `SISMEMBER <clave> <miembro>`: Verifica si un elemento es miembro de un set
        - `SMEMBERS <clave>`: Muestra los elementos de un set
        - `SINTER / SUNION / SDIFF <clave_1 clave_2 ...>`: Calcula la intersección, unión y diferencia resp. entre sets
    - JSON: Será implementado aparte
        - ***TODO***

