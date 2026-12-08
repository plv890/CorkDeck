/* Valve client engine: corkdeck-engine-start(64).dll.
 *
 * The registry's ActiveProcess entry names this library where a program looks
 * for the running Steam client. On the first call it loads Valve's own
 * steamclient library, starts its client engine inside this process, signs in
 * with the owner's token (CORKDECK_ENGINE_LOGIN) and then hands every call to Valve's
 * library unchanged. Nothing in the program or its protection is altered.
 *
 * Environment:
 *   CORKDECK_ENGINE_VALVE  folder holding Valve's steamclient(64).dll, tier0_s, vstdlib_s
 *   CORKDECK_ENGINE_LOGIN  file with account=, steamid=, refresh_token= lines
 * Log lines go to stderr with the [STEAM ENGINE] prefix; secrets are never logged. */
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN64
#define VALVE_CLIENT "steamclient64.dll"
#define METHOD
#else
#define VALVE_CLIENT "steamclient.dll"
#define METHOD __attribute__((thiscall))
#endif

/* Indices from open-steamworks (m4dEngi, 2 September 2026), matching the
 * Steam client of 3 September 2026 used here. */
enum { ENGINE_CREATE_PIPE=0, ENGINE_RELEASE_PIPE=1, ENGINE_CREATE_GLOBAL_USER=2, ENGINE_CONNECT_GLOBAL_USER=3,
       ENGINE_RELEASE_USER=6, ENGINE_GET_USER=8, ENGINE_RUN_FRAME=19, ENGINE_SHUTDOWN_IF_ALL_PIPES_CLOSED=49 };
enum { USER_LOGON=1, USER_LOGOFF=3, USER_LOGGED_ON=4, USER_LOGON_STATE=5, USER_SET_LOGIN_TOKEN=56 };

typedef struct { uint64_t id; } steam_id;
typedef void *(__cdecl *create_interface_fn)(const char *, int *);
typedef int (METHOD *create_pipe_fn)(void *);
typedef int (METHOD *create_global_user_fn)(void *, int *);
typedef int (METHOD *connect_global_user_fn)(void *, int);
typedef void *(METHOD *get_user_fn)(void *, int, int);
typedef void (METHOD *run_frame_fn)(void *);
typedef void (METHOD *logon_fn)(void *, steam_id);
typedef unsigned char (METHOD *logged_on_fn)(void *);
typedef int (METHOD *logon_state_fn)(void *);
typedef unsigned char (METHOD *release_pipe_fn)(void *, int);
typedef void (METHOD *release_user_fn)(void *, int, int);
typedef unsigned char (METHOD *shutdown_fn)(void *);
typedef void (METHOD *logoff_fn)(void *);
typedef uintptr_t (METHOD *set_login_token_fn)(void *, const char *, const char *);

static HMODULE valve;
static void *engine, *client_user;
static int engine_pipe, engine_user;
static INIT_ONCE once = INIT_ONCE_STATIC_INIT;
static volatile LONG pumping = 1;

/* A wrapped game is a GUI program without standard handles, so the log goes to
 * the file named by CORKDECK_ENGINE_LOG (or stderr when that is not set). */
static void say(const char *format, ...)
{
    char path[MAX_PATH]; FILE *f = NULL; va_list list;
    if (GetEnvironmentVariableA("CORKDECK_ENGINE_LOG", path, sizeof(path))) f = fopen(path, "a");
    if (!f) f = stderr;
    va_start(list, format);
    fprintf(f, "[STEAM ENGINE %lu ms t%lu] ", GetTickCount(), GetCurrentThreadId()); vfprintf(f, format, list); fprintf(f, "\n");
    va_end(list);
    if (f != stderr) fclose(f); else fflush(f);
}
static void *method(void *object, int index) { return (*(void ***)object)[index]; }

