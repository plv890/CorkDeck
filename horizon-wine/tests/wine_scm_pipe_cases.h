/* Bind Wine's service control sender to the actual Horizon duplex ring.
 * The Win32 facade here completes synchronously. Deferred completion and
 * cancellation are exercised by check_horizon_async_sockets.py. */
#include <stddef.h>
typedef unsigned int DWORD;
typedef unsigned char BYTE;
typedef __WCHAR_TYPE__ WCHAR;
typedef int BOOL;
typedef struct { DWORD Offset,OffsetHigh,hEvent; } OVERLAPPED;
struct process_entry { int control_pipe,overlapped_event,process; };
#define TRUE 1
#define FALSE 0
#define WINE_ERR(...) ((void)0)
#define FIELD_OFFSET(t,m) __builtin_offsetof(t,m)
#define ERROR_IO_PENDING 997
#define ERROR_SERVICE_REQUEST_TIMEOUT 1053
#define ERROR_WRITE_FAULT 29
#define ERROR_READ_FAULT 30
#define WAIT_TIMEOUT 258
#define GetLastError() 0
#define WaitForSingleObject(e,t) (abort(),0)
#define GetOverlappedResult(p,o,c,w) (abort(),0)
static DWORD lstrlenW(const WCHAR *w){DWORD n=0; while(w[n]) ++n; return n;}
static void lstrcpyW(WCHAR *d,const WCHAR *s){memcpy(d,s,(lstrlenW(s)+1)*sizeof(*s));}
static BOOL WriteFile(int fd,const void *data,DWORD size,DWORD *count,OVERLAPPED *ov)
{
    struct _reent r={0};
    assert(fd==1 && ov->hEvent==123);
    ssize_t n=horizon_pipe_write_r(&r,ends+fd,data,size);
    if(n<0) return FALSE;
    *count=n;
    return TRUE;
}
static BOOL ReadFile(int fd,void *data,DWORD size,DWORD *count,OVERLAPPED *ov)
{
    struct _reent r={0};
    assert(fd==1 && ov->hEvent==123);
    ssize_t n=horizon_pipe_read_r(&r,ends+fd,data,size);
    if(n<0) return FALSE;
    *count=n;
    return TRUE;
}
#include "wine_scm_send.inc"

static void *service_peer(void *param)
{
    struct _reent r={0};
    for(unsigned i=0;i<128;++i)
    {
        service_start_info header;
        unsigned char body[128];
        unsigned int bytes=FIELD_OFFSET(service_start_info,data);
        assert(horizon_pipe_read_r(&r,ends,(char *)&header,bytes)==bytes);
        assert(header.magic==SERVICE_PROTOCOL_MAGIC && header.total_size>=bytes);
        assert(header.control==((i&1)?1:SERVICE_CONTROL_START));
        assert(header.name_size==sizeof(L"TestSvc")/sizeof(WCHAR));
        bytes=header.total_size-bytes;
        assert(bytes==sizeof(L"TestSvc")+((i&1)?0:sizeof(L"TestSvc\0arg\0")));
        assert(horizon_pipe_read_r(&r,ends,(char *)body,bytes)==bytes);
        assert(!memcmp(body,L"TestSvc",sizeof(L"TestSvc")));
        if(!(i&1)) assert(!memcmp(body+sizeof(L"TestSvc"),L"TestSvc\0arg\0",sizeof(L"TestSvc\0arg\0")));
        DWORD result=1000+i;
        assert(horizon_pipe_write_r(&r,ends,(const char *)&result,sizeof(result))==sizeof(result));
    }
    return NULL;
}
static void check_scm_protocol(void)
{
    pthread_t thread;
    struct process_entry proc={1,123,0};
    assert(sizeof(WCHAR)==2);
    assert(!pthread_create(&thread,NULL,service_peer,NULL));
    for(unsigned i=0;i<128;++i)
    {
        DWORD result=0;
        const WCHAR args[]=L"TestSvc\0arg\0";
        assert(process_send_control(&proc,FALSE,L"TestSvc",(i&1)?1:SERVICE_CONTROL_START,
                                    (const BYTE *)args,(i&1)?0:sizeof(args),&result));
        assert(result==1000+i);
    }
    assert(!pthread_join(thread,NULL));
}
