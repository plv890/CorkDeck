/* The certificate authorities libcurl trusts.
 *
 * libcurl is built with mbedTLS rather than the console's own TLS service:
 * through the service, a connection was judged closed after about every
 * second request and opened again, and the service refused new connections
 * in bursts. mbedTLS has no store of its own, so the launcher carries
 * Mozilla's list (assets/cacert.pem, from curl.se) and puts it on the card,
 * at the path libcurl was configured to read by default. */
#include "net_ca.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#ifdef __SWITCH__
#include <switch.h>
#endif

extern const unsigned char corkdeck_cacert[] __attribute__((weak));
extern const size_t corkdeck_cacert_size __attribute__((weak));

/* Same bytes already there: nothing to write. */
static int same(const char *path, const unsigned char *data, size_t size)
{
    unsigned char block[4096];
    struct stat st;
    size_t done = 0, n;
    FILE *f;
    int equal = 1;

    if (stat( path, &st ) || (size_t)st.st_size != size) return 0;
    if (!(f = fopen( path, "rb" ))) return 0;
    while (equal && done < size && (n = fread( block, 1, sizeof(block), f )) > 0)
    {
        if (n > size - done || memcmp( block, data + done, n )) equal = 0;
        done += n;
    }
    fclose( f );
    return equal && done == size;
}

int corkdeck_ca_install(const char *path)
{
    char temporary[512];
    FILE *f;
    int ok;

    if (!corkdeck_cacert || !&corkdeck_cacert_size || !corkdeck_cacert_size) return 0;
#ifdef __SWITCH__
    /* mbedTLS draws its randomness from the console's CSRNG service and does
     * not notice when the service is closed: it would then get no randomness
     * at all. It is opened here and stays open; should it not open, the list
     * is taken away, so that every HTTPS connection fails rather than run
     * without randomness. */
    {
        static int opened;
        if (!opened && R_SUCCEEDED( csrngInitialize() )) opened = 1;
        if (!opened)
        {
            remove( path );
            return 0;
        }
    }
#endif
    if (same( path, corkdeck_cacert, corkdeck_cacert_size )) return 1;
    if (snprintf( temporary, sizeof(temporary), "%s.new", path ) >= (int)sizeof(temporary)) return 0;
    /* On a fresh card nothing has made the list's folder yet (issue #7). */
    {
        char *slash = strrchr( temporary, '/' );

        if (slash && slash != temporary)
        {
            *slash = 0;
            mkdir( temporary, 0777 );
            *slash = '/';
        }
    }
    if (!(f = fopen( temporary, "wb" ))) return 0;
    ok = fwrite( corkdeck_cacert, 1, corkdeck_cacert_size, f ) == corkdeck_cacert_size;
    if (fclose( f )) ok = 0;
    if (ok)
    {
        remove( path );
        ok = !rename( temporary, path );
    }
    if (!ok) remove( temporary );
    return ok;
}
