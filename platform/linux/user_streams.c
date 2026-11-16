/* SPDX-License-Identifier: MIT */
struct toy_stream_scope {int saved[2];};
void toy_stream_end(void *value)
{
    struct toy_stream_scope *s=value;if(!s)return;
    for(int i=0;i<2;i++)if(s->saved[i]>=0){syscall(33,s->saved[i],i);__close(s->saved[i]);}tlibc_free(s);
}
void *toy_stream_begin(const char *input,const char *output,int append)
{
    struct toy_stream_scope *s=tlibc_malloc(sizeof(*s));if(!s)return 0;s->saved[0]=s->saved[1]=-1;
    const char *paths[2];paths[0]=input;paths[1]=output;
    for(int i=0;i<2;i++)if(paths[i]){
        int fd=__openat(AT_FDCWD,paths[i],i?(O_WRONLY|O_CREAT|(append?O_APPEND:O_TRUNC)):O_RDONLY,0600);
        if(fd<0){toy_stream_end(s);return 0;}s->saved[i]=syscall(72,i,1030,3);
        int ok=s->saved[i]>=0&&syscall(33,fd,i)>=0;__close(fd);if(!ok){toy_stream_end(s);return 0;}
    }return s;
}
int toy_pipeline(int count,char **commands)
{
    int *pipes=tlibc_malloc(16*sizeof(int)),*children=tlibc_malloc(8*sizeof(int));int started=0,status=126;
    if(!pipes||!children||count<2||count>8)goto done;for(int i=0;i<16;i++)pipes[i]=-1;
    for(int i=0;i<count-1;i++)if(syscall(293,pipes+i*2,0x80000)<0)goto failed;
    for(int i=0;i<count;i++){
        long pid=syscall(57);
        if(!pid){
            if((i&&syscall(33,pipes[(i-1)*2],0)<0)||(i+1<count&&syscall(33,pipes[i*2+1],1)<0))__exit(126);
            for(int k=0;k<16;k++)if(pipes[k]>=0)__close(pipes[k]);
            char *argv[4];argv[0]="sh";argv[1]="-c";argv[2]=commands[i];argv[3]=0;syscall(59,"/proc/self/exe",argv,toy_environment);__exit(126);
        }
        if(pid<0)goto failed;children[started++]=pid;
    }status=0;goto wait_children;
failed:for(int i=0;i<started;i++)syscall(62,children[i],9);
wait_children:
    for(int i=0;i<16;i++)if(pipes[i]>=0)__close(pipes[i]);
    for(int i=0;i<started;i++){int code=0;long result;do{result=syscall(61,children[i],&code,0,0);}while(result==-4);
        if(!status&&i==count-1)status=result<0?126:(code&127)?128+(code&127):(code>>8)&255;}
done:tlibc_free(pipes);tlibc_free(children);return status;
}
