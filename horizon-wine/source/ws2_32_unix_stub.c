/*
 * Switch-side unixlibs for PE DLLs whose DllMain insists on resolving a
 * unixlib function table via NtQueryVirtualMemory(MemoryWineUnixFuncs).
 *
 * ws2_32's DNS entry points are backed by the libnx resolver (sfdnsres
 * service, IPv4 only); the rest remain STATUS_NOT_IMPLEMENTED until
 * they're wired to libnx or a Switch-portable crypto backend.
 *
 * Each table layout MUST match the corresponding enum unix_funcs in the
 * matching Wine source: ws2_32_private.h, crypt32_private.h, etc.
 */

#include <arpa/inet.h>
#include <errno.h>
#include <netdb.h>
#include <netinet/in.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/socket.h>
#include <unistd.h>

#include "ntstatus.h"
#define WIN32_NO_STATUS
#include "windef.h"
#include "winternl.h"
#include "wine/unixlib.h"

static NTSTATUS stub_not_implemented( void *args )
{
    (void)args;
    return STATUS_NOT_IMPLEMENTED;
}

/* For DllMain process_attach hooks: returning SUCCESS without doing anything
 * is correct for "feature not available". The PE DllMain treats SUCCESS as
 * "subsystem initialized" and proceeds. Failures from later calls fail at
 * the API boundary instead of breaking DllMain. */
static NTSTATUS stub_success( void *args )
{
    (void)args;
    return STATUS_SUCCESS;
}

/* Windows-side types, mirrored from ws2_32 (64-bit PE layout).  The real
 * winsock headers can't be included next to the newlib socket headers. */
struct ws_addrinfo
{
    int   ai_flags;
    int   ai_family;
    int   ai_socktype;
    int   ai_protocol;
    ULONG_PTR ai_addrlen;
    char *ai_canonname;
    void *ai_addr;
    struct ws_addrinfo *ai_next;
};

struct getaddrinfo_params
{
    const char *node;
    const char *service;
    const struct ws_addrinfo *hints;
    struct ws_addrinfo *info;
    unsigned int *size;
};

struct gethostname_params
{
    char *name;
    unsigned int size;
};

struct ws_hostent
{
    char *name;
    char **aliases;
    short family, length;
    char **addresses;
};

struct ws_hostent32
{
    ULONG name, aliases;
    short family, length;
    ULONG addresses;
};

static const char local_hostname[] = "wine-nx";

#define WS_AF_INET 2
#define WS_AF_INET6 23
#define WS_AI_V4MAPPED 0x800
#define WS_ERROR_INSUFFICIENT_BUFFER 122
#define WSAEAFNOSUPPORT     10047
#define WSAHOST_NOT_FOUND   11001
#define WSATRY_AGAIN        11002
#define WSANO_RECOVERY      11003
#define WSA_NOT_ENOUGH_MEMORY 8

static NTSTATUS gai_error_from_unix( int err )
{
    switch (err)
    {
    case EAI_AGAIN:    return WSATRY_AGAIN;
    case EAI_MEMORY:   return WSA_NOT_ENOUGH_MEMORY;
    case EAI_FAMILY:   return WSAEAFNOSUPPORT;
    case EAI_NONAME:   return WSAHOST_NOT_FOUND;
#ifdef EAI_NODATA
    /* a name without addresses of the asked kind: Windows' EAI_NODATA is
     * EAI_NONAME, as dlls/ws2_32/unixlib.c maps it */
    case EAI_NODATA:   return WSAHOST_NOT_FOUND;
#endif
    default:           return WSANO_RECOVERY;
    }
}

/* IPv4-only getaddrinfo through the libnx resolver.  Results are packed
 * into the caller's buffer as [ws_addrinfo][ws sockaddr_in][canonname],
 * mirroring what dlls/ws2_32/unixlib.c produces. */
extern void wine_nx_runtime_trace( const char *msg );

