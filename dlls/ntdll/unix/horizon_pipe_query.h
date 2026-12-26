/* Named pipe queries for the in-process Wine server. LGPL-2.1-or-later. */
#ifndef HORIZON_PIPE_QUERY_H
#define HORIZON_PIPE_QUERY_H

/* Match server/named_pipe.c:pipe_end_peek with Horizon's framed ring in
 * place of Wine's message list. Never consume a length prefix or wake a
 * writer. Both a prefix and the payload may wrap at the end of the ring. */
static unsigned int horizon_pipe_peek( struct horizon_pipe *pipe, unsigned char *output,
                                       unsigned int capacity, unsigned int *written )
{
    unsigned int info[4] = {0}, status = HORIZON_STATUS_SUCCESS;
    size_t pos, bytes, remaining, avail = 0, first = 0, start, count, part;
    if (capacity < sizeof(info)) return HORIZON_STATUS_INFO_LENGTH_MISMATCH;
    if (!pipe) return HORIZON_STATUS_PIPE_DISCONNECTED;
    pthread_mutex_lock( &pipe->mutex );
    if (!pipe->write_open && !pipe->used)
    {
        status = HORIZON_STATUS_PIPE_BROKEN;
        goto done;
    }
    start = pos = pipe->head;
    remaining = pipe->used;
    if (!pipe->messages) avail = remaining;
    else
    {
        bytes = pipe->message_left;
        while (remaining)
        {
            if (!bytes)
            {
                if (remaining < sizeof(uint32_t)) goto malformed;
                for (unsigned int i = 0; i < sizeof(uint32_t); ++i)
                {
                    bytes |= (uint32_t)pipe->buffer[pos] << (8 * i);
                    pos = (pos + 1) % HORIZON_PIPE_BUFFER_SIZE;
                }
                remaining -= sizeof(uint32_t);
            }
            if (bytes > remaining) goto malformed;
            if (!avail) { start = pos; first = bytes; }
            avail += bytes;
            remaining -= bytes;
            pos = (pos + bytes) % HORIZON_PIPE_BUFFER_SIZE;
            bytes = 0;
        }
    }
    info[0] = pipe->write_open ? 3 : 4; /* FILE_PIPE_CONNECTED_STATE or FILE_PIPE_CLOSING_STATE */
    info[1] = avail;
    info[3] = first;
    memcpy( output, info, sizeof(info) );
    count = min( capacity - sizeof(info), pipe->messages ? first : avail );
    part = min( count, HORIZON_PIPE_BUFFER_SIZE - start );
    memcpy( output + sizeof(info), pipe->buffer + start, part );
    memcpy( output + sizeof(info) + part, pipe->buffer, count - part );
    *written = sizeof(info) + count;
    if (pipe->message_reads && count < first) status = HORIZON_STATUS_BUFFER_OVERFLOW;
    goto done;
malformed:
    status = HORIZON_STATUS_INVALID_PIPE_STATE;
done:
    pthread_mutex_unlock( &pipe->mutex );
    return status;
}

/* What NtFsControlFile asks of a duplex pipe. One-way pipes answer none of it. */
static unsigned int horizon_pipe_query_locked( struct horizon_server_object *object, unsigned int code,
                                               const void *input, unsigned int size,
                                               unsigned char *out, unsigned int capacity,
                                               unsigned int *written )
{
    struct horizon_pipe *pipe;
    unsigned int pid;

    *written = 0;
    if (object->type != HORIZON_SERVER_OBJECT_NAMED_PIPE ||
        !(pipe = horizon_pipe_from_fd( object->file_fd )) || !pipe->duplex)
        return HORIZON_STATUS_NOT_IMPLEMENTED;

    switch (code)
    {
    case HORIZON_FSCTL_PIPE_LISTEN:
        if (!(object->pipe_flags & HORIZON_NAMED_PIPE_SERVER_END)) return HORIZON_STATUS_ILLEGAL_FUNCTION;
        /* Waiting for a client would hold this server thread. */
        return object->file_peer_fd == -1 ? HORIZON_STATUS_PIPE_CONNECTED : HORIZON_STATUS_NOT_SUPPORTED;

    case HORIZON_FSCTL_PIPE_GET_CONNECTION_ATTRIBUTE:
        if (size == sizeof("ClientProcessId") && !memcmp( input, "ClientProcessId", size ))
            pid = object->pipe_client_pid;
        else if (size == sizeof("ServerProcessId") && !memcmp( input, "ServerProcessId", size ))
            pid = object->pipe_server_pid;
        else return HORIZON_STATUS_ILLEGAL_FUNCTION;
        if (capacity < sizeof(pid)) return HORIZON_STATUS_INFO_LENGTH_MISMATCH;
        memcpy( out, &pid, sizeof(pid) );
        *written = sizeof(pid);
        return HORIZON_STATUS_SUCCESS;

    case HORIZON_FSCTL_PIPE_PEEK:
        if (!(object->file_access & FILE_READ_DATA)) return HORIZON_STATUS_ACCESS_DENIED;
        if (object->file_peer_fd != -1) return HORIZON_STATUS_INVALID_PIPE_STATE; /* no client yet */
        return horizon_pipe_peek( pipe, out, capacity, written );
    }
    return HORIZON_STATUS_NOT_IMPLEMENTED;
}

#endif /* HORIZON_PIPE_QUERY_H */