static int read_login(char *account, size_t account_size, uint64_t *id, char *token, size_t token_size)
{
    char path[MAX_PATH], line[8192]; FILE *f; int fields = 0;
    /* CorkDeck hands the login over in the environment and it is taken out of
     * the environment at once, so the game and its children never see it. */
    if (GetEnvironmentVariableA("CORKDECK_ENGINE_TOKEN", token, (DWORD)token_size) &&
        GetEnvironmentVariableA("CORKDECK_ENGINE_ACCOUNT", account, (DWORD)account_size) &&
        GetEnvironmentVariableA("CORKDECK_ENGINE_STEAMID", line, sizeof(line)))
    {
        *id = _strtoui64(line, NULL, 10);
        fields = 7;
    }
    SetEnvironmentVariableA("CORKDECK_ENGINE_TOKEN", NULL);
    SetEnvironmentVariableA("CORKDECK_ENGINE_ACCOUNT", NULL);
    SetEnvironmentVariableA("CORKDECK_ENGINE_STEAMID", NULL);
    if (fields == 7) return *id != 0;
    if (!GetEnvironmentVariableA("CORKDECK_ENGINE_LOGIN", path, sizeof(path)) || !(f = fopen(path, "r"))) return 0;
    while (fgets(line, sizeof(line), f)) {
        line[strcspn(line, "\r\n")] = 0;
        if (!strncmp(line, "account=", 8)) { lstrcpynA(account, line + 8, (int)account_size); fields |= 1; }
        else if (!strncmp(line, "steamid=", 8)) { *id = _strtoui64(line + 8, NULL, 10); fields |= 2; }
        else if (!strncmp(line, "refresh_token=", 14)) { lstrcpynA(token, line + 14, (int)token_size); fields |= 4; }
    }
    SecureZeroMemory(line, sizeof(line)); fclose(f);
    return fields == 7;
}

static DWORD WINAPI pump(void *unused)
{
    (void)unused;
    while (pumping) {
        ((run_frame_fn)method(engine, ENGINE_RUN_FRAME))(engine);
        Sleep(10);
    }
    return 0;
}


#define LOGON_WAIT_MS 240000
static BOOL CALLBACK start(INIT_ONCE *o, void *p, void **c)
{
    char folder[MAX_PATH], path[MAX_PATH], account[128], token[4096]; uint64_t id = 0; int pipe, user, code = 0;
    (void)o; (void)p; (void)c;
    if (!GetEnvironmentVariableA("CORKDECK_ENGINE_VALVE", folder, sizeof(folder))) { say("CORKDECK_ENGINE_VALVE is not set"); return TRUE; }
    snprintf(path, sizeof(path), "%s\\%s", folder, VALVE_CLIENT);
    if (!(valve = LoadLibraryExA(path, NULL, LOAD_WITH_ALTERED_SEARCH_PATH))) { say("cannot load %s (error %lu)", path, GetLastError()); return TRUE; }
    say("loaded Valve client %s", path);
    create_interface_fn create = (create_interface_fn)GetProcAddress(valve, "CreateInterface");
    if (!create || !(engine = create("CLIENTENGINE_INTERFACE_VERSION005", &code))) { say("no client engine (code %d)", code); return TRUE; }
    pipe = ((create_pipe_fn)method(engine, ENGINE_CREATE_PIPE))(engine);
    user = ((connect_global_user_fn)method(engine, ENGINE_CONNECT_GLOBAL_USER))(engine, pipe);
    if (!user) user = ((create_global_user_fn)method(engine, ENGINE_CREATE_GLOBAL_USER))(engine, &pipe);
    say("engine pipe=%d global user=%d", pipe, user);
    engine_pipe = pipe; engine_user = user;
    if (!user || !(client_user = ((get_user_fn)method(engine, ENGINE_GET_USER))(engine, user, pipe))) { say("no client user"); return TRUE; }
    CloseHandle(CreateThread(NULL, 0, pump, NULL, 0, NULL));
    if (!read_login(account, sizeof(account), &id, token, sizeof(token))) { say("no login file (CORKDECK_ENGINE_LOGIN)"); return TRUE; }
    ((set_login_token_fn)method(client_user, USER_SET_LOGIN_TOKEN))(client_user, token, account);
    SecureZeroMemory(token, sizeof(token));
    ((logon_fn)method(client_user, USER_LOGON))(client_user, (steam_id){id});
    say("logon requested");
    /* On the console the first logon of a session can take a minute and more:
     * the engine first tries every connection manager of its list, and each
     * attempt is slower there. The game asks about its licence only after this. */
    ULONGLONG started = GetTickCount64();
    for (int waited = 0; GetTickCount64() - started < LOGON_WAIT_MS; waited += 250) {
        if (((logged_on_fn)method(client_user, USER_LOGGED_ON))(client_user)) {
            char settle[32]; int ms = 0;
            say("signed in after %lu ms", (unsigned long)(GetTickCount64() - started));
            /* Licences and app data arrive after the logon itself; CORKDECK_ENGINE_SETTLE_MS
             * lets the engine receive them before the caller asks about ownership. */
            if (GetEnvironmentVariableA("CORKDECK_ENGINE_SETTLE_MS", settle, sizeof(settle))) ms = atoi(settle);
            if (ms > 0) { say("letting the engine settle for %d ms", ms); Sleep(ms); say("settled"); }
            return TRUE;
        }
        if (waited % 5000 == 0) say("waiting, logon state %d", ((logon_state_fn)method(client_user, USER_LOGON_STATE))(client_user));
        Sleep(250);
    }
    say("not signed in after %d s, logon state %d", LOGON_WAIT_MS / 1000, ((logon_state_fn)method(client_user, USER_LOGON_STATE))(client_user));
    return TRUE;
}

