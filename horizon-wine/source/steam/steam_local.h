#ifndef AUTORUN_STEAM_LOCAL_H
#define AUTORUN_STEAM_LOCAL_H
/* Shared local SDK preparation for registered Steam installations. No login,
 * network/client process, game-name rule, EXE patch or credential export. */
enum steam_local_result { STEAM_LOCAL_NONE, STEAM_LOCAL_READY,
    STEAM_LOCAL_PAYLOAD_MISSING, STEAM_LOCAL_CONFLICT, STEAM_LOCAL_IO };
int steam_local_prepare(const char *runtime, const char *executable, unsigned executable_machine);
int steam_local_restore_original(const char *executable, unsigned executable_machine);
/* The language a program was given for itself (Steam's word), for the
 * preparations that follow; NULL or an unknown word: the installation's or the console's. */
void steam_local_game_language(const char *steam_language);
/* Steam2 provider for a registered installation whose x86 program needs the
 * old Steam.dll: recognised from the program file itself, or named by the
 * marker (legacy_local_client=1 to force, =0 to refuse). This does not
 * register a client, authenticate an account or launch a game. */
/* Valve's own Steam.dll, the one file of the provider that is not shipped:
 * the shell fetches it from Valve when a program first needs it. */
#define STEAM_LEGACY_DLL_SIZE 524952
#define STEAM_LEGACY_DLL_SHA256 "d9a06d104da9b119207125b61f590eee1618b1d1f84c7322e6202f0fe87b692a"
int steam_legacy_program(const char *executable);
struct steam_legacy_context { unsigned app_id; char client_dos_path[256]; };
int steam_legacy_prepare(const char *runtime, const char *executable,
                         unsigned executable_machine, struct steam_legacy_context *context);
const char *steam_local_error(int result);
/* The Steam application a registered installation holds the program for, from
 * its installation marker; 0 when there is none. */
unsigned steam_install_app_id(const char *executable);
/* Steam engine: Valve's client engine for a program whose protection asks for the
 * running Steam client (".bind" section). Files under
 * <runtime>/steamworks-local/valve-client; the starter library is carried in
 * the application and written there by steam_engine_ready_for. */
#define STEAM_ENGINE_FILES 6
#define STEAM_ENGINE_STARTER "corkdeck-engine-start.dll"
#define STEAM_ENGINE_STARTER64 "corkdeck-engine-start64.dll"
/* The ntdll of each width that loads the starter, kept apart from the system's own. */
#define STEAM_ENGINE_NTDLL_FOLDER "hook"
#define STEAM_ENGINE_NTDLL_FOLDER64 "hook64"
struct steam_engine_file { const char *name; unsigned long long size; const char *sha256; };
extern const struct steam_engine_file steam_engine_files[STEAM_ENGINE_FILES];
int steam_engine_program(const char *executable);
int steam_engine_folder(const char *runtime, char out[1024]);
/* The same for a 32-bit (0) or a 64-bit (1) program: its starter library. */
int steam_engine_ready_for(const char *runtime, int sixty_four);
#endif