static NTSTATUS wine_nx_getaddrinfo( void *args )
{
    struct getaddrinfo_params *params = args;
    const char *service = params->service;
    struct addrinfo unix_hints = {0};
    struct addrinfo *unix_info, *src;
    char *out, *out_end;
    struct ws_addrinfo *dst, *prev = NULL;
    unsigned int needed_size = 0;
    int ret, want_name, needed_name = 0, mapped = 0;
    unsigned int addr_len = 16, addr_room = 16;
    char trace[256];

    snprintf( trace, sizeof(trace), "[GAI] getaddrinfo node='%s' service='%s' hints_family=%d",
              params->node ? params->node : "(null)", service ? service : "(null)",
              params->hints ? params->hints->ai_family : -1 );
    wine_nx_runtime_trace( trace );

    if (service && !service[0]) service = "0";

    unix_hints.ai_family = AF_INET; /* the resolver is IPv4 only */
    if (params->hints)
    {
        /* The resolver knows IPv4 only. An IPv6 query that accepts IPv4
         * addresses in IPv6 form gets them, as Windows gives them on a network
         * without IPv6; one that does not finds no address, as there. */
        if (params->hints->ai_family == WS_AF_INET6)
        {
            if (!(params->hints->ai_flags & WS_AI_V4MAPPED)) return WSAHOST_NOT_FOUND;
            mapped = 1;
            addr_len = 28;
            addr_room = 32;
        }
        else if (params->hints->ai_family && params->hints->ai_family != WS_AF_INET)
            return WSAEAFNOSUPPORT;
        unix_hints.ai_flags = params->hints->ai_flags & (AI_PASSIVE | AI_CANONNAME | AI_NUMERICHOST);
        unix_hints.ai_socktype = params->hints->ai_socktype; /* 1/2 match */
        unix_hints.ai_protocol = params->hints->ai_protocol > 0 ? params->hints->ai_protocol : 0;
    }

    ret = getaddrinfo( params->node, service, &unix_hints, &unix_info );
    if (ret)
    {
        snprintf( trace, sizeof(trace), "[GAI] libnx getaddrinfo failed ret=%d errno=%d -> wsa=%d",
                  ret, errno, (int)gai_error_from_unix( ret ) );
        wine_nx_runtime_trace( trace );
        return gai_error_from_unix( ret );
    }

    /* libnx names every entry; Windows gives a name only when it is asked
     * for, and then only on the first entry. Callers that find a name they
     * did not ask for may take it for the host to connect to. */
    want_name = params->hints && (params->hints->ai_flags & AI_CANONNAME);
    for (src = unix_info; src; src = src->ai_next)
    {
        if (src->ai_family != AF_INET) continue;
        needed_size += sizeof(struct ws_addrinfo) + addr_room;
        if (want_name && !needed_name && src->ai_canonname)
        {
            needed_size += (strlen( src->ai_canonname ) + 1 + 7) & ~7u;
            needed_name = 1;
        }
    }

    if (!needed_size)
    {
        wine_nx_runtime_trace( "[GAI] resolved but no IPv4 results" );
        freeaddrinfo( unix_info );
        return WSAHOST_NOT_FOUND;
    }

    if (*params->size < needed_size)
    {
        *params->size = needed_size;
        freeaddrinfo( unix_info );
        return WS_ERROR_INSUFFICIENT_BUFFER;
    }

    {
        const struct sockaddr_in *first = (const struct sockaddr_in *)unix_info->ai_addr;
        unsigned int ip = first ? ntohl( first->sin_addr.s_addr ) : 0;
        snprintf( trace, sizeof(trace), "[GAI] resolved: first=%u.%u.%u.%u size=%u",
                  (ip >> 24) & 0xff, (ip >> 16) & 0xff, (ip >> 8) & 0xff, ip & 0xff, needed_size );
        wine_nx_runtime_trace( trace );
    }

    out = (char *)params->info;
    out_end = out + needed_size;
    memset( out, 0, needed_size );

    for (src = unix_info; src; src = src->ai_next)
    {
        const struct sockaddr_in *sa = (const struct sockaddr_in *)src->ai_addr;
        unsigned short family = mapped ? WS_AF_INET6 : WS_AF_INET;
        char *addr;

        if (src->ai_family != AF_INET) continue;

        dst = (struct ws_addrinfo *)out;
        addr = out + sizeof(*dst);

        dst->ai_flags = src->ai_flags;
        dst->ai_family = family;
        if (params->hints)
        {
            dst->ai_socktype = params->hints->ai_socktype;
            dst->ai_protocol = params->hints->ai_protocol;
        }
        else
        {
            dst->ai_socktype = src->ai_socktype;
            dst->ai_protocol = src->ai_protocol;
        }
        dst->ai_addrlen = addr_len;
        dst->ai_addr = addr;
        memcpy( addr, &family, sizeof(family) );
        memcpy( addr + 2, &sa->sin_port, 2 );
        if (mapped)  /* sockaddr_in6: flow info 0, ::ffff:a.b.c.d, scope 0 */
        {
            addr[18] = addr[19] = (char)0xff;
            memcpy( addr + 20, &sa->sin_addr, 4 );
        }
        else memcpy( addr + 4, &sa->sin_addr, 4 );
        out = addr + addr_room;

        if (want_name && !prev && src->ai_canonname)
        {
            size_t len = strlen( src->ai_canonname ) + 1;
            dst->ai_canonname = out;
            memcpy( out, src->ai_canonname, len );
            out += (len + 7) & ~7u;
        }

        if (prev) prev->ai_next = dst;
        prev = dst;
    }
    (void)out_end;

    freeaddrinfo( unix_info );
    return 0;
}

