#include "headers.h"
//#include "funciones.c"
int main(void)  {
    Network_dir server_dir;
    Network_dir connection_dir;

    if(crear_server(&server_dir))
        return -1;

    if(!set_root())
        return -2;

    ConnectionsManager connections;
    connections.ct = MAX_CLIENTS;

    /// Inicializar estructura
    for(int i = 0; i < MAX_CLIENTS; i ++)
        connections.list[i].fd = CLOSE;

    socklen_t cliente_len = sizeof(connection_dir.address);
    fd_set readfds;

    while(1)
    {
        FD_ZERO(&readfds);
        FD_SET(server_dir.fd, &readfds);
        set_fds(&connections, &readfds);
        select(MAX_CLIENTS, &readfds, NULL, NULL, NULL);

        // Verifica si se recibio una conexion o un cliente envio datos
        if(FD_ISSET(server_dir.fd, &readfds))
            set_cliente(server_dir.fd, &connection_dir, &cliente_len, &connections);

        else
            read_stream(&readfds, &connections);
    }

    close(server_dir.fd);
    return 0;
}
