/* Factual local SDK provider registration in Autorun's owned Wine prefix.
 * Caller must opt in and verify the selected DLL hash/architecture/config first.
 * Uses real NT registry objects; never advertises an account or auth state.
 * The process recorded as the running client is the program's own: Steam's
 * library takes a client for running only when that process is alive.
 * Invoke after PEB/environment initialization, before guest application entry. */
#ifndef AUTORUN_STEAM_LEGACY_REGISTRY_H
#define AUTORUN_STEAM_LEGACY_REGISTRY_H

enum steam_legacy_registry_result {
    STEAM_LEGACY_REGISTRY_READY,
    STEAM_LEGACY_REGISTRY_CONFLICT,
    STEAM_LEGACY_REGISTRY_BAD_PATH,
    STEAM_LEGACY_REGISTRY_ERROR
};

struct steam_legacy_value_info {
    ULONG title, type, bytes;
    WCHAR data[1024];
};

static void steam_legacy_registry_name( UNICODE_STRING *out, const WCHAR *text )
{
    unsigned int chars=0;
    while (text[chars]) ++chars;
    out->Buffer=(WCHAR *)text;
    out->Length=chars*sizeof(WCHAR);
    out->MaximumLength=out->Length+sizeof(WCHAR);
}

/* The client CorkDeck names is either its own stand-in or, for a program that
 * gets the real Steam engine, Valve's library that CorkDeck downloaded. */
static int steam_legacy_registry_basename( const WCHAR *path, unsigned int base, unsigned int n, const char *basename )
{
    unsigned int i;
    for (i=0;basename[i];++i)
    {
        WCHAR c=base+i<n?path[base+i]:0;
        if(c>='A'&&c<='Z')c+='a'-'A';
        if(c!=(unsigned char)basename[i])return 0;
    }
    return base+i==n;
}

static int steam_legacy_registry_path_valid( const WCHAR *path, unsigned int *chars )
{
    unsigned int n=0, base=0, i;
    if (!path) return 0;
    while (n<1024 && path[n]) ++n;
    if (n<3 || n>=1024 || path[1]!=':' || path[2]!='\\' ||
        !((path[0]>='A'&&path[0]<='Z')||(path[0]>='a'&&path[0]<='z'))) return 0;
    for (i=2;i<n;++i)
    {
        if (path[i]=='\\') base=i+1;
        else if (path[i]<' ' || path[i]=='/' || path[i]==':' || path[i]=='*' || path[i]=='?') return 0;
    }
    if (!steam_legacy_registry_basename(path,base,n,"steamclient-local.dll") &&
        !steam_legacy_registry_basename(path,base,n,"steamclient.dll") &&
        !steam_legacy_registry_basename(path,base,n,"steamclient64.dll")) return 0;
    *chars=n;
    return 1;
}

/* A 64-bit program's Steam library reads its client from SteamClientDll64. */
static int steam_legacy_registry_register_as( const WCHAR *verified_path, NTSTATUS *failure, int sixty_four );
static int steam_legacy_registry_register( const WCHAR *verified_path, NTSTATUS *failure )
{
    return steam_legacy_registry_register_as( verified_path, failure, 0 );
}