static NTSTATUS wine_nx_gethostname( void *args )
{
    struct gethostname_params *params = args;

    if (params->size < sizeof(local_hostname)) return WS_ERROR_INSUFFICIENT_BUFFER;
    memcpy( params->name, local_hostname, sizeof(local_hostname) );
    return 0;
}

static NTSTATUS get_host_by_name( const char *name, void *buffer, unsigned int *size, BOOL wow64 )
{
    struct sockaddr_in local_address = { .sin_family = AF_INET };
    struct addrinfo local = { .ai_family = AF_INET, .ai_addr = (void *)&local_address };
    struct addrinfo hints = { .ai_family = AF_INET, .ai_socktype = SOCK_STREAM, .ai_flags = AI_CANONNAME };
    struct addrinfo *info, *src;
    const char *canonical = name;
    unsigned int count = 0, i = 0, pointer_size = wow64 ? 4 : sizeof(void *), needed;
    char *aliases, *addresses, *data;
    int ret;

    if (!name || !*name || !strcasecmp( name, local_hostname ))
    {
        canonical = local_hostname;
        local_address.sin_addr.s_addr = gethostid();
        /* libnx returns host-order INADDR_LOOPBACK when no network is available. */
        if (local_address.sin_addr.s_addr == INADDR_LOOPBACK || !local_address.sin_addr.s_addr)
            local_address.sin_addr.s_addr = htonl( INADDR_LOOPBACK );
        info = &local;
    }
    else if ((ret = getaddrinfo( name, NULL, &hints, &info ))) return gai_error_from_unix( ret );

    for (src = info; src; src = src->ai_next)
    {
        if (src->ai_family != AF_INET || !src->ai_addr) continue;
        if (src->ai_canonname) canonical = src->ai_canonname;
        count++;
    }
    if (!count) ret = WSAHOST_NOT_FOUND;
    else
    {
        needed = (wow64 ? sizeof(struct ws_hostent32) : sizeof(struct ws_hostent))
                 + (count + 2) * pointer_size + count * 4 + strlen(canonical) + 1;
        if (*size < needed)
        {
            *size = needed;
            ret = WS_ERROR_INSUFFICIENT_BUFFER;
        }
        else
        {
            memset( buffer, 0, needed );
            aliases = (char *)buffer + (wow64 ? sizeof(struct ws_hostent32) : sizeof(struct ws_hostent));
            addresses = aliases + pointer_size;
            data = addresses + (count + 1) * pointer_size;
            for (src = info; src; src = src->ai_next)
            {
                if (src->ai_family != AF_INET || !src->ai_addr) continue;
                if (wow64) ((ULONG *)addresses)[i++] = PtrToUlong( data );
                else ((char **)addresses)[i++] = data;
                memcpy( data, &((struct sockaddr_in *)src->ai_addr)->sin_addr, 4 );
                data += 4;
            }
            strcpy( data, canonical );
            if (wow64)
            {
                struct ws_hostent32 *host = buffer;
                host->name = PtrToUlong( data );
                host->aliases = PtrToUlong( aliases );
                host->addresses = PtrToUlong( addresses );
                host->family = WS_AF_INET;
                host->length = 4;
            }
            else
            {
                struct ws_hostent *host = buffer;
                host->name = data;
                host->aliases = (char **)aliases;
                host->addresses = (char **)addresses;
                host->family = WS_AF_INET;
                host->length = 4;
            }
            ret = 0;
        }
    }
    if (info != &local) freeaddrinfo( info );
    return ret;
}

