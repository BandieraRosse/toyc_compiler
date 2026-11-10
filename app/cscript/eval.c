/* SPDX-License-Identifier: MIT */
#include "cscript.h"

struct Value cs_value(int type,long number)
{
    struct Value v;
    __memset(&v,0,sizeof(v)); v.type=type; v.number=number; return v;
}

static struct Binding *lookup(struct Env *env,const char *name)
{
    for (;env;env=env->parent)
        for (int i=0;i<env->count;i++)
            if (!strcmp(env->vars[i].name,name)) return &env->vars[i];
    return NULL;
}

static void define(struct Context *ctx,struct Env *env,char *name,struct Value value,struct Node *at)
{
    for (int i=0;i<env->count;i++) if (!strcmp(env->vars[i].name,name)) {
        cs_error(ctx,at,"duplicate variable or function"); return;
    }
    if (env->count==CS_LIMIT) { cs_error(ctx,at,"too many variables"); return; }
    env->vars[env->count].name=name;
    env->vars[env->count++].value=value;
}

static int truth(struct Value v)
{
    if (v.type==V_NULL) return 0;
    if (v.type==V_INT || v.type==V_BOOL) return v.number!=0;
    if (v.type==V_STRING) return v.text[0]!=0;
    return 1;
}

static struct Value builtin(struct Context *ctx,int id,struct Value *args,int count,struct Node *at)
{
    if (id==0) {
        char numbers[CS_ARGS][32];
        const char *parts[CS_ARGS];
        char *line;
        int length=1, used=0, written, offset=0;
        for (int i=0;i<count;i++) {
            struct Value v=args[i];
            if (v.type==V_INT) {
                snprintf(numbers[i],32,"%ld",v.number); parts[i]=numbers[i];
            } else if (v.type==V_BOOL) parts[i]=v.number?"true":"false";
            else if (v.type==V_STRING) parts[i]=v.text;
            else parts[i]=v.type==V_NULL?"null":"<function>";
            length+=strlen(parts[i])+(i?1:0);
        }
        line=tlibc_malloc(length);
        if (!line) { cs_error(ctx,at,"out of memory printing"); return cs_value(V_NULL,0); }
        for (int i=0;i<count;i++) {
            if (i) line[used++]=' ';
            written=strlen(parts[i]); memcpy(line+used,parts[i],written); used+=written;
        }
        line[used++]='\n';
        while (offset<used) {
            written=__write(1,line+offset,used-offset);
            if (written==-EINTR && !cs_interrupted) continue;
            if (written<=0) { cs_error(ctx,at,"console write failed"); break; }
            offset+=written;
        }
        tlibc_free(line); return cs_value(V_NULL,0);
    }
    if (count!=1) { cs_error(ctx,at,"expected one argument"); return cs_value(V_NULL,0); }
    if (id==1) {
        if (args[0].type!=V_STRING) cs_error(ctx,at,"play expects a string path");
        else return cs_value(V_BOOL,cs_play(ctx,args[0].text));
    } else if (id==2) {
        if (args[0].type!=V_FN || args[0].fn->count!=1)
            cs_error(ctx,at,"shell expects a function with one parameter");
        else return cs_value(V_INT,cs_shell(ctx,args[0],at));
    }
    return cs_value(V_NULL,0);
}

void cs_install(struct Context *ctx)
{
    define(ctx,&ctx->globals,"print",cs_value(V_BUILTIN,0),NULL);
    define(ctx,&ctx->globals,"play",cs_value(V_BUILTIN,1),NULL);
    define(ctx,&ctx->globals,"shell",cs_value(V_BUILTIN,2),NULL);
}

struct Value cs_call(struct Context *ctx,struct Value fn,struct Value *args,int count,struct Node *at)
{
    struct Env local;
    struct Value result=cs_value(V_NULL,0), saved=ctx->returned;
    int returning=ctx->returning;
    if (ctx->error) return result;
    if (fn.type==V_BUILTIN) return builtin(ctx,fn.number,args,count,at);
    if (fn.type!=V_FN) { cs_error(ctx,at,"value is not callable"); return result; }
    if (count!=fn.fn->count) { cs_error(ctx,at,"wrong number of arguments"); return result; }
    if (ctx->depth>=CS_DEPTH) { cs_error(ctx,at,"call depth limit exceeded"); return result; }
    __memset(&local,0,sizeof(local)); local.parent=&ctx->globals;
    for (int i=0;i<count;i++) define(ctx,&local,fn.fn->args[i]->text,args[i],at);
    ctx->depth++; ctx->returning=0;
    cs_eval(ctx,&local,fn.fn->a);
    if (ctx->returning) result=ctx->returned;
    ctx->returning=returning; ctx->returned=saved; ctx->depth--;
    if (ctx->error && at) __fprintf(2,"  called at %s:%d:%d\n",ctx->file,at->line,at->col);
    return result;
}