static int steam_legacy_registry_register_as( const WCHAR *verified_path, NTSTATUS *failure, int sixty_four )
{
    /* The prefix has one user; this is the key HKEY_CURRENT_USER resolves to.
     * Every level is opened by its absolute name, as the runtime's other
     * start-up key is, so no PE-side helper is needed before guest entry. */
    static const char full[]="\\Registry\\User\\S-1-5-21-0-0-0-1000\\Software\\Valve\\Steam\\ActiveProcess";
    static const WCHAR value_name32[]={'S','t','e','a','m','C','l','i','e','n','t','D','l','l',0};
    static const WCHAR value_name64[]={'S','t','e','a','m','C','l','i','e','n','t','D','l','l','6','4',0};
    const WCHAR *value_name=sixty_four?value_name64:value_name32;
    static const unsigned int first=sizeof("\\Registry\\User\\S-1-5-21-0-0-0-1000")-1;
    WCHAR path[sizeof(full)];
    UNICODE_STRING name;
    OBJECT_ATTRIBUTES attr;
    HANDLE key=NULL,next=NULL;
    struct steam_legacy_value_info value;
    NTSTATUS status=0;
    ULONG bytes=0;
    unsigned int chars,i;
    int result=STEAM_LEGACY_REGISTRY_ERROR;
    if (failure) *failure=0;
    if (!steam_legacy_registry_path_valid(verified_path,&chars)) return STEAM_LEGACY_REGISTRY_BAD_PATH;
    for(i=0;i<sizeof(full);++i)path[i]=(unsigned char)full[i];
    for(i=first;i<sizeof(full);++i)
    {
        WCHAR end=path[i];
        if(end && end!='\\')continue;
        path[i]=0;
        name.Buffer=path;name.Length=i*sizeof(WCHAR);name.MaximumLength=sizeof(path);
        InitializeObjectAttributes(&attr,&name,OBJ_CASE_INSENSITIVE,NULL,NULL);
        status=NtCreateKey(&next,KEY_CREATE_SUB_KEY|KEY_QUERY_VALUE|KEY_SET_VALUE,&attr,0,NULL,REG_OPTION_NON_VOLATILE,NULL);
        path[i]=end;
        if(status)goto done;
        if(key)NtClose(key);
        key=next;next=NULL;
    }
    steam_legacy_registry_name(&name,value_name);
    status=NtQueryValueKey(key,&name,(KEY_VALUE_INFORMATION_CLASS)2,&value,sizeof(value),&bytes);
    if (!status)
    {
        /* Exact selected path only. File integrity is revalidated by the caller;
         * equal registry text alone never establishes provider ownership. */
        unsigned int same=value.type==REG_SZ && value.bytes==(chars+1)*sizeof(WCHAR) &&
                          bytes>=12+value.bytes && value.data[chars]==0, own;
        for(i=0;same&&i<=chars;++i) if(value.data[i]!=verified_path[i]) same=0;
        if(same){ result=STEAM_LEGACY_REGISTRY_READY;goto done; }
        /* A value CorkDeck wrote itself, naming its other client, is replaced:
         * the same program may switch between the stand-in and Valve's engine. */
        own=value.type==REG_SZ && bytes>=12+value.bytes && value.bytes>=sizeof(WCHAR) &&
            value.bytes<sizeof(value.data) && !value.data[value.bytes/sizeof(WCHAR)-1];
        if(own)
        {
            unsigned int old_chars=value.bytes/sizeof(WCHAR)-1;
            own=steam_legacy_registry_path_valid(value.data,&old_chars);
            for(i=0;own&&i<chars&&verified_path[i];++i)
                if(i>=old_chars||value.data[i]!=verified_path[i]) break;
            /* Both must lie in the same steamworks-local folder of this card. */
            own=own&&i>=sizeof("Z:\\switch\\wine\\steamworks-local\\")-1;
        }
        if(!own){ result=STEAM_LEGACY_REGISTRY_CONFLICT;goto done; }
    }
    else
    /* Missing value is the only other condition allowing creation. A too-large,
     * unreadable, differently typed or unknown existing value is preserved. */
    if(status!=(NTSTATUS)0xc0000034)
    { result=STEAM_LEGACY_REGISTRY_CONFLICT;goto done; }
    status=NtSetValueKey(key,&name,0,REG_SZ,(void *)verified_path,(chars+1)*sizeof(WCHAR));
    if(!status)result=STEAM_LEGACY_REGISTRY_READY;
done:
    if(key && result==STEAM_LEGACY_REGISTRY_READY)
    {
        /* SteamAPI_Init reads "pid" first and opens that process; without a live
         * one it reports that no Steam is running and never loads the library. */
        static const WCHAR pid_name[]={'p','i','d',0};
        DWORD pid=GetCurrentProcessId();
        steam_legacy_registry_name(&name,pid_name);
        status=NtSetValueKey(key,&name,0,REG_DWORD,&pid,sizeof(pid));
        if(status)result=STEAM_LEGACY_REGISTRY_ERROR;
    }
    if(key)NtClose(key);
    if(next)NtClose(next);
    if(failure && result==STEAM_LEGACY_REGISTRY_ERROR)*failure=status;
    return result;
}
#endif
