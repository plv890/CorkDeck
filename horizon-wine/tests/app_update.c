/* Exercise the production metadata, digest, extraction and swap with a local
 * release ZIP in an isolated working directory. No network or real SD. */
#include <assert.h>
#include <openssl/sha.h>
#include "../source/dxvk_releases.c"

void wine_nx_runtime_trace( const char *msg ) { (void)msg; }
void sha256CalculateHash( void *dst, const void *src, size_t size ) { SHA256( src, size, dst ); }

static enum dxvk_result local_zip( const char *url, size_t limit, struct buffer *body,
                                   dxvk_progress_callback callback, void *ctx )
{
    FILE *f;
    assert( !strcmp( url, "https://github.com/plv890/CorkDeck/releases/download/v999.9a/CorkDeck-999.9a.zip" ) );
    assert( !callback( ctx, DXVK_PROGRESS_DOWNLOAD, 0, limit ) );
    assert( (f = fopen( "release.zip", "rb" )) );
    body->data = malloc( limit );
    body->size = fread( body->data, 1, limit, f );
    fclose( f );
    return DXVK_OK;
}

#define UPDATE_ROOT "./"
#define http_get local_zip
#include "../source/app_update.inc"

int main( int argc, char **argv )
{
    char json[1024];
    assert( argc == 4 );
    assert( version_key( "0.5" ) < version_key( "0.5a" ) );
    assert( version_key( "0.5b" ) < version_key( "0.5c" ) );
    assert( version_key( "0.9z" ) < version_key( "0.10" ) );
    assert( version_key( "0.5-rc" ) == -1 && version_key( "1.0/.." ) == -1 );
    snprintf( json, sizeof(json), "{\"draft\":false,\"prerelease\":false,\"tag_name\":\"v999.9a\","
              "\"assets\":[{\"name\":\"CorkDeck-999.9a.zip\",\"size\":%s,\"digest\":\"sha256:%s\"}]}", argv[1], argv[2] );
    assert( prepare_release( json, strlen(json) ) == atoi( argv[3] ) );
    if (atoi( argv[3] ) == 1)
    {
        assert( !remove( UPDATE_NRO ".corkdeck-new" ) );
        assert( !corkdeck_finish_update( 1 ) );
        struct stat st;
        assert( !stat( UPDATE_NRO, &st ) && st.st_size == 3 );
        assert( !stat( UPDATE_DLL, &st ) && st.st_size == 3 );
        assert( prepare_release( json, strlen(json) ) == 1 );
        assert( corkdeck_finish_update( 1 ) );
    }
    return 0;
}
