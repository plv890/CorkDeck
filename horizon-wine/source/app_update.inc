/* Included by dxvk_releases.c to share the bounded HTTPS client, GitHub
 * JSON helpers and SHA-256 verification. Only fixed package paths are read. */
#include <minizip/unzip.h>
#include <time.h>
#include "app/app_version.h"

#define UPDATE_API "https://api.github.com/repos/plv890/CorkDeck/releases/latest"
#define UPDATE_LIMIT (48u * 1024u * 1024u)
#define UPDATE_NRO "wine-nx-runtime.nro"
#define UPDATE_DLL "drive_c/windows/syswow64/dinput8.dll"
#ifndef UPDATE_ROOT
#define UPDATE_ROOT "sdmc:/switch/wine/"
#endif
#define UPDATE_ZIP UPDATE_ROOT "corkdeck/update.zip"
#define UPDATE_CHECK UPDATE_ROOT "corkdeck/last-check"

static int update_cancelled, update_ready;
static char update_version[32];

/* A numeric major.minor followed by an optional patch letter. */
static int version_key( const char *p )
{
    int major = 0, minor = 0, patch = 0;
    if (!isdigit( (unsigned char)*p )) return -1;
    while (isdigit( (unsigned char)*p ))
        if ((major = major * 10 + *p++ - '0') > 999) return -1;
    if (*p++ != '.' || !isdigit( (unsigned char)*p )) return -1;
    while (isdigit( (unsigned char)*p ))
        if ((minor = minor * 10 + *p++ - '0') > 999) return -1;
    if (*p >= 'a' && *p <= 'z') patch = *p++ - 'a' + 1;
    return *p ? -1 : (major * 1000 + minor) * 27 + patch;
}

static int update_progress( void *ctx, enum dxvk_progress_stage stage,
                            unsigned long long done, unsigned long long total )
{
    (void)ctx; (void)stage; (void)done; (void)total;
    return __atomic_load_n( &update_cancelled, __ATOMIC_RELAXED );
}

static int extract_update( unzFile zip, const char *entry, const char *path, size_t limit, int nro )
{
    unsigned char block[32768];
    unz_file_info64 info;
    size_t written = 0;
    int count, ok = 0;
    FILE *file;

    if (unzLocateFile( zip, entry, 1 ) != UNZ_OK ||
        unzGetCurrentFileInfo64( zip, &info, NULL, 0, NULL, 0, NULL, 0 ) != UNZ_OK ||
        info.uncompressed_size < 64 || info.uncompressed_size > limit ||
        unzOpenCurrentFile( zip ) != UNZ_OK) return 0;
    if ((file = fopen( path, "wb" )))
    {
        while (!__atomic_load_n( &update_cancelled, __ATOMIC_RELAXED ))
        {
            count = unzReadCurrentFile( zip, block, sizeof(block) );
            if (count <= 0) { ok = !count && written == info.uncompressed_size; break; }
            if (!written && (count < 64 || (nro ? memcmp( block + 16, "NRO0", 4 ) : memcmp( block, "MZ", 2 )))) break;
            if ((size_t)count > limit - written || fwrite( block, 1, count, file ) != (size_t)count) break;
            written += count;
        }
        if (fclose( file )) ok = 0;
    }
    return unzCloseCurrentFile( zip ) == UNZ_OK && ok;
}

static void discard_staging(void)
{
    remove( UPDATE_ROOT UPDATE_NRO ".corkdeck-new" );
    remove( UPDATE_ROOT UPDATE_DLL ".corkdeck-new" );
}

static int stage_update( const struct buffer *body )
{
    unzFile zip;
    FILE *file = fopen( UPDATE_ZIP, "wb" );
    int ok;
    if (!file) return 0;
    ok = fwrite( body->data, 1, body->size, file ) == body->size;
    if (fclose( file )) ok = 0;
    if (ok && (zip = unzOpen64( UPDATE_ZIP )))
    {
        ok = extract_update( zip, "switch/wine/" UPDATE_DLL, UPDATE_ROOT UPDATE_DLL ".corkdeck-new", 8u << 20, 0 ) &&
             extract_update( zip, "switch/wine/" UPDATE_NRO, UPDATE_ROOT UPDATE_NRO ".corkdeck-new", 96u << 20, 1 );
        if (unzClose( zip ) != UNZ_OK) ok = 0;
    }
    else ok = 0;
    remove( UPDATE_ZIP );
    if (!ok) discard_staging();
    return ok;
}

