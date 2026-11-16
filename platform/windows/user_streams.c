/* SPDX-License-Identifier: MIT
 * Synchronous shell services, never called by a desktop window thread.
 * Pipeline endpoints are non-inheritable; each child receives only stdio.
 */
WIN_IMPORT int SetStdHandle(WinDword,WinHandle);
WIN_IMPORT int DuplicateHandle(WinHandle,WinHandle,WinHandle,WinHandle *,WinDword,int,WinDword);
WIN_IMPORT int CreatePipe(WinHandle *,WinHandle *,void *,WinDword);
WIN_IMPORT int SetHandleInformation(WinHandle,WinDword,WinDword);
WIN_IMPORT int InitializeProcThreadAttributeList(void *,WinDword,WinDword,size_t *);
WIN_IMPORT int UpdateProcThreadAttribute(void *,WinDword,size_t,void *,size_t,void *,void *);
WIN_IMPORT void DeleteProcThreadAttributeList(void *);
WIN_IMPORT int TerminateProcess(WinHandle,WinDword);
WIN_IMPORT WinHandle __win_CreateJobObjectW(void *,void *);
WIN_IMPORT int __win_SetInformationJobObject(WinHandle,int,void *,WinDword);
WIN_IMPORT int __win_AssignProcessToJobObject(WinHandle,WinHandle);
WIN_IMPORT WinDword __win_ResumeThread(WinHandle);
struct toy_stream_scope {WinHandle saved[2];int fd[2];};
void toy_stream_end(void *value)
{
    struct toy_stream_scope *s=value;if(!s)return;
    for(int i=0;i<2;i++)if(s->fd[i]>=0){SetStdHandle((WinDword)(-10-i),s->saved[i]);__close(s->fd[i]);}
    tlibc_free(s);
}
void *toy_stream_begin(const char *input,const char *output,int append)
{
    struct toy_stream_scope *s=tlibc_malloc(sizeof(*s));if(!s)return 0;
    s->fd[0]=s->fd[1]=-1;
    const char *paths[2];paths[0]=input;paths[1]=output;
    for(int i=0;i<2;i++)if(paths[i]){
        int flags=i?(O_WRONLY|O_CREAT|(append?O_APPEND:O_TRUNC)):O_RDONLY;
        s->fd[i]=__openat(AT_FDCWD,paths[i],flags,0600);s->saved[i]=GetStdHandle((WinDword)(-10-i));
        if(s->fd[i]<0||!SetHandleInformation(tool_handle(s->fd[i]),1,1)||!SetStdHandle((WinDword)(-10-i),tool_handle(s->fd[i]))){toy_stream_end(s);return 0;}
    }
    return s;
}
/* The caller lends three endpoints; this helper owns every duplicate and
 * startup attribute, and transfers only the process handle on success. */
static WinHandle toy_shell_start(const char *text,WinHandle input,WinHandle output,WinHandle job)
{
    WinChar *exe=tlibc_malloc(65536),*line=0;char *quoted=tlibc_malloc(65536);
    unsigned char *startup=tlibc_malloc(112),process[24]={0};WinHandle copies[3]={0,0,0},child=0;
    WinHandle source[3];source[0]=input;source[1]=output;source[2]=GetStdHandle((WinDword)-12);void *attributes=0;size_t size=0;int initialized=0,at=0;
    if(!exe||!quoted||!startup||!GetModuleFileNameW(0,exe,32768))goto done;
    /* argv[0] is cosmetic: executable is supplied independently. */
    const char *prefix="sh -c \"";while(prefix[at]){quoted[at]=prefix[at];at++;}
    for(int pos=0;text[pos];){int slash=0;while(text[pos]=='\\'){slash++;pos++;}if(text[pos]=='"'||!text[pos])slash*=2;
        while(slash--){if(at>65000)goto done;quoted[at++]='\\';}if(!text[pos])break;if(at>65000)goto done;
        if(text[pos]=='"')quoted[at++]='\\';quoted[at++]=text[pos++];}
    quoted[at++]='"';quoted[at]=0;line=tool_wide(quoted);if(!line)goto done;
    for(int i=0;i<3;i++)if(!DuplicateHandle((WinHandle)-1,source[i],(WinHandle)-1,&copies[i],0,1,2))goto done;
    InitializeProcThreadAttributeList(0,1,0,&size);attributes=tlibc_malloc(size);if(!attributes)goto done;
    if(!InitializeProcThreadAttributeList(attributes,1,0,&size))goto done;initialized=1;
    if(!UpdateProcThreadAttribute(attributes,0,0x20002,copies,24,0,0))goto done;
    __memset(startup,0,112);*(WinDword *)startup=112;*(WinDword *)(startup+60)=0x100;
    for(int i=0;i<3;i++)*(WinHandle *)(startup+80+i*8)=copies[i];*(void **)(startup+104)=attributes;
    if(CreateProcessW(exe,line,0,0,1,0x80004,0,0,startup,process)){
        WinHandle created=*(WinHandle *)process,thread=*(WinHandle *)(process+8);
        if(__win_AssignProcessToJobObject(job,created)&&__win_ResumeThread(thread)!=0xffffffff)child=created;
        else {TerminateProcess(created,126);CloseHandle(created);}CloseHandle(thread);
    }
done:
    for(int i=0;i<3;i++)if(copies[i])CloseHandle(copies[i]);if(initialized)DeleteProcThreadAttributeList(attributes);
    tlibc_free(attributes);tlibc_free(startup);tlibc_free(exe);tlibc_free(line);tlibc_free(quoted);return child;
}
int toy_pipeline(int count,char **commands)
{
    WinHandle *pipes=tlibc_malloc(16*sizeof(WinHandle)),*children=tlibc_malloc(8*sizeof(WinHandle)),job=0;int started=0,status=126;
    unsigned char limits[144]={0};*(WinDword *)(limits+16)=0x2000;
    if(!pipes||!children||count<2||count>8)goto done;
    __memset(pipes,0,16*sizeof(WinHandle));__memset(children,0,8*sizeof(WinHandle));
    job=__win_CreateJobObjectW(0,0);if(!job||!__win_SetInformationJobObject(job,9,limits,144))goto failed;
    for(int i=0;i<count-1;i++)if(!CreatePipe(&pipes[i*2],&pipes[i*2+1],0,0))goto failed;
    for(int i=0;i<count;i++){
        children[i]=toy_shell_start(commands[i],i?pipes[(i-1)*2]:GetStdHandle((WinDword)-10),i+1<count?pipes[i*2+1]:GetStdHandle((WinDword)-11),job);
        if(!children[i])goto failed;started++;
    }
    status=0;goto wait_children;
failed:
    if(job){CloseHandle(job);job=0;}
wait_children:
    for(int i=0;i<16;i++)if(pipes[i]){CloseHandle(pipes[i]);pipes[i]=0;}
    for(int i=0;i<started;i++){WinDword code=126;if(WaitForSingleObject(children[i],0xffffffff)==0)GetExitCodeProcess(children[i],&code);CloseHandle(children[i]);if(!status&&i==count-1)status=code;}
done:if(job)CloseHandle(job);tlibc_free(pipes);tlibc_free(children);return status;
}
