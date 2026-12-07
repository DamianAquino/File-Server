#ifndef HEADERS_H
#define HEADERS_H

#include <time.h>
#include <math.h>
#include <stdio.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <dirent.h>
#include <pthread.h>
#include <stdbool.h>
#include <arpa/inet.h>
#include <sys/select.h>
#include <netinet/in.h>

/// Listar carpetas
#include <dirent.h>
#include <sys/stat.h>

#define PORT         50001
#define MAGIC_NUMBER 0x71624345
#define MAX_CLIENTS  4 + 4
#define MAX_URL      256
#define LEN_CHUNK    4096
#define MAX_LOG      512

/// STATE CODE OPERATION
#define SUCCESS  0
#define ERROR   -1
#define TIMEOUT -2

/// DataHeader.status_conn
#define OK           0x00
#define SERVER_ERROR 0x01
#define NOT_FOUND    0x03
#define FORBIDEN     0x04
#define UNAUTHORIZED 0x05

/// STATE CONNECTION
#define CLOSE     0
#define OPEN      1
#define RECEIVING 2
#define SENDING   3

/// TYPE OPERATION
#define DOWNLOAD 1
#define UPLOAD   2
#define LIST     3

typedef enum {
    LOG_INFO,       /// Nivel   0
    LOG_WARNING,    ///         1
    LOG_ERROR,      ///         2
    LOG_DEBUG       ///         3
} LogType;

typedef struct {
    int                fd;
    int                state;
    struct sockaddr_in address;
    pthread_mutex_t    mutex;
}Network_dir;

typedef struct{
    Network_dir list[MAX_CLIENTS];
    int         ce;
    int         ct;
}ConnectionsManager;

typedef struct{
    uint32_t magic_number;
    uint8_t  type;
    uint32_t len_data;
    uint8_t  status_conn;
}__attribute__((__packed__)) DataHeader;

typedef struct{
    Network_dir net_dir;
    DataHeader dataHeader;
} Operation;

typedef struct{
    int fd;
    int state;
    struct sockaddr_in address;
    pthread_mutex_t mutex;
}NetSession;

int   set_cliente      (int, Network_dir*, socklen_t*, ConnectionsManager*);
void  set_fds          (ConnectionsManager*, fd_set*);
void  close_connection (fd_set*, Network_dir*);
void  read_stream      (fd_set*, ConnectionsManager*);
void  handler          (Network_dir*, DataHeader, ConnectionsManager*);
void* upload           (void*);
void* list             (void*);
void* download         (void*);

int   set_root        ();
int   crear_server    (Network_dir*);
void  log_message     (LogType, const char*);

#endif // HEADERS_H