#ifdef CORKDECK_ENGINE_INIT
#include <tlhelp32.h>
#include <psapi.h>

/* Threads of this process and its private memory, for the measurements. */
static void census(const char *when)
{
    PROCESS_MEMORY_COUNTERS_EX pmc = { sizeof(pmc) }; THREADENTRY32 te = { sizeof(te) };
    DWORD me = GetCurrentProcessId(); int threads = 0; HANDLE snap;
    if ((snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0)) != INVALID_HANDLE_VALUE) {
        if (Thread32First(snap, &te)) do { if (te.th32OwnerProcessID == me) ++threads; } while (Thread32Next(snap, &te));
        CloseHandle(snap);
    }
    GetProcessMemoryInfo(GetCurrentProcess(), (PROCESS_MEMORY_COUNTERS *)&pmc, sizeof(pmc));
    say("census %s: threads=%d private=%lu MB working set=%lu MB", when, threads,
        (unsigned long)(pmc.PrivateUsage >> 20), (unsigned long)(pmc.WorkingSetSize >> 20));
}

/* CORKDECK_ENGINE_STOP_AFTER_MS: after that long, sign the engine out, release our
 * user and pipe and ask the engine to shut down; CORKDECK_ENGINE_UNLOAD=1 then also
 * unloads Valve's library. Answers whether the engine can be stopped once the
 * game is running, and what that gives back. */
static DWORD WINAPI stopper(void *unused)
{
    char value[32]; int ms;
    (void)unused;
    if (!GetEnvironmentVariableA("CORKDECK_ENGINE_STOP_AFTER_MS", value, sizeof(value)) || (ms = atoi(value)) <= 0) return 0;
    Sleep(ms);
    census("before stop");
    ((logoff_fn)method(client_user, USER_LOGOFF))(client_user);
    for (int i = 0; i < 40 && ((logged_on_fn)method(client_user, USER_LOGGED_ON))(client_user); ++i) Sleep(100);
    say("stop: logged off (still logged on: %d)", ((logged_on_fn)method(client_user, USER_LOGGED_ON))(client_user));
    pumping = 0; Sleep(100);
    ((release_user_fn)method(engine, ENGINE_RELEASE_USER))(engine, engine_pipe, engine_user);
    say("stop: user released; pipe released: %d", ((release_pipe_fn)method(engine, ENGINE_RELEASE_PIPE))(engine, engine_pipe));
    say("stop: engine shut down: %d", ((shutdown_fn)method(engine, ENGINE_SHUTDOWN_IF_ALL_PIPES_CLOSED))(engine));
    Sleep(3000);
    census("after stop");
    if (GetEnvironmentVariableA("CORKDECK_ENGINE_UNLOAD", value, sizeof(value)) && value[0] == '1') {
        say("stop: unloading Valve's library");
        while (FreeLibrary(valve)) {}
        Sleep(2000);
        census("after unload");
    }
    return 0;
}
/* corkdeck-engine-start(64).dll: the same engine start, called by the launcher in the
 * game process before the game's first instruction (as the console runtime
 * would do before the entry point). The registry then names Valve's own
 * library, so a protection that checks the library's signature sees Valve's file. */
