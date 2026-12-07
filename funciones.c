#include "headers.h"

static pthread_mutex_t log_mutex = PTHREAD_MUTEX_INITIALIZER;

void log_message(LogType level, const char *mensaje)
{
    const char *niveles[] = {
        "LOG_NFO",
        "LOG_WARNING",
        "LOG_ERROR",
        "LOG_DEBUG"
    };

    if (level < LOG_INFO || level > LOG_DEBUG || mensaje == NULL) {
        return;
    }

    pthread_mutex_lock(&log_mutex);

    FILE *log_file = fopen("../server.log", "a");

    if (log_file == NULL) {
        perror("Error al abrir server.log");
        pthread_mutex_unlock(&log_mutex);
        return;
    }

    time_t ahora = time(NULL);
    struct tm tiempo;

    localtime_r(&ahora, &tiempo);

    char fecha[20];
    strftime(fecha, sizeof(fecha), "%Y-%m-%d %H:%M:%S", &tiempo);

    fprintf(log_file, "[%s] [%s] %s\n", fecha, niveles[level], mensaje);

    fclose(log_file);
    pthread_mutex_unlock(&log_mutex);
}

int set_root()
{
    const char *raiz = "/tmp/file_server";

    /// Cambia la carpets
    if(chdir(raiz) != 0)
        return 1;

    /// Verificar la carpeta actual
    char cwd[2];
    if(getcwd(cwd, sizeof(cwd)) == raiz)
        return 0;
    else
        return 1;
}

