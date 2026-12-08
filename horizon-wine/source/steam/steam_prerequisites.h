#ifndef AUTORUN_STEAM_PREREQUISITES_H
#define AUTORUN_STEAM_PREREQUISITES_H
#include <stdint.h>
/* Deliberately separate from game installation and the execution runtime. */
/* The third package is not Microsoft's and has no architecture: Valve's client libraries. */
enum steam_prereq_arch { STEAM_PREREQ_X86, STEAM_PREREQ_X64, STEAM_PREREQ_STEAM_CLIENT, STEAM_PREREQ_STEAM_ENGINE };
enum steam_prereq_error { STEAM_PREREQ_FILESYSTEM=3401, STEAM_PREREQ_NETWORK,
    STEAM_PREREQ_INTEGRITY, STEAM_PREREQ_SPACE, STEAM_PREREQ_CANCELLED,
    STEAM_PREREQ_PATH, STEAM_PREREQ_PROBE_MISSING, STEAM_PREREQ_BUSY };
enum steam_prereq_need { STEAM_PREREQ_VC14=1, STEAM_PREREQ_LEGACY_VC=2,
    STEAM_PREREQ_DX_HELPERS=4, STEAM_PREREQ_DOTNET=8, STEAM_PREREQ_CUSTOM=16,
    STEAM_PREREQ_STEAMWORKS=32 };
struct steam_prereq_catalog { const char *name,*file,*url,*sha256; uint64_t size; unsigned int machine; };
const struct steam_prereq_catalog *steam_prereq_catalog(unsigned int arch);
struct steam_prereq_requirements { unsigned int needs,architecture,files,limited,script; };
/* Bounded reads of PE imports and adjacent DLLs. No script commands executed.
 * A zero mask is Unknown, not proof that a game has no dependencies. */
unsigned int steam_prereq_inspect(const char *game,const char *executable,const char *script,
                                 struct steam_prereq_requirements *);
/* What a program's own file imports that is neither beside it nor in the
 * Windows folder of its architecture: what the loader will not find. Returns 0
 * when the file could not be read; a count of 0 is then no answer. */
struct steam_prereq_missing { unsigned int count,vc14,architecture,limited; char names[6][64]; };
int steam_prereq_missing(const char *root,const char *executable,struct steam_prereq_missing *);
/* Whether the automatic installation was already tried for an architecture; mark records that it is. */
int steam_prereq_tried(const char *root,unsigned int arch,int mark);
/* Takes the libraries out of the verified package on the card into the Windows
 * folder of that architecture, without running Microsoft's installer. Only
 * libraries that are not there are written; none is replaced. */
unsigned int steam_prereq_unpack(const char *root,unsigned int arch,unsigned int *added,unsigned int *kept);
struct steam_prereq_progress { uint64_t downloaded,total; unsigned int error,http,transport; };
struct steam_prereq_callbacks { void *context; int (*cancel)(void *);
    void (*progress)(void *,const struct steam_prereq_progress *); };
/* Fixed Microsoft HTTPS origin, pinned length + SHA256, streaming to private
 * cache. No credentials, redirects, arbitrary URLs or bundled redistributables. */
unsigned int steam_prereq_fetch(const char *root,unsigned int arch,const struct steam_prereq_callbacks *);
int steam_prereq_cached(const char *root,unsigned int arch);
/* One file of a fetched ZIP package, written to target when it has the size
 * and SHA-256 expected; discard removes the package from the card. */
unsigned int steam_prereq_extract(const char *root,unsigned int arch,const char *member,
                                  const char *target,uint64_t size,const char *sha256);
void steam_prereq_discard(const char *root,unsigned int arch);
/* Prepare only provider-owned args and request files. Caller launches returned
 * EXE using the existing launcher. Download completion never marks Installed. */
unsigned int steam_prereq_prepare(const char *root,unsigned int arch,int probe,char out[512]);
/* Current probe result, checked against a fresh request nonce. 0 unknown,
 * 1 detected, 2 missing. The actual game remains compatibility Unknown. */
int steam_prereq_result(const char *root,unsigned int arch);
const char *steam_prereq_error_text(unsigned int);
#endif
