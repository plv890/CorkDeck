"""Run Horizon's named pipes, one-way and duplex, with mock newlib descriptors.

The ring, the create, open, set-info and query handlers are cut from horizon.c."""
from pathlib import Path
import re, subprocess, tempfile
root=Path(__file__).resolve().parents[2]
source=(root/'dlls/ntdll/unix/horizon.c').read_text()
def section(start,end):
    i=source.index(start)
    return source[i:source.index(end,i)]
def struct(name):
    return section('struct '+name+'\n{','\n};')+'\n};\n'
fixture=r"""
#include <stdlib.h>
#include <stdint.h>
#include <stdio.h>
#include <assert.h>
#include <errno.h>
#include <string.h>
#include <unistd.h>
#include <pthread.h>
#include <sys/types.h>
#define min(a,b) ((a)<(b)?(a):(b))
#define horizon_cond_wait_quit pthread_cond_wait
struct _reent {int err;};
static void horizon_set_reent_errno(struct _reent *r,int e){r->err=e;}
static struct {unsigned pipes;} horizon_lifecycle;
struct horizon_server_connection;
static void horizon_server_resume(struct horizon_server_connection *c);
""" + section('#define HORIZON_PIPE_BUFFER_SIZE','struct horizon_fd_message') \
    + section('static void horizon_pipe_destroy(','/* Horizon\'s condition variables cannot') \
    + section('/* A message goes in under one lock','static int horizon_pipe_fstat_r( struct _reent *r, void *fdptr, struct stat *st )\n{') + r"""
void wine_nx_wait_begin(const void *p,int a,int b){}
void wine_nx_wait_end(void){}
#define FDS 32
static struct horizon_pipe_file *ends[FDS];
static struct {void *fileStruct;} handles[FDS];
static char used[FDS];
static int fail=-1;
static int horizon_pipe_install_device(void){return 1;}
static int __alloc_handle(int dev){
    for(int i=0;i<FDS;i++) if(!used[i]){ if(i==fail) return -1; used[i]=1; handles[i].fileStruct=ends+i; return i; }
    return -1;
}
#define __get_handle(i) (&handles[i])
static int mock_close(int fd){assert(fd>=0 && fd<FDS && used[fd]); if(ends[fd]) horizon_pipe_close_r(NULL,ends+fd); used[fd]=0; return 0;}
#define close mock_close
static struct horizon_pipe *horizon_pipe_from_fd(int fd){return fd<0||!ends[fd]?NULL:ends[fd]->pipe;}
""" + section('static void horizon_pipe_init_channel(','static void horizon_fd_queue_push(') + r"""
enum { HORIZON_SERVER_OBJECT_NAMED_PIPE=1, HORIZON_SERVER_OBJECT_SOCK, HORIZON_SERVER_OBJECT_NSI };
struct horizon_server_object {
    int type,refs,file_fd,file_peer_fd;
    unsigned pipe_flags,pipe_maxinstances,pipe_server_pid,pipe_client_pid;
    unsigned file_access,file_options,file_sharing,name_len;
    unsigned char *name;
};
struct horizon_server_handle_entry { struct horizon_server_object *object; struct horizon_server_handle_entry *next; unsigned handle; };
static struct horizon_server_handle_entry *horizon_server_handles;
static pthread_mutex_t horizon_server_objects_mutex=PTHREAD_MUTEX_INITIALIZER;
struct horizon_server_connection { int reply_fd; unsigned pid; };
struct horizon_object_name { const unsigned char *name; unsigned name_len; };
#define FILE_READ_DATA 1
#define FILE_WRITE_DATA 2
#define FILE_APPEND_DATA 4
#define FILE_SHARE_READ 1
#define FILE_SHARE_WRITE 2
#define FILE_OPEN 1
#define FILE_CREATE 2
#define FILE_OPEN_IF 3
""" + '\n'.join(l for l in source.splitlines() if re.match(r'#define HORIZON_(STATUS|FSCTL_PIPE|NAMED_PIPE)_\w+ +(0x|0u?$)',l)) + '\n' \
    + ''.join(struct('horizon_'+n) for n in ('server_request_header','server_reply_header','open_file_object_request',
        'open_file_object_reply','create_named_pipe_request','create_named_pipe_reply','set_named_pipe_info_request')) + r"""
static unsigned next_handle;
static struct horizon_server_handle_entry *add_handle(struct horizon_server_object *o){
    struct horizon_server_handle_entry *e=calloc(1,sizeof(*e));
    e->object=o; o->refs++; e->handle=next_handle+=4; e->next=horizon_server_handles; return horizon_server_handles=e;
}
static struct horizon_server_handle_entry *horizon_server_create_handle_locked(int type){
    struct horizon_server_object *o=calloc(1,sizeof(*o));
    o->type=type; o->file_fd=o->file_peer_fd=-1; return add_handle(o);
}
static struct horizon_server_handle_entry *horizon_server_find_handle_locked(unsigned h){
    struct horizon_server_handle_entry *e=horizon_server_handles;
    while(e && e->handle!=h) e=e->next;
    return e;
}
static void horizon_server_unlink_handle_locked(struct horizon_server_handle_entry *e){
    struct horizon_server_handle_entry **p=&horizon_server_handles;
    while(*p!=e) p=&(*p)->next;
    *p=e->next;
}
static void horizon_server_free_object(struct horizon_server_object *o){
    if(o->file_fd!=-1) close(o->file_fd);
    if(o->file_peer_fd!=-1) close(o->file_peer_fd);
    free(o->name); free(o);
}
static void close_handle(unsigned h){
    struct horizon_server_handle_entry *e=horizon_server_find_handle_locked(h);
    assert(e); horizon_server_unlink_handle_locked(e);
    if(!--e->object->refs) horizon_server_free_object(e->object);
    free(e);
}
static unsigned horizon_server_parse_object_attributes(const unsigned char *d,unsigned n,struct horizon_object_name *o){o->name=d;o->name_len=n;return 0;}
static unsigned horizon_server_set_object_name(struct horizon_server_object *o,const struct horizon_object_name *n){
    o->name=malloc(n->name_len); memcpy(o->name,n->name,o->name_len=n->name_len); return 0;
}
static unsigned char reply_bytes[64];
static char trace[256]; static int traces;
static void wine_nx_runtime_trace(const char *s){snprintf(trace,sizeof trace,"%s",s);traces++;}
#define horizon_trace(...) ((void)0)
#define horizon_nsi_device_name(d,n) 0
#define horizon_file_map_access(x) (x)
#define horizon_server_errno_status(e) (e)
#define horizon_server_write_reply(fd,r,n,p,l) (memcpy(reply_bytes,r,n),0)
""" + section('static int horizon_named_pipe_has_prefix(','static unsigned int horizon_sock_ioctl_create(') + r"""
#include "horizon_pipe_query.h"
#define W(s) ((const unsigned char*)u##s), sizeof(u##s)-2
static struct horizon_server_connection server={.pid=76},client={.pid=80};
static unsigned handle;
static unsigned create(const unsigned char *name,unsigned len,unsigned sharing,unsigned flags,unsigned max,unsigned disposition,unsigned options){
    struct horizon_create_named_pipe_request req={.access=sharing==3?3:sharing==2?1:2,.options=options,.sharing=sharing,
        .disposition=disposition,.maxinstances=max,.outsize=512,.insize=512,.flags=flags};
    struct horizon_create_named_pipe_reply *reply=(void*)reply_bytes;
    horizon_server_handle_create_named_pipe(&server,(void*)&req,name,len);
    handle=reply->handle;
    assert(!reply->header.error==!!handle);
    return reply->header.error;
}
static unsigned open_client(const unsigned char *name,unsigned len,unsigned access,unsigned options){
    struct horizon_open_file_object_request req={.access=access,.options=options};
    struct horizon_open_file_object_reply *reply=(void*)reply_bytes;
    horizon_server_handle_open_file_object(&client,(void*)&req,name,len);
    handle=reply->handle;
    return reply->header.error;
}
static unsigned set_mode(unsigned h,unsigned flags){
    struct horizon_set_named_pipe_info_request req={.handle=h,.flags=flags};
    horizon_server_handle_set_named_pipe_info(&client,(void*)&req);
    return ((struct horizon_server_reply_header*)reply_bytes)->error;
}
static struct horizon_server_object *object(unsigned h){return horizon_server_find_handle_locked(h)->object;}
static struct horizon_pipe_file **file(unsigned h){return ends+object(h)->file_fd;}
static unsigned out[64],written;
static unsigned query(unsigned h,unsigned code,const char *in,unsigned size,unsigned cap){
    return horizon_pipe_query_locked(object(h),code,in,size,(void*)out,cap,&written);
}
#include "wine_scm_pipe_cases.h"
""" + r"""
static void *send_bytes(void *arg){
    static char buf[200000];
    assert(horizon_pipe_write_r(NULL,arg,buf,sizeof buf)==sizeof buf);
    return NULL;
}
static void *receive_bytes(void *arg){
    char buf[8000];
    int total=0;
    while(total<200000){
        int n=horizon_pipe_read_r(NULL,arg,buf,sizeof buf);
        assert(n>0);
        total+=n;
    }
    assert(total==200000);
    return NULL;
}
static void *late_write(void *arg){ usleep(20000); assert(horizon_pipe_write_r(NULL,arg,"456",3)==3); return NULL; }
static int resumes;
static void horizon_server_resume(struct horizon_server_connection *c){ assert((void*)c==(void*)ends); resumes++; }
static void *blocked_read(void *arg){
    struct _reent r={0}; char buf[8];
    return (void*)(intptr_t)horizon_pipe_read_r(&r,arg,buf,sizeof buf);
}

/* CreateNamedPipe as Crashpad calls it: duplex, FILE_FLAG_FIRST_PIPE_INSTANCE,
 * message type and read mode, wait, two instances, 512 byte buffers, no timeout. */
#define CRASHPAD W("\\??\\pipe\\crashpad_76_ABCDEFGH")
static void check_crashpad(void){
    struct _reent r={0}; char buf[64]; unsigned first,second,dup,c;
    assert(!create(CRASHPAD,3,3,2,FILE_CREATE,0x20));
    first=handle;
    assert(traces==1 && !strcmp(trace,"[PIPE] duplex flags=0x3 options=0x20 instances=2 status=00000000"));
    assert(((struct horizon_create_named_pipe_reply*)reply_bytes)->created);
    /* its name is taken for a first instance, whatever the case of the name */
    assert(create(W("\\??\\PIPE\\CRASHPAD_76_abcdefgh"),3,3,2,FILE_CREATE,0x20)==HORIZON_STATUS_ACCESS_DENIED);
    /* a duplicate handle is not an instance */
    dup=add_handle(object(first))->handle;
    assert(create(CRASHPAD,3,0,2,FILE_OPEN_IF,0x20)==HORIZON_STATUS_ACCESS_DENIED);
    assert(create(CRASHPAD,1,0,1,FILE_OPEN_IF,0x20)==HORIZON_STATUS_ACCESS_DENIED);
    assert(!create(CRASHPAD,3,3,2,FILE_OPEN_IF,0x20));
    second=handle;
    assert(!((struct horizon_create_named_pipe_reply*)reply_bytes)->created);
    assert(create(CRASHPAD,3,3,9,FILE_OPEN_IF,0x20)==HORIZON_STATUS_INSTANCE_NOT_AVAILABLE);
    assert(create(CRASHPAD,3,3,2,FILE_CREATE,0x20)==HORIZON_STATUS_ACCESS_DENIED);

    /* no client yet */
    assert(query(first,HORIZON_FSCTL_PIPE_LISTEN,NULL,0,0)==HORIZON_STATUS_NOT_SUPPORTED);
    assert(query(first,HORIZON_FSCTL_PIPE_PEEK,NULL,0,64)==HORIZON_STATUS_INVALID_PIPE_STATE);
    assert(open_client(CRASHPAD,3,0)==HORIZON_STATUS_NOT_SUPPORTED); /* overlapped */
    assert(!open_client(CRASHPAD,3,0x20)); c=handle;
    assert(!open_client(CRASHPAD,3,0x20)); close_handle(handle);
    assert(open_client(CRASHPAD,3,0x20)==HORIZON_STATUS_PIPE_NOT_AVAILABLE);
    unsigned s=object(first)->pipe_client_pid && ends[object(first)->file_fd]->outgoing==ends[object(c)->file_fd]->pipe ? first : second;
    assert(query(s,HORIZON_FSCTL_PIPE_LISTEN,NULL,0,0)==HORIZON_STATUS_PIPE_CONNECTED);
    assert(query(c,HORIZON_FSCTL_PIPE_LISTEN,NULL,0,0)==HORIZON_STATUS_ILLEGAL_FUNCTION);
    #define attr(h,n,cap) query(h,HORIZON_FSCTL_PIPE_GET_CONNECTION_ATTRIBUTE,n,sizeof(n),cap)
    assert(!attr(s,"ClientProcessId",4) && written==4 && out[0]==80);
    assert(!attr(c,"ServerProcessId",4) && out[0]==76);
    assert(attr(s,"ClientProcessId",3)==HORIZON_STATUS_INFO_LENGTH_MISMATCH && !written);
    assert(attr(s,"ClientProcess",4)==HORIZON_STATUS_ILLEGAL_FUNCTION);

    /* a client reads bytes until it asks for messages, as Crashpad's does */
    assert(horizon_pipe_write_r(&r,file(s),"one",3)==3 && horizon_pipe_write_r(&r,file(s),"two",3)==3);
    assert(horizon_pipe_read_r(&r,file(c),buf,sizeof buf)==6 && !memcmp(buf,"onetwo",6));
    assert(set_mode(c,4)==HORIZON_STATUS_NOT_SUPPORTED && !set_mode(c,2));
    assert(horizon_pipe_write_r(&r,file(c),"ping",4)==4);
    assert(!query(s,HORIZON_FSCTL_PIPE_PEEK,NULL,0,64) && written==20 && out[0]==3 && out[1]==4 && out[3]==4 && !memcmp(out+4,"ping",4));
    assert(horizon_pipe_read_r(&r,file(s),buf,sizeof buf)==4 && !horizon_pipe_read_truncated(object(s)->file_fd));
    assert(horizon_pipe_write_r(&r,file(s),"answer",6)==6 && horizon_pipe_write_r(&r,file(s),"next",4)==4);
    assert(horizon_pipe_read_r(&r,file(c),buf,4)==4 && horizon_pipe_read_truncated(object(c)->file_fd));
    assert(horizon_pipe_read_r(&r,file(c),buf,64)==2 && !memcmp(buf,"er",2) && !horizon_pipe_read_truncated(object(c)->file_fd));
    assert(horizon_pipe_read_r(&r,file(c),buf,64)==4 && !memcmp(buf,"next",4));

    /* the last handle of one end closes under a reader waiting at the other */
    unsigned last=add_handle(object(s))->handle;
    pthread_t t; void *got;
    assert(!pthread_create(&t,NULL,blocked_read,file(c)));
    usleep(20000);
    close_handle(s);
    if(s==first) close_handle(dup);
    usleep(20000);
    assert(pthread_tryjoin_np(t,&got)==EBUSY);
    close_handle(last);
    assert(!pthread_join(t,&got) && !got);
    assert(horizon_pipe_write_r(&r,file(c),"x",1)==-1 && r.err==EPIPE);
    assert(query(c,HORIZON_FSCTL_PIPE_PEEK,NULL,0,64)==HORIZON_STATUS_PIPE_BROKEN);
    if(s==first) close_handle(second); else { close_handle(first); close_handle(dup); }

    /* with every server handle closed the name is gone, though a client is left:
     * Crashpad's ping then fails at once instead of waiting for a handler */
    assert(open_client(CRASHPAD,3,0x20)==HORIZON_STATUS_OBJECT_NAME_NOT_FOUND);
    close_handle(c);
    assert(!horizon_server_handles && !horizon_lifecycle.pipes);
}
static void check_modes(void){
    struct _reent r={0}; char buf[8]; unsigned s;
    #define NAME W("\\??\\pipe\\x")
    assert(create(NAME,3,2,1,FILE_CREATE,0x20)==HORIZON_STATUS_INVALID_PARAMETER);
    assert(create(NAME,3,4,1,FILE_CREATE,0x20)==HORIZON_STATUS_NOT_SUPPORTED);
    assert(create(NAME,3,3,1,FILE_CREATE,0)==HORIZON_STATUS_NOT_SUPPORTED);
    assert(create(NAME,3,3,0,FILE_CREATE,0x20)==HORIZON_STATUS_INVALID_PARAMETER);
    assert(create(NAME,3,0,1,FILE_OPEN,0x20)==HORIZON_STATUS_OBJECT_NAME_NOT_FOUND);
    /* bytes both ways; no message mode to ask for */
    assert(!create(NAME,3,0,0xffffffffu,FILE_OPEN_IF,0x20)); s=handle;
    assert(!open_client(NAME,3,0x20));
    assert(set_mode(handle,2)==HORIZON_STATUS_INVALID_PARAMETER && !set_mode(handle,0));
    assert(horizon_pipe_write_r(&r,file(handle),"abc",3)==3 && horizon_pipe_read_r(&r,file(s),buf,8)==3);
    for(int i=0;i<4;i++) assert(!create(NAME,3,0,1,FILE_OPEN_IF,0x20)); /* unlimited, as first created */
    while(horizon_server_handles) close_handle(horizon_server_handles->handle);

    /* three instances, the second of them with two handles */
    assert(!create(NAME,3,0,3,FILE_CREATE,0x20)); s=handle;
    assert(!create(NAME,3,0,3,FILE_OPEN_IF,0x20)); add_handle(object(handle)); add_handle(object(s));
    assert(!create(NAME,3,0,3,FILE_OPEN,0x20));
    assert(create(NAME,3,0,3,FILE_OPEN_IF,0x20)==HORIZON_STATUS_INSTANCE_NOT_AVAILABLE);
    while(horizon_server_handles) close_handle(horizon_server_handles->handle);

    /* one-way pipes answer as in 0.6 */
    for(int sharing=1;sharing<=2;sharing++){
        unsigned got=sharing==2?1:2, wants=sharing==2?2:1;
        assert(create(NAME,sharing,0,2,FILE_CREATE,0x20)==HORIZON_STATUS_NOT_SUPPORTED);
        assert(create(NAME,sharing,3,1,FILE_CREATE,0x20)==HORIZON_STATUS_NOT_SUPPORTED);
        assert(create(NAME,sharing,0,1,FILE_CREATE,0)==HORIZON_STATUS_NOT_SUPPORTED);
        assert(!create(NAME,sharing,0,1,FILE_CREATE,0x20)); s=handle;
        assert(create(NAME,sharing,0,1,FILE_CREATE,0x20)==HORIZON_STATUS_ACCESS_DENIED);
        assert(create(NAME,3-sharing,0,1,FILE_OPEN_IF,0x20)==HORIZON_STATUS_INSTANCE_NOT_AVAILABLE);
        assert(!file(s)[0]->pipe->duplex);
        assert(query(s,HORIZON_FSCTL_PIPE_PEEK,NULL,0,64)==HORIZON_STATUS_NOT_IMPLEMENTED);
        assert(open_client(NAME,got,0)==HORIZON_STATUS_ACCESS_DENIED);
        assert(!open_client(NAME,wants,0));
        assert(!set_mode(handle,0) && set_mode(handle,2)==HORIZON_STATUS_NOT_SUPPORTED);
        unsigned w=sharing==2?handle:s, rd=sharing==2?s:handle;
        assert(horizon_pipe_write_r(&r,file(w),"abc",3)==3 && horizon_pipe_read_r(&r,file(rd),buf,3)==3);
        assert(horizon_pipe_write_r(&r,file(rd),"x",1)==-1 && r.err==EBADF);
        assert(horizon_pipe_read_r(&r,file(w),buf,1)==-1 && r.err==EBADF);
        while(horizon_server_handles) close_handle(horizon_server_handles->handle);
    }
    assert(!horizon_lifecycle.pipes);
}
static void check_peek(void){
    int fd[2]; struct _reent r={0}; char buf[16];
    #define peek(n) horizon_pipe_peek(ends[1]->pipe,(void*)out,n,&written)
    written=0;
    assert(!horizon_pipe_pair(fd,1,1));
    struct horizon_pipe *p=ends[1]->pipe;
    assert(peek(15)==HORIZON_STATUS_INFO_LENGTH_MISMATCH && !written);
    assert(!peek(16) && written==16 && out[0]==3 && !out[1] && !out[3]);
    for(int k=1;k<=8;k++){ /* the length and the message each wrap */
        p->head=p->tail=HORIZON_PIPE_BUFFER_SIZE-k;
        assert(horizon_pipe_write_r(&r,ends,"hello",5)==5 && horizon_pipe_write_r(&r,ends,"world!",6)==6);
        assert(peek(19)==HORIZON_STATUS_BUFFER_OVERFLOW && written==19);
        assert(out[1]==11 && !out[2] && out[3]==5 && !memcmp(out+4,"hel",3));
        assert(!peek(64) && written==21 && !memcmp(out+4,"hello",5));
        assert(horizon_pipe_read_r(&r,ends+1,buf,2)==2 && !memcmp(buf,"he",2));
        assert(!peek(64) && written==19 && out[1]==9 && out[3]==3 && !memcmp(out+4,"llo",3));
        assert(horizon_pipe_read_r(&r,ends+1,buf,8)==3);
        assert(horizon_pipe_read_r(&r,ends+1,buf,8)==6 && !memcmp(buf,"world!",6));
    }
    close(0);close(1);
    /* the byte protocol of Wine's services over a duplex pipe */
    assert(!horizon_pipe_pair(fd,1,0));
    check_scm_protocol();
    assert(horizon_pipe_write_r(&r,ends,"data",4)==4);
    close(0);
    assert(!peek(18) && written==18 && out[0]==4 && out[1]==4 && !out[3] && !memcmp(out+4,"da",2));
    assert(horizon_pipe_read_r(&r,ends+1,buf,4)==4 && peek(16)==HORIZON_STATUS_PIPE_BROKEN);
    close(1);
}
int main(void){
    alarm(50); /* a hang is a failure */
    check_crashpad();
    check_modes();
    check_peek();
    int fd[2]; char buf[12]; struct _reent r;
    for(int duplex=0;duplex<=1;duplex++){
        for(fail=0;fail<2;fail++){
                        assert(horizon_pipe_pair(fd,duplex,duplex)==-1 && fd[0]==-1 && fd[1]==-1);
            assert(!ends[0] && !ends[1] && !horizon_lifecycle.pipes);
        }
    }
    fail=-1;
    assert(!horizon_pipe(fd));
    /* A one-way pipe is as it was: one owner per direction, reads wait for all they asked for. */
    assert(!ends[0]->pipe->duplex && !ends[0]->outgoing && !ends[1]->outgoing && ends[0]->pipe==ends[1]->pipe);
    ends[0]->pipe->parked=(struct horizon_server_connection *)ends;
    assert(horizon_pipe_write_r(&r,ends+1,"ab",2)==2 && resumes==1 && !ends[0]->pipe->parked);
    assert(horizon_pipe_read_r(&r,ends,buf,2)==2 && !memcmp(buf,"ab",2));
    {
        pthread_t t;
        assert(!pthread_create(&t,NULL,late_write,ends+1));
        assert(horizon_pipe_write_r(&r,ends+1,"123",3)==3);
        assert(horizon_pipe_read_r(&r,ends,buf,6)==6 && !memcmp(buf,"123456",6));
        pthread_join(t,NULL);
        assert(!pthread_create(&t,NULL,send_bytes,ends+1));
        receive_bytes(ends);
        pthread_join(t,NULL);
    }
    assert(horizon_pipe_write_r(&r,ends,"x",1)==-1 && r.err==EBADF);
    assert(horizon_pipe_read_r(&r,ends+1,buf,1)==-1 && r.err==EBADF);
    assert(horizon_pipe_write_r(&r,ends+1,"a",1)==1 && horizon_pipe_read_r(&r,ends,buf,1)==1);
    close(0);close(1);
        assert(!horizon_pipe_pair(fd,1,1));
    static char large[65536];
    assert(horizon_pipe_write_r(&r,ends,large,65536)==-1 && r.err==EMSGSIZE);
    assert(horizon_pipe_write_r(&r,ends,"",0)==-1 && r.err==EOPNOTSUPP);
    assert(horizon_pipe_write_r(&r,ends,large,65531)==65531);
    assert(horizon_pipe_read_r(&r,ends+1,large,65536)==65531);
    for(int n=0;n<20000;n++){
        assert(horizon_pipe_write_r(&r,ends,"hello",5)==5);
        assert(horizon_pipe_write_r(&r,ends,"bye",3)==3);
        assert(horizon_pipe_read_r(&r,ends+1,buf,2)==2 && !memcmp(buf,"he",2));
        assert(horizon_pipe_read_r(&r,ends+1,buf,12)==3 && !memcmp(buf,"llo",3));
        assert(horizon_pipe_read_r(&r,ends+1,buf,12)==3 && !memcmp(buf,"bye",3));
    }
    assert(horizon_pipe_write_r(&r,ends+1,"back",4)==4);
    close(1);
    assert(horizon_pipe_read_r(&r,ends,buf,12)==4 && !memcmp(buf,"back",4));
    assert(!horizon_pipe_read_r(&r,ends,buf,12));
    close(0);
    assert(!horizon_lifecycle.pipes);
    for(int k=0;k<2;k++){
                assert(!horizon_pipe_pair(fd,1,0));
        assert(horizon_pipe_write_r(&r,ends,"ab",2)==2);
        assert(horizon_pipe_write_r(&r,ends+1,"c",1)==1);
        assert(horizon_pipe_read_r(&r,ends,buf,12)==1 && buf[0]=='c');
        assert(horizon_pipe_read_r(&r,ends+1,buf,12)==2 && !memcmp(buf,"ab",2));
        pthread_t threads[4];
        for(int i=0;i<4;i++)assert(!pthread_create(&threads[i],NULL,i<2?send_bytes:receive_bytes,ends+(i&1)));
        for(int i=0;i<4;i++)pthread_join(threads[i],NULL);
        close(k);
        assert(!horizon_pipe_read_r(&r,ends+1-k,buf,1));
        assert(horizon_pipe_write_r(&r,ends+1-k,"d",1)==-1 && r.err==EPIPE);
        close(1-k);
        assert(!horizon_lifecycle.pipes);
    }
}
"""
with tempfile.TemporaryDirectory() as tmp:
    rpc=(root/'programs/services/rpc.c').read_text()
    idl=(root/'include/wine/svcctl.idl').read_text()
    defines=re.findall(r'cpp_quote\("(#define SERVICE_(?:PROTOCOL_MAGIC|CONTROL_START|CONTROL_FORWARD_FLAG) .+?)"\)',idl)
    assert len(defines)==3
    wire=idl[idl.index('typedef struct service_start_info_t'):idl.index('} service_start_info;')+len('} service_start_info;')]
    sender=rpc[rpc.index('static BOOL process_send_command('):rpc.index('DWORD __cdecl svcctl_StartServiceW(')]
    (Path(tmp)/'wine_scm_send.inc').write_text('\n'.join(defines+[wire,sender]))
    for name,flags in (('address','address,undefined'),('thread','thread')):
        exe=Path(tmp)/name
        subprocess.run(['cc','-D_GNU_SOURCE','-g','-fshort-wchar','-I',Path(__file__).parent,'-I',tmp,'-I',root/'dlls/ntdll/unix','-pthread',
                        '-fsanitize='+flags,'-x','c','-','-o',exe],input=fixture,text=True,check=True)
        subprocess.run([exe],check=True,timeout=60)
print('Crashpad pipe, instance limits, duplicate handles, read modes, peek, close under a reader, '
      'service control round trips and one-way pipes passed')