__declspec(dllexport) DWORD WINAPI corkdeck_engine_start(void *unused)
{
    char game[MAX_PATH], self[MAX_PATH], *base;
    (void)unused;
    /* Children of the game inherit CORKDECK_ENGINE_PRELOAD; only the game starts the engine. */
    GetModuleFileNameA(NULL, self, sizeof(self));
    base = strrchr(self, '\\') ? strrchr(self, '\\') + 1 : self;
    if (!GetEnvironmentVariableA("CORKDECK_ENGINE_GAME", game, sizeof(game)) || _stricmp(game, base)) return 2;
    say("init: starting the engine in %s before its entry point", base);
    census("before engine");
    InitOnceExecuteOnce(&once, start, NULL, NULL);
    say("init: done, engine %s", client_user ? "ready" : "NOT ready");
    census("engine ready");
    if (client_user) CloseHandle(CreateThread(NULL, 0, stopper, NULL, 0, NULL));
    return client_user ? 0 : 1;
}
#else
/* Every export: start the engine once, then continue in Valve's function of the same name. */
static const char *const names[] = {
#define X(n) #n,
#include "exports.h"
#undef X
};
void *__cdecl corkdeck_engine_resolve(unsigned int index)
{
    say("call %s", names[index]);
    InitOnceExecuteOnce(&once, start, NULL, NULL);
    void *target = valve ? (void *)GetProcAddress(valve, names[index]) : NULL;
    if (!target) { say("%s is not available; ending the program", names[index]); ExitProcess(0xB10); }
    return target;
}

#ifdef _WIN64
#define THUNK(n, i) __asm__(".globl " #n "\n" #n ":\n push %rcx\n push %rdx\n push %r8\n push %r9\n" \
    " sub $0x28,%rsp\n mov $" #i ",%ecx\n call corkdeck_engine_resolve\n add $0x28,%rsp\n" \
    " pop %r9\n pop %r8\n pop %rdx\n pop %rcx\n jmp *%rax\n");
#else
#define THUNK(n, i) __asm__(".globl _" #n "\n_" #n ":\n push %ecx\n push %edx\n push $" #i "\n" \
    " call _corkdeck_engine_resolve\n add $4,%esp\n pop %edx\n pop %ecx\n jmp *%eax\n");
#endif
/* CreateInterface is written out so the log shows which interface each caller asks for. */
void *__cdecl CreateInterface(const char *version, int *code)
{
    say("CreateInterface %.80s", version ? version : "(null)");
    InitOnceExecuteOnce(&once, start, NULL, NULL);
    create_interface_fn real = valve ? (create_interface_fn)GetProcAddress(valve, "CreateInterface") : NULL;
    void *found = real ? real(version, code) : NULL;
    say("CreateInterface %.80s -> %p", version ? version : "(null)", found);
    return found;
}

#define THUNK_AT(n, i) THUNK(n, i)
#define X(n) THUNK_AT(n, __COUNTER__)
#include "exports.h"
#undef X
#endif

BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, void *reserved)
{
    (void)instance; (void)reserved;
    if (reason == DLL_PROCESS_DETACH) pumping = 0;
    return TRUE;
}
