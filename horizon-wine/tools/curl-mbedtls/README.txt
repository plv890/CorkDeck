Static curl 7.69.1 for Nintendo Switch
=====================================

out/lib/libcurl.a and out/include/curl/ are built for devkitA64 and libnx.
The devkitPro switch-curl 7.69.1-5 patch preserves the Switch socket and
OS adaptations. The sole TLS backend is devkitPro's mbedTLS 2.28.10.
The default CA bundle is sdmc:/switch/wine/corkdeck/cacert.pem. The
application needs a readable PEM bundle at that path for peer verification.

Place out/include before the portlibs include directory. Link
out/lib/libcurl.a followed by -lmbedtls -lmbedx509 -lmbedcrypto -lz -lnx
from the devkitPro installation.

Rebuild from Windows PowerShell
------------------------------

  wsl -d AvatarLab -- sh '/mnt/d/My Personal Fork/source/horizon-wine/tools/curl-mbedtls/run.sh'

run.sh uses the local autorun/switch-dev:cumulative-20261007 Docker image.
Docker mounts the repository read-only and mounts this directory writable.
The download stage caches SHA-256-checked release archives in .build/.
The curl and patch digests come from the vendored PKGBUILD. The build stage
runs with Docker networking disabled. Subsequent runs reuse the checked
archives and rebuild in a fresh temporary work directory. JOBS defaults to 4.

Configuration used in the image
-------------------------------

  . /opt/devkitpro/switchvars.sh
  export LDFLAGS="-specs=$DEVKITPRO/libnx/switch.specs $LDFLAGS"
  ./buildconf
  ./configure --prefix=/opt/devkitpro/portlibs/switch --host=aarch64-none-elf \
      --disable-shared --enable-static --disable-ipv6 --disable-unix-sockets \
      --disable-manual --disable-ntlm-wb --disable-threaded-resolver \
      --without-ssl --without-polar-ssl --without-cyassl --without-wolfssl \
      --with-mbedtls=/opt/devkitpro/portlibs/switch --without-libnx \
      --with-default-ssl-backend=mbedtls \
      --with-ca-bundle=sdmc:/switch/wine/corkdeck/cacert.pem --without-ca-path

Verification in the Docker image
--------------------------------

  aarch64-none-elf-nm out/lib/libcurl.a | grep -c mbedtls_ssl_
  30
  aarch64-none-elf-nm out/lib/libcurl.a | grep -c Curl_ssl_libnx
  0

The generated .build/curl_config.h contains these settings.

  #define USE_MBEDTLS 1
  /* #undef USE_LIBNX */
  #define CURL_DEFAULT_SSL_BACKEND "mbedtls"
  #define CURL_CA_BUNDLE "sdmc:/switch/wine/corkdeck/cacert.pem"
  /* #undef CURL_CA_PATH */

A small program calling curl_version_info() linked successfully as
an AArch64 ELF using the installed headers and archive. The ELF contains
Curl_ssl_mbedtls and the mbedTLS/%u.%u.%u version format. Verification was
limited to build, symbol inspection and cross-linking in Docker.

Entropy on Switch
-----------------

curl's mbedTLS backend seeds its CTR_DRBG through mbedtls_ctr_drbg_seed
with mbedtls_entropy_func (via a mutex wrapper in the threaded branch)
and registers mbedtls_ctr_drbg_random via mbedtls_ssl_conf_rng.

The image's switch-mbedtls 2.28.10-1 headers define
MBEDTLS_ENTROPY_HARDWARE_ALT and MBEDTLS_NO_PLATFORM_ENTROPY.
Disassembly of its libmbedcrypto.a shows mbedtls_hardware_poll calling
libnx csrngGetRandomBytes. The poll reports success regardless of the
CSRNG call's result. The application must check csrngInitialize() before
using libcurl and keep the CSRNG service open until it has finished using
libcurl. The libnx 4.12.0 archive contains no caller of csrngInitialize.

Build issues encountered
------------------------

The Docker image lacks Autoconf, Automake and Libtool. build.sh handles this
by building GNU Autoconf 2.71, Automake 1.16.5 and Libtool 2.4.7 from source
inside the same image. Autoconf emits warnings about obsolete macros in
curl 7.69.1's build files. Its newer macro expansion makes curl's
AC_REQUIRE([AC_RUN_IFELSE]) trigger a runtime test during cross-compilation.
build.sh removes that redundant requirement from the extracted copy while
preserving the actual AC_RUN_IFELSE call and the vendored devkitPro patch.
The image also lacks the optional LDAP, libpsl and IDN dependencies,
so configure builds without those features.
The build-time CA bundle warning is expected because sdmc: is a runtime path.

See NOTICE.txt and COPYING for the upstream source and license notices.
