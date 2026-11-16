/* SPDX-License-Identifier: MIT
 * Opt-in accident prevention for SS. Not an OS security boundary: native code
 * can call Windows directly or change the environment. No API interception.
 */
WIN_IMPORT WinDword GetFileAttributesW(const WinChar *);
struct tool_guard_work {char root[8192],cwd[8192],path[8192];WinChar env[8192];};
static int tool_fold(int c){return c>='A'&&c<='Z'?c+32:c;}
static void tool_slashes(char *s){for(int i=0;s[i];i++)if(s[i]=='\\')s[i]='/';}
static int tool_inside(const char *path,const char *root)
{int i=0;while(root[i]){if(tool_fold(path[i])!=tool_fold(root[i]))return 0;i++;}return !path[i]||path[i]=='/';}
static int tool_component(const char *s,int n)
{
    if(!n||s[n-1]==' '||s[n-1]=='.')return 0;
    for(int i=0;i<n;i++)if((unsigned char)s[i]<32||s[i]==':'||s[i]=='*'||s[i]=='?'||s[i]=='"'||s[i]=='<'||s[i]=='>'||s[i]=='|')return 0;
    int end=0;while(end<n&&s[end]!='.')end++;
    if(end==3){int a=tool_fold(s[0]),b=tool_fold(s[1]),c=tool_fold(s[2]);
        if((a=='c'&&b=='o'&&c=='n')||(a=='p'&&b=='r'&&c=='n')||(a=='a'&&b=='u'&&c=='x')||(a=='n'&&b=='u'&&c=='l'))return 0;}
    if(end==4&&s[3]>='1'&&s[3]<='9'&&((tool_fold(s[0])=='c'&&tool_fold(s[1])=='o'&&tool_fold(s[2])=='m')||(tool_fold(s[0])=='l'&&tool_fold(s[1])=='p'&&tool_fold(s[2])=='t')))return 0;
    return 1;
}
static WinChar *tool_guard_wide(const char *input,int clamp)
{
    WinChar key[13]={'S','S','_','T','O','Y','C','_','R','O','O','T',0};
    WinDword size=GetEnvironmentVariableW(key,0,0);if(!size)return GetLastError()==203?tool_wide(input):0;
    struct tool_guard_work *w=tlibc_malloc(sizeof(*w));WinChar *result=0;
    if(!w||!input||!input[0]||size>8192)goto done;
    WinDword got=GetEnvironmentVariableW(key,w->env,8192);if(!got||got>=8192)goto done;
    if(!WideCharToMultiByte(65001,0,w->env,-1,w->root,8192,0,0))goto done;tool_slashes(w->root);
    int rootlen=strlen(w->root);while(rootlen>3&&w->root[rootlen-1]=='/')w->root[--rootlen]=0;
    if(rootlen<3||w->root[1]!=':'||w->root[2]!='/'||rootlen==3)goto done;
    int len=strlen(input);if(len>=8192)goto done;
    for(int i=0;i<=len;i++)w->path[i]=input[i];tool_slashes(w->path);
    if(w->path[0]=='/'&&w->path[1]=='/')goto done;
    const char *part=w->path;int used=rootlen;
    if(w->path[1]==':'){
        if(!tool_inside(w->path,w->root))goto done;part=w->path+rootlen;
    }else if(w->path[0]!='/'){
        got=GetCurrentDirectoryW(8192,w->env);if(!got||got>=8192)goto done;
        if(!WideCharToMultiByte(65001,0,w->env,-1,w->cwd,8192,0,0))goto done;tool_slashes(w->cwd);
        if(!tool_inside(w->cwd,w->root))goto done;used=strlen(w->cwd);
        for(int i=0;i<=used;i++)w->root[i]=w->cwd[i];
    }
    while(*part){while(*part=='/')part++;if(!*part)break;int n=0;while(part[n]&&part[n]!='/')n++;
        if(n==1&&part[0]=='.'){}
        else if(n==2&&part[0]=='.'&&part[1]=='.'){
            if(used==rootlen){if(!clamp)goto done;}else {while(used>rootlen&&w->root[used-1]!='/')used--;if(used>rootlen)used--;}
        }else{if(!tool_component(part,n)||used+n+2>=8192)goto done;w->root[used++]='/';for(int i=0;i<n;i++)w->root[used++]=part[i];}
        part+=n;w->root[used]=0;
    }
    w->root[used]=0;
    /* Check each existing component after lexical normalization. This prevents accidental traversal
     * through ordinary links, not adversarial link-replacement races/hardlinks. */
    for(int i=3;i<=used;i++)if(w->root[i]=='/'||!w->root[i]){
        char save=w->root[i];w->root[i]=0;WinChar *wide=tool_wide(w->root);w->root[i]=save;if(!wide)goto done;
        WinDword attr=GetFileAttributesW(wide),error=GetLastError();tlibc_free(wide);
        if(attr==0xffffffff){if(error==2||error==3)break;goto done;}if(attr&0x400)goto done;
    }
    result=tool_wide(w->root);
done:tlibc_free(w);if(!result)__eprintf("SS: path outside user root, unsupported path or link rejected\n");return result;
}
static WinChar *tool_file_wide(const char *path){return tool_guard_wide(path,0);}
static WinChar *tool_search_wide(const char *path)
{
    WinChar key[13]={'S','S','_','T','O','Y','C','_','R','O','O','T',0};
    if(!GetEnvironmentVariableW(key,0,0))return GetLastError()==203?tool_wide(path):0;
    char *item=tlibc_malloc(8192),*list=tlibc_malloc(8192),*resolved=tlibc_malloc(8192);WinChar *result=0,*wide=0;
    int start=0,at=0,used=0;if(!item||!list||!resolved)goto done;
    while(1){int end=!path[at]||path[at]==';'||path[at]==':';
        if(path[at]==':'&&at==start+1&&((path[start]>='a'&&path[start]<='z')||(path[start]>='A'&&path[start]<='Z'))&&(path[at+1]=='/'||path[at+1]=='\\'))end=0;
        if(end){int n=at-start;if(n>=8192)goto done;for(int i=0;i<n;i++)item[i]=path[start+i];item[n]=0;if(!n){item[0]='.';item[1]=0;}
            wide=tool_file_wide(item);if(!wide)goto done;
            if(!WideCharToMultiByte(65001,0,wide,-1,resolved,8192,0,0))goto done;tlibc_free(wide);wide=0;
            n=strlen(resolved);if(used+n+2>=8192)goto done;if(used)list[used++]=';';for(int i=0;i<n;i++)list[used++]=resolved[i];list[used]=0;
            if(!path[at])break;start=at+1;
        }at++;
    }
    result=tool_wide(list);
done:tlibc_free(wide);tlibc_free(item);tlibc_free(list);tlibc_free(resolved);return result;
}