static NTSTATUS wine_nx_gethostbyname( void *args )
{
    const struct { const char *name; void *host; unsigned int *size; } *params = args;
    return get_host_by_name( params->name, params->host, params->size, FALSE );
}

/* 32-bit programs: the same lookup, packed in the 32-bit layout, as
 * dlls/ws2_32/unixlib.c's wow64_unix_getaddrinfo does. Without it a 32-bit
 * program that resolves names with getaddrinfo never reaches the network. */
struct ws_addrinfo32
{
    int   ai_flags;
    int   ai_family;
    int   ai_socktype;
    int   ai_protocol;
    ULONG ai_addrlen;
    ULONG ai_canonname;
    ULONG ai_addr;
    ULONG ai_next;
};

static NTSTATUS wine_nx_wow64_getaddrinfo( void *args )
{
    const struct { ULONG node, service, hints, info, size; } *params32 = args;
    unsigned int *size32 = ULongToPtr( params32->size ), size = *size32 * 2 + 256, needed = 0;
    struct ws_addrinfo hints, *info, *src;
    struct ws_addrinfo32 *dst, *prev = NULL;
    struct getaddrinfo_params params;
    NTSTATUS status;
    char *next;

    params.node = ULongToPtr( params32->node );
    params.service = ULongToPtr( params32->service );
    params.hints = NULL;
    if (params32->hints)
    {
        const struct ws_addrinfo32 *hints32 = ULongToPtr( params32->hints );
        memset( &hints, 0, sizeof(hints) );
        hints.ai_flags = hints32->ai_flags;
        hints.ai_family = hints32->ai_family;
        hints.ai_socktype = hints32->ai_socktype;
        hints.ai_protocol = hints32->ai_protocol;
        params.hints = &hints;
    }
    for (;;)
    {
        if (!(info = malloc( size ))) return WSA_NOT_ENOUGH_MEMORY;
        params.info = info;
        params.size = &size;
        status = wine_nx_getaddrinfo( &params );
        if (status != WS_ERROR_INSUFFICIENT_BUFFER) break;
        free( info );
    }
    if (status) { free( info ); return status; }
    for (src = info; src; src = src->ai_next)
    {
        needed += sizeof(*dst) + src->ai_addrlen;
        if (src->ai_canonname) needed += (strlen( src->ai_canonname ) + 1 + 3) & ~3u; /* keep entries aligned */
    }
    if (*size32 < needed)
    {
        *size32 = needed;
        free( info );
        return WS_ERROR_INSUFFICIENT_BUFFER;
    }
    dst = ULongToPtr( params32->info );
    memset( dst, 0, needed );
    for (src = info; src; src = src->ai_next)
    {
        next = (char *)(dst + 1);
        dst->ai_flags = src->ai_flags;
        dst->ai_family = src->ai_family;
        dst->ai_socktype = src->ai_socktype;
        dst->ai_protocol = src->ai_protocol;
        if (src->ai_canonname)
        {
            dst->ai_canonname = PtrToUlong( next );
            strcpy( next, src->ai_canonname );
            next += (strlen( next ) + 1 + 3) & ~3u;
        }
        dst->ai_addrlen = src->ai_addrlen;
        dst->ai_addr = PtrToUlong( next );
        memcpy( next, src->ai_addr, src->ai_addrlen );
        next += src->ai_addrlen;
        if (prev) prev->ai_next = PtrToUlong( dst );
        prev = dst;
        dst = (struct ws_addrinfo32 *)next;
    }
    free( info );
    return 0;
}