int crear_server(Network_dir* server_dir)
{
    int opt = 1;
    server_dir->fd = socket(AF_INET, SOCK_STREAM, 0);
    server_dir->address.sin_family = AF_INET;
    server_dir->address.sin_addr.s_addr = inet_addr("127.0.0.1"); ///address.sin_addr.s_addr = INADDR_ANY;  // Aceptar conexiones de cualquier Interfaz
    server_dir->address.sin_port = htons(PORT);
    setsockopt(server_dir->fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    bind(server_dir->fd, (struct sockaddr *)&server_dir->address, sizeof(server_dir->address));
    listen(server_dir->fd, MAX_CLIENTS);

    char message[128];
    snprintf(message, sizeof(message), "Server start port: %d", PORT);
    log_message(LOG_INFO, message);

    return 0;
}

int set_cliente(int server_fd, Network_dir* net_dir, socklen_t* cliente_len, ConnectionsManager* connections)
{
    if(connections -> ce >= MAX_CLIENTS)
        return 1;

    net_dir -> fd = accept(server_fd, (struct sockaddr *)&net_dir -> address, cliente_len);
    connections -> ce ++;

    int  it = 0;
    bool seteado = false;

    while(!seteado && it < MAX_CLIENTS)
    {
        if(connections -> list[it].fd == CLOSE)
        {
            connections -> list[it] = *net_dir;
            connections -> list[it].state = OPEN;
            seteado = true;
        }
        else { it ++; }
    }
    pthread_mutex_init(&(net_dir -> mutex), NULL);

    /// log
    char message[128];
    char ip[INET_ADDRSTRLEN];
    inet_ntop(AF_INET, &(net_dir -> address.sin_addr), ip, sizeof(ip));
    snprintf(message, sizeof(message), "Connection start: %s : %u", ip, (unsigned int)ntohs(net_dir -> address.sin_port));
    log_message(LOG_INFO, message);

    return 0;
}

void set_fds(ConnectionsManager* connectionsManager, fd_set* readfds)
{
    for(int i = 0; i < connectionsManager -> ce; i++)
        if(connectionsManager -> list[i].state == OPEN)
            FD_SET(connectionsManager -> list[i].fd, readfds);
}

void close_connection(fd_set* readfds, Network_dir* net_dir)
{
    pthread_mutex_lock(&(net_dir -> mutex));
    close(net_dir -> fd);
    FD_CLR(net_dir -> fd, readfds);
    net_dir -> state = CLOSE;
    pthread_mutex_unlock(&(net_dir -> mutex));
}

void read_stream(fd_set* readfds, ConnectionsManager* connections)
{
    DataHeader dataHeader;
    bool encontrado = false;
    int bytesRead;
    int pos = 0;

    while(!encontrado)
    {
        if(connections -> list[pos].state == OPEN)
        {
            if(FD_ISSET(connections -> list[pos].fd, readfds))
            {
                encontrado = true;
                bytesRead  = recv(connections -> list[pos].fd, &dataHeader, sizeof(DataHeader), MSG_WAITALL);

                if(bytesRead <= 0) { close_connection(readfds, &(connections -> list[pos])); }
                if(bytesRead == sizeof(DataHeader))
                {
                    /// Convertir MAGIC NUMBER a formato local
                    dataHeader.magic_number = ntohl(dataHeader.magic_number);

                    if(dataHeader.magic_number != MAGIC_NUMBER)
                    {
                        close_connection(readfds, &(connections -> list[pos]));
                        continue;
                    }
                    handler(&(connections -> list[pos]), dataHeader, connections);
                }
            }
        }
        else { pos ++; }
    }
}

void handler(Network_dir* net_dir, DataHeader dataHeader, ConnectionsManager* connections)
{
    if(net_dir -> state == CLOSE)
    {
        pthread_mutex_lock(&(net_dir -> mutex));
        net_dir -> state = OPEN;
        pthread_mutex_unlock(&(net_dir -> mutex));
    }

    /// Crear estrucura de datos que se pasa al hilo
    pthread_t     thread;
    Operation*    op = malloc(sizeof(Operation));
    op -> net_dir    = *net_dir;
    op -> dataHeader = dataHeader;
    op -> dataHeader.len_data = ntohl(op -> dataHeader.len_data);

    switch(dataHeader.type)
    {
        case DOWNLOAD:
            download((void*)op);
            //if((pthread_create(&thread, NULL, download, (void*)op)) != 0)
              //  log_message(LOG_ERROR, "Err: thread");
            break;
        case UPLOAD:
            upload((void*)op);
            //if((pthread_create(&thread, NULL, upload, (void*)op)) != 0)
              //  log_message(LOG_ERROR, "Err: thread");
            break;
        case LIST:
            list((void*)op);
            //if((pthread_create(&thread, NULL, list, (void*)op)) != 0)
              //  log_message(LOG_ERROR, "Err: thread");
            break;
        default:
            free(op);
            break;
    }
}

void* list(void* args)
{
    Operation* op = (Operation*) args;
    pthread_mutex_lock(&(op -> net_dir.mutex));
    op -> net_dir.state = SENDING;

    int      fd  = op -> net_dir.fd;
    char     log[MAX_LOG];
    char     ip [INET_ADDRSTRLEN];
    uint32_t len_url;

    /// Get IP
    inet_ntop(AF_INET, &(op -> net_dir.address.sin_addr), ip, INET_ADDRSTRLEN);
    /// Leer longitud de URL
    recv(fd, &len_url, sizeof(uint32_t), MSG_WAITALL);
    len_url = ntohl(len_url);
    /// Leer URL
    char* src = malloc(len_url + 1);
    src[len_url] = '\0';
    recv(fd, src, len_url, MSG_WAITALL);

    DataHeader dataHeader = { htonl(MAGIC_NUMBER), LIST, 0, OK};

    DIR *dir = opendir(src);
    if (dir == NULL)
    {
        snprintf(log, MAX_LOG, "NOT FOUNT - %s - FROM %s", src, ip);
        log_message(LOG_ERROR, log);
        dataHeader.status_conn = NOT_FOUND;
        send(fd, &dataHeader, sizeof(DataHeader), 0);
        free(op);
        free(src);
        return (void*) ERROR;
    }

    /// Send ACK
    send(fd, &dataHeader, sizeof(DataHeader), 0);

    size_t capacidad = 256;
    size_t longitud  = 0;
    char*  lista     = malloc(capacidad);
    if (lista == NULL)
    {
        free(op);
        free(src);
        closedir(dir);
        return (void*) ERROR;
    }
    lista[0] = '\0';

    struct dirent* entrada;

    while ((entrada = readdir(dir)) != NULL)
    {
        /// Ignorar "." y ".."
        if (strcmp(entrada->d_name, ".") == 0 || strcmp(entrada->d_name, "..") == 0)
        { continue; }

        size_t len_nombre = strlen(entrada->d_name);

        /// Verificar si cabe el nombre + '\n' + '\0' (2 bytes extra)
        if (longitud + len_nombre + 2 > capacidad)
        {
            capacidad *= 2;
            char *temp = realloc(lista, capacidad);
            if (temp == NULL)
            {
                free(op);
                free(src);
                free(lista);
                closedir(dir);
                return NULL;
            }
            lista = temp;
        }

        /// Copiar el nombre al final y agregar salto de línea
        memcpy(lista + longitud, entrada->d_name, len_nombre);
        longitud += len_nombre;
        lista[longitud] = '\n';
        longitud++;
        lista[longitud] = '\0';
    }

    /// Enviar longitud de la lista
    dataHeader.len_data = strlen(lista);
    send(fd, &dataHeader, sizeof(DataHeader), 0);
    /// Enviar lista
    send(fd, lista, strlen(lista), 0);

    /// Liberar memoria y mutex
    pthread_mutex_unlock(&(op -> net_dir.mutex));
    op -> net_dir.state = OPEN;
    free(op);
    free(src);
    free(lista);
    closedir(dir);

    return (void*) SUCCESS;
}

void* download(void* args)
{
    Operation* op = (Operation*) args;
    pthread_mutex_lock(&(op -> net_dir.mutex));
    op -> net_dir.state = SENDING;

    int      fd  = op -> net_dir.fd;
    char     log[MAX_LOG];
    char     ip [INET_ADDRSTRLEN];
    uint32_t len_url;

    /// Get IP
    inet_ntop(AF_INET, &(op -> net_dir.address.sin_addr), ip, INET_ADDRSTRLEN);
    /// Leer longitud de URL
    recv(fd, &len_url, sizeof(uint32_t), MSG_WAITALL);
    len_url = ntohl(len_url);
    /// Leer URL
    char* src = malloc(len_url + 1);
    src[len_url] = '\0';
    recv(fd, src, len_url, MSG_WAITALL);

    DataHeader dataHeader = { MAGIC_NUMBER, DOWNLOAD, 0, OK};
    FILE* file = fopen(src, "rb");
    if(file == NULL)
    {
        if (errno == ENOENT)
        {
            snprintf(log, MAX_LOG, "NOT FOUNT - %s - FROM %s", src, ip);
            log_message(LOG_ERROR, log);
            dataHeader.status_conn = NOT_FOUND;
            send(fd, &dataHeader, sizeof(DataHeader), 0);
        }
        else if (errno == EACCES)
        {
            snprintf(log, MAX_LOG, "FORBIDEN - %s - FROM %s", src, ip);
            log_message(LOG_ERROR, log);
            dataHeader.status_conn = FORBIDEN;
            send(fd, &dataHeader, sizeof(DataHeader), 0);
        }
        free(op);
        free(src);
        return (void*)ERROR;
    }
    fseek(file, 0, SEEK_END);
    uint32_t tam_file = ftell(file);
    fseek(file, 0, SEEK_SET);

    /// Enviar longitud del recurso
    dataHeader.len_data = htonl(len_url);
    send(fd, &dataHeader, sizeof(DataHeader), 0);

    int  it_read     = tam_file / LEN_CHUNK;
    int  bytes_resto = tam_file % LEN_CHUNK;
    char buffer_chunk[LEN_CHUNK];

    if(it_read > 0)
    {
        for(int i = 0; i < it_read; i ++)
        {
            fread(buffer_chunk, LEN_CHUNK, 1, file);
            send(fd, buffer_chunk, LEN_CHUNK, 0);
        }
    }
    if(bytes_resto > 0)
    {
        fread(buffer_chunk, bytes_resto, 1, file);
        send(fd, buffer_chunk, bytes_resto, 0);
    }
    op -> net_dir.state = OPEN;
    free(op);
    free(src);
    fclose(file);

    return (void*) SUCCESS;
}

void* upload(void* args)
{
    Operation* op = (Operation*) args;
    pthread_mutex_lock(&(op -> net_dir.mutex));
    op -> net_dir.state = RECEIVING;

    int     fd = op -> net_dir.fd;
    int     bytes_receive;
    uint8_t len_url;

    /// Recibir longitud de ruta de archivo
    bytes_receive = recv(fd, &len_url, sizeof(len_url), MSG_WAITALL);

    if(bytes_receive <= 0 || len_url <= 0)
    {
        log_message(LOG_ERROR, "Err: bytes corruptos url net/host.");
        free(op);
        return (void* )ERROR;
    }

    char* url = malloc(len_url + 1);
    if (url == NULL)
    {
        log_message(LOG_ERROR, "Err: asignacion de memoria.");
        free(op);
        return (void*) ERROR;
    }
    url[len_url] = '\0';

    /// Recibir URL destino
    bytes_receive = recv(fd, url, len_url, MSG_WAITALL);

    FILE* file = fopen(url, "wb");
    if(file == NULL)
    {
        if(errno == EACCES)
            log_message(LOG_ERROR, "Err: not have permision to write in this directory.");
        free(op);
        free(url);
        return (void*) ERROR;
    }

    /// Enviar confirmacion
    DataHeader dataHeader = { htonl(MAGIC_NUMBER), UPLOAD, 0, OK };
    send(fd, &dataHeader, sizeof(DataHeader), 0);
    /// Recibir tamaño del recurso
    uint32_t len_file_net, len_file_host;
    bytes_receive = recv(fd, &len_file_net, sizeof(len_file_net), MSG_WAITALL);
    len_file_host = ntohl(len_file_net);

    if(bytes_receive <= 0 || len_file_host < 0)
    {
        log_message(LOG_ERROR, "Err: bytes data net/host.");
        free(op);
        free(url);
        return (void*) ERROR;
    }

    int   it_read     = len_file_host / LEN_CHUNK;
    int   bytes_resto = len_file_host % LEN_CHUNK;
    char buffer_chunk[LEN_CHUNK];
    buffer_chunk[LEN_CHUNK] = '\0';

    /// Si hay mas de un Chunk los itera.
    if(it_read > 0)
    {
        for(int i = 0; i < it_read; i ++)
        {
            recv(fd, buffer_chunk, LEN_CHUNK, 0);
            fwrite(buffer_chunk, LEN_CHUNK, 1, file);
        }
    }
    /// Escribe bytes restante de la division en Chunks
    if(bytes_resto > 0)
    {
        bytes_receive = recv(fd, buffer_chunk, bytes_resto, 0);
        buffer_chunk[bytes_resto] = '\0';
        fwrite(buffer_chunk, 1, bytes_resto, file);
    }

    char log[128];
    snprintf(log, sizeof(log), "upload file %s", url);
    log_message(LOG_INFO, log);

    /// Liberar memoria y mutex
    op -> net_dir.state = OPEN;
    pthread_mutex_unlock(&(op -> net_dir.mutex));
    free(op);
    free(url);
    fclose(file);

    return (void*) SUCCESS;
}