static struct Value binary(struct Context *ctx,struct Node *n,struct Value a,struct Value b)
{
    long x=a.number,y=b.number,r=0;
    int op=n->op, equal=0;
    if (op==T_EQ || op==T_NE) {
        if (a.type==b.type) {
            if (a.type==V_STRING) equal=!strcmp(a.text,b.text);
            else if (a.type==V_FN) equal=a.fn==b.fn;
            else equal=x==y;
        }
        return cs_value(V_BOOL,op==T_EQ?equal:!equal);
    }
    if (a.type!=V_INT || b.type!=V_INT) {
        cs_error(ctx,n,"operator expects integers"); return cs_value(V_NULL,0);
    }
    if (op=='<' || op=='>' || op==T_LE || op==T_GE) {
        if (op=='<') r=x<y;
        if (op=='>') r=x>y;
        if (op==T_LE) r=x<=y;
        if (op==T_GE) r=x>=y;
        return cs_value(V_BOOL,r);
    }
    if (op=='+') r=(unsigned long)x+(unsigned long)y;
    if (op=='-') r=(unsigned long)x-(unsigned long)y;
    if (op=='*') r=(unsigned long)x*(unsigned long)y;
    if (op=='/' || op=='%') {
        if (!y) cs_error(ctx,n,"division by zero");
        else if (x==(-9223372036854775807L-1) && y==-1)
            cs_error(ctx,n,"integer division overflow");
        else r=op=='/' ? x/y : x%y;
    }
    return cs_value(V_INT,r);
}

static struct Value evaluate(struct Context *ctx,struct Env *env,struct Node *n)
{
    struct Value v=cs_value(V_NULL,0), a, b, args[CS_ARGS];
    struct Binding *binding;
    struct Node *item;
    struct Env block;
    if (n->kind==N_INT) return cs_value(V_INT,n->number);
    if (n->kind==N_BOOL) return cs_value(V_BOOL,n->number);
    if (n->kind==N_STRING) { v.type=V_STRING; v.text=n->text; return v; }
    if (n->kind==N_NAME) {
        binding=lookup(env,n->text);
        if (!binding) cs_error(ctx,n,"undefined name");
        else v=binding->value;
    } else if (n->kind==N_CALL) {
        a=cs_eval(ctx,env,n->a);
        for (int i=0;i<n->count && !ctx->error;i++) args[i]=cs_eval(ctx,env,n->args[i]);
        v=cs_call(ctx,a,args,n->count,n);
    } else if (n->kind==N_BINARY) {
        a=cs_eval(ctx,env,n->a); b=cs_eval(ctx,env,n->b);
        if (!ctx->error) v=binary(ctx,n,a,b);
    } else if (n->kind==N_UNARY) {
        a=cs_eval(ctx,env,n->a);
        if (n->op=='!') v=cs_value(V_BOOL,!truth(a));
        else if (a.type!=V_INT) cs_error(ctx,n,"unary minus expects integer");
        else v=cs_value(V_INT,0UL-(unsigned long)a.number);
    } else if (n->kind==N_LET) {
        a=cs_eval(ctx,env,n->a);
        if (!ctx->error) define(ctx,env,n->text,a,n);
    } else if (n->kind==N_ASSIGN) {
        a=cs_eval(ctx,env,n->a); binding=lookup(env,n->text);
        if (!binding) cs_error(ctx,n,"assignment to undefined variable");
        else if (!ctx->error) binding->value=a;
    } else if (n->kind==N_BLOCK) {
        __memset(&block,0,sizeof(block)); block.parent=env;
        for (item=n->a;item && !ctx->error && !ctx->returning;item=item->next)
            cs_eval(ctx,&block,item);
    } else if (n->kind==N_IF) {
        a=cs_eval(ctx,env,n->a);
        if (!ctx->error) cs_eval(ctx,env,truth(a)?n->b:n->c);
    } else if (n->kind==N_WHILE) {
        while (!ctx->error && !ctx->returning) {
            a=cs_eval(ctx,env,n->a);
            if (ctx->error || !truth(a)) break;
            cs_eval(ctx,env,n->b);
        }
    } else if (n->kind==N_FN) {
        if (env!=&ctx->globals) cs_error(ctx,n,"function must be declared at top level");
        else { v.type=V_FN; v.fn=n; define(ctx,env,n->text,v,n); }
    } else if (n->kind==N_RETURN) {
        ctx->returned=cs_eval(ctx,env,n->a); ctx->returning=1;
    } else if (n->kind==N_EXPR) v=cs_eval(ctx,env,n->a);
    return v;
}

struct Value cs_eval(struct Context *ctx,struct Env *env,struct Node *n)
{
    struct Value v=cs_value(V_NULL,0);
    if (!n || ctx->error) return v;
    if (cs_interrupted) { cs_error(ctx,n,"execution interrupted"); return v; }
    if (++ctx->eval_depth>CS_DEPTH*4) cs_error(ctx,n,"evaluation nesting limit exceeded");
    if (++ctx->steps>10000000) cs_error(ctx,n,"execution step limit exceeded");
    if (!ctx->error) v=evaluate(ctx,env,n);
    ctx->eval_depth--;
    return v;
}