static NTSTATUS wine_nx_wow64_gethostbyname( void *args )
{
    const struct { ULONG name, host, size; } *params = args;
    return get_host_by_name( ULongToPtr(params->name), ULongToPtr(params->host), ULongToPtr(params->size), TRUE );
}

static NTSTATUS wine_nx_wow64_gethostname( void *args )
{
    const struct { ULONG name; unsigned int size; } *params32 = args;
    struct gethostname_params params = { ULongToPtr(params32->name), params32->size };
    return wine_nx_gethostname( &params );
}

/* ws2_32: 5 DNS / hostname helpers. Layout: ws_unix_funcs in
 * dlls/ws2_32/ws2_32_private.h. */
const unixlib_entry_t wine_nx_ws2_32_unix_funcs[] =
{
    wine_nx_getaddrinfo,   /* unix_getaddrinfo */
    stub_not_implemented,  /* unix_gethostbyaddr */
    wine_nx_gethostbyname,  /* unix_gethostbyname */
    wine_nx_gethostname,   /* unix_gethostname */
    stub_not_implemented,  /* unix_getnameinfo */
};

const unixlib_entry_t wine_nx_ws2_32_wow64_unix_funcs[5] =
{
    wine_nx_wow64_getaddrinfo, /* unix_getaddrinfo */
    stub_not_implemented,  /* unix_gethostbyaddr */
    wine_nx_wow64_gethostbyname, /* unix_gethostbyname */
    wine_nx_wow64_gethostname,  /* unix_gethostname */
    stub_not_implemented,  /* unix_getnameinfo */
};

/* The x86 unix call gate calls these tables only below their sizes. */
const unsigned int wine_nx_ws2_32_wow64_unix_count = ARRAY_SIZE(wine_nx_ws2_32_wow64_unix_funcs);

/* crypt32's trusted roots. On a desktop, Wine fills the Root store from the
 * system's certificate bundle (dlls/crypt32/unixlib.c, enum_root_certs); the
 * console has none, so the store held only the few Microsoft roots crypt32
 * adds itself, and every program that checks a server's certificate through
 * CryptoAPI (CertGetCertificateChain) failed its HTTPS connections. The roots
 * come from the Mozilla list the runtime carries for libcurl (net_ca.c), one
 * DER certificate per call, as on a desktop: each call hands out the next one
 * and the list is given out once per process. */
extern const unsigned char corkdeck_cacert[] __attribute__((weak));
extern const size_t corkdeck_cacert_size __attribute__((weak));

struct enum_root_certs_params
{
    void  *buffer;
    DWORD  size;
    DWORD *needed;
};

static size_t root_cert_pos;

static int base64_value( unsigned char c )
{
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    if (c == '+') return 62;
    if (c == '/') return 63;
    return -1;
}

/* The next certificate of the list from *pos, decoded into der (or only
 * measured when der is NULL); *end is where the one after it starts. */
