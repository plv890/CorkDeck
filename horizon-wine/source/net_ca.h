#ifndef CORKDECK_NET_CA_H
#define CORKDECK_NET_CA_H
/* Where libcurl reads the trusted certificate authorities by default; must
 * match --with-ca-bundle in tools/curl-mbedtls/build.sh. */
#define CORKDECK_CA_BUNDLE "sdmc:/switch/wine/corkdeck/cacert.pem"
/* Writes the carried list there unless the same bytes are already there.
 * 1 when the file is in place. */
int corkdeck_ca_install(const char *path);
#endif