static int prepare_release( const char *json, size_t size )
{
    const char *end = json + size, *cursor, *last, *asset, *stop;
    char tag[40], name[96], expected[80], url[256], digest[96];
    int flag;
    unsigned long long bytes;
    struct buffer body;

    if (!json_boolean( json_field( json, end, "draft" ), end, &flag ) || flag ||
        !json_boolean( json_field( json, end, "prerelease" ), end, &flag ) || flag ||
        !json_string( json_field( json, end, "tag_name" ), end, tag, sizeof(tag) ) ||
        tag[0] != 'v' || version_key( tag + 1 ) < 0 || strlen( tag + 1 ) >= sizeof(update_version)) return -1;
    if (version_key( tag + 1 ) <= version_key( CORKDECK_VERSION )) return 0;
    if (!json_array( json, end, "assets", &cursor, &last )) return -1;
    snprintf( expected, sizeof(expected), "CorkDeck-%s.zip", tag + 1 );
    while (next_object( &cursor, last, &asset, &stop ))
    {
        int ok;
        if (!json_string( json_field( asset, stop, "name" ), stop, name, sizeof(name) ) ||
            strcmp( name, expected )) continue;
        if (!json_integer( json_field( asset, stop, "size" ), stop, &bytes ) || !bytes || bytes > UPDATE_LIMIT ||
            !json_string( json_field( asset, stop, "digest" ), stop, digest, sizeof(digest) ) ||
            strncmp( digest, "sha256:", 7 ) || strlen( digest ) != 71) return -1;
        snprintf( url, sizeof(url), "https://github.com/plv890/CorkDeck/releases/download/%s/%s", tag, expected );
        if (http_get( url, bytes, &body, update_progress, NULL ) != DXVK_OK) return -1;
        ok = body.size == bytes && verify_digest( &body, digest + 7 ) && stage_update( &body );
        free( body.data );
        if (!ok) return -1;
        strcpy( update_version, tag + 1 );
        return 1;
    }
    return -1;
}

int corkdeck_check_update( void *unused )
{
    struct buffer json;
    struct stat stamp;
    time_t now = time( NULL );
    int result;
    (void)unused;
    /* Preview builds stay on their own channel. */
    if (version_key( CORKDECK_VERSION ) < 0) return 0;
    if (!stat( UPDATE_CHECK, &stamp ) && now >= stamp.st_mtime && now - stamp.st_mtime < 86400) return 0;
    if (http_get( UPDATE_API, 1024 * 1024, &json, update_progress, NULL ) != DXVK_OK) return 0;
    result = json.size ? prepare_release( (const char *)json.data, json.size ) : -1;
    free( json.data );
    if (result == 1) __atomic_store_n( &update_ready, 1, __ATOMIC_RELEASE );
    else if (!result)
    {
        FILE *stamp_file = fopen( UPDATE_CHECK, "wb" );
        if (stamp_file) fclose( stamp_file );
    }
    else wine_nx_runtime_trace( "[UPDATE] Could not prepare a verified stable release" );
    return 0;
}

const char *corkdeck_pending_update(void)
{
    return __atomic_exchange_n( &update_ready, 0, __ATOMIC_ACQUIRE ) ? update_version : NULL;
}

void corkdeck_stop_update(void)
{
    __atomic_store_n( &update_cancelled, 1, __ATOMIC_RELAXED );
}

/* FAT renames need an unused destination. Keep the old files until both
 * renames succeed, restoring them on a failed install. */
int corkdeck_finish_update( int install )
{
    const char *dll = UPDATE_ROOT UPDATE_DLL, *nro = UPDATE_ROOT UPDATE_NRO;
    int ok = 0;
    if (install && !rename( dll, UPDATE_ROOT UPDATE_DLL ".corkdeck-prev" ))
    {
        if (!rename( UPDATE_ROOT UPDATE_DLL ".corkdeck-new", dll ))
        {
            if (!rename( nro, UPDATE_ROOT UPDATE_NRO ".corkdeck-prev" ))
            {
                if (!rename( UPDATE_ROOT UPDATE_NRO ".corkdeck-new", nro ))
                {
                    remove( UPDATE_ROOT UPDATE_NRO ".corkdeck-prev" );
                    remove( UPDATE_ROOT UPDATE_DLL ".corkdeck-prev" );
                    ok = 1;
                }
                else rename( UPDATE_ROOT UPDATE_NRO ".corkdeck-prev", nro );
            }
            if (!ok) remove( dll );
        }
        if (!ok) rename( UPDATE_ROOT UPDATE_DLL ".corkdeck-prev", dll );
    }
    discard_staging();
    return ok;
}