static size_t next_root_cert( size_t pos, unsigned char *der, size_t *end )
{
    static const char begin_mark[] = "-----BEGIN CERTIFICATE-----";
    static const char end_mark[] = "-----END CERTIFICATE-----";
    const char *text = (const char *)corkdeck_cacert, *limit = text + corkdeck_cacert_size, *p, *q;
    unsigned int bits = 0, value = 0;
    size_t len = 0;
    int v;

    for (p = text + pos; p + sizeof(begin_mark) - 1 <= limit; p++)
        if (!memcmp( p, begin_mark, sizeof(begin_mark) - 1 )) break;
    if (p + sizeof(begin_mark) - 1 > limit) return 0;
    p += sizeof(begin_mark) - 1;
    for (q = p; q + sizeof(end_mark) - 1 <= limit; q++)
        if (!memcmp( q, end_mark, sizeof(end_mark) - 1 )) break;
    if (q + sizeof(end_mark) - 1 > limit) return 0;
    for (; p < q; p++)
    {
        if ((v = base64_value( (unsigned char)*p )) < 0) continue;  /* line ends, padding */
        value = (value << 6) | (unsigned int)v;
        if ((bits += 6) >= 8)
        {
            bits -= 8;
            if (der) der[len] = (unsigned char)(value >> bits);
            len++;
        }
    }
    *end = (size_t)(q + sizeof(end_mark) - 1 - text);
    return len;
}

static NTSTATUS crypt32_enum_root_certs( void *args )
{
    struct enum_root_certs_params *params = args;
    size_t len, end;

    if (!corkdeck_cacert || !&corkdeck_cacert_size) return STATUS_NO_MORE_ENTRIES;
    for (;;)
    {
        if (!(len = next_root_cert( root_cert_pos, NULL, &end ))) return STATUS_NO_MORE_ENTRIES;
        if (len < 32) { root_cert_pos = end; continue; }  /* not a certificate */
        break;
    }
    *params->needed = (DWORD)len;
    if (len <= params->size)
    {
        next_root_cert( root_cert_pos, params->buffer, &end );
        root_cert_pos = end;
    }
    return STATUS_SUCCESS;
}

static NTSTATUS crypt32_wow64_enum_root_certs( void *args )
{
    const struct { ULONG buffer; DWORD size; ULONG needed; } *params32 = args;
    struct enum_root_certs_params params =
    {
        ULongToPtr( params32->buffer ), params32->size, ULongToPtr( params32->needed )
    };
    return crypt32_enum_root_certs( &params );
}

/* crypt32: enum unix_funcs in
 * dlls/crypt32/crypt32_private.h. process_attach must succeed for DllMain
 * to complete (it does global setup). The rest can fail until we have a
 * crypto backend. */
const unixlib_entry_t wine_nx_crypt32_unix_funcs[] =
{
    stub_success,          /* unix_process_attach */
    stub_success,          /* unix_process_detach */
    stub_not_implemented,  /* unix_open_cert_store */
    stub_not_implemented,  /* unix_import_store_key */
    stub_not_implemented,  /* unix_import_store_cert */
    stub_not_implemented,  /* unix_close_cert_store */
    crypt32_enum_root_certs, /* unix_enum_root_certs */
    stub_not_implemented,  /* unix_export_cert_store */
};

/* The same for the 32-bit crypt32 a WoW64 program loads. Its DllMain returns
 * FALSE when the unix side is missing (dlls/crypt32/main.c), and a failed
 * DllMain of a statically imported DLL ends the process before it starts:
 * Quake III Arena imports crypt32 and stopped with c0000142. */
const unixlib_entry_t wine_nx_crypt32_wow64_unix_funcs[8] =
{
    stub_success,          /* unix_process_attach */
    stub_success,          /* unix_process_detach */
    stub_not_implemented,  /* unix_open_cert_store */
    stub_not_implemented,  /* unix_import_store_key */
    stub_not_implemented,  /* unix_import_store_cert */
    stub_not_implemented,  /* unix_close_cert_store */
    crypt32_wow64_enum_root_certs, /* unix_enum_root_certs */
    stub_not_implemented,  /* unix_export_cert_store */
};

const unsigned int wine_nx_crypt32_wow64_unix_count = ARRAY_SIZE(wine_nx_crypt32_wow64_unix_funcs);
