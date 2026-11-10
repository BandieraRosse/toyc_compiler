/* SPDX-License-Identifier: MIT */
#include "cscript.h"

struct Parser;
struct Parser {
    struct Context *ctx;
    char *p, *text;
    long number;
    int token, line, col, token_line, token_col, depth, functions;
};

static void parse_error(struct Parser *p, const char *message)
{
    struct Node at;
    at.line = p->token_line; at.col = p->token_col;
    cs_error(p->ctx, &at, message);
}

static void advance(struct Parser *p)
{
    if (*p->p == '\n') { p->line++; p->col = 1; }
    else p->col++;
    p->p++;
}

static int name_start(int c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_';
}

static void lex(struct Parser *p)
{
    char *start, *s;
    int c, length = 0, token;
    const char *words[] = {"let", "if", "else", "while", "fn", "return",
                           "true", "false", "null"};
    for (;;) {
        while (*p->p==' ' || *p->p=='\t' || *p->p=='\r' || *p->p=='\n') advance(p);
        if (p->p[0]=='/' && p->p[1]=='/') {
            while (*p->p && *p->p!='\n') advance(p);
        } else break;
    }
    p->token_line=p->line; p->token_col=p->col;
    p->text=NULL; p->number=0;
    c=*p->p;
    if (!c || p->ctx->error) { p->token=T_END; return; }
    start=p->p;
    if (name_start(c)) {
        while (name_start(*p->p) || (*p->p>='0' && *p->p<='9')) advance(p);
        p->text=cs_copy(p->ctx,start,p->p-start);
        p->token=T_NAME;
        for (int i=0;i<9;i++) if (!strcmp(words[i],p->text)) p->token=T_LET+i;
        return;
    }
    if (c>='0' && c<='9') {
        while (*p->p>='0' && *p->p<='9') {
            int digit=*p->p-'0';
            if (p->number > (9223372036854775807L-digit)/10) {
                parse_error(p,"integer literal out of range"); break;
            }
            p->number=p->number*10+digit; advance(p);
        }
        p->token=T_INT; return;
    }
    if (c=='"') {
        advance(p); start=p->p;
        while (*p->p && *p->p!='"') {
            if (*p->p=='\n' || *p->p=='\r') { parse_error(p,"newline in string"); break; }
            if (*p->p=='\\') {
                advance(p);
                if (!*p->p) break;
            }
            advance(p);
        }
        if (*p->p!='"') { parse_error(p,"unterminated string"); p->token=T_END; return; }
        s=cs_alloc(p->ctx,p->p-start+1);
        while (start<p->p) {
            c=*start++;
            if (c=='\\') {
                c=*start++;
                if (c=='n') c='\n';
                else if (c=='t') c='\t';
                else if (c=='r') c='\r';
                else if (c!='"' && c!='\\') parse_error(p,"unknown string escape");
            }
            s[length++]=c;
        }
        p->text=s; p->token=T_STRING; advance(p); return;
    }
    advance(p); token=c;
    if (*p->p=='=') {
        if (c=='=') token=T_EQ;
        if (c=='!') token=T_NE;
        if (c=='<') token=T_LE;
        if (c=='>') token=T_GE;
        if (token!=c) advance(p);
    }
    if (!strchr("(){};,+-*/%!=<>",c)) parse_error(p,"unexpected character");
    p->token=token;
}

static struct Node *node(struct Parser *p,int kind)
{
    struct Node *n=cs_alloc(p->ctx,sizeof(struct Node));
    n->kind=kind; n->line=p->token_line; n->col=p->token_col;
    return n;
}

static int parse_accept(struct Parser *p,int token)
{
    if (p->token!=token) return 0;
    lex(p); return 1;
}

static void expect(struct Parser *p,int token)
{
    if (!parse_accept(p,token)) parse_error(p,"unexpected token");
}

static struct Node *expression(struct Parser *p,int level);
static struct Node *statement(struct Parser *p);

static int precedence(int token)
{
    if (token==T_EQ || token==T_NE) return 1;
    if (token=='<' || token=='>' || token==T_LE || token==T_GE) return 2;
    if (token=='+' || token=='-') return 3;
    if (token=='*' || token=='/' || token=='%') return 4;
    return 0;
}

static struct Node *primary(struct Parser *p)
{
    struct Node *n=node(p,N_NULL), *call;
    int token=p->token;
    if (token==T_INT) { n->kind=N_INT; n->number=p->number; lex(p); }
    else if (token==T_STRING) { n->kind=N_STRING; n->text=p->text; lex(p); }
    else if (token==T_TRUE || token==T_FALSE) {
        n->kind=N_BOOL; n->number=token==T_TRUE; lex(p);
    } else if (token==T_NULL) lex(p);
    else if (token==T_NAME) { n->kind=N_NAME; n->text=p->text; lex(p); }
    else if (parse_accept(p,'(')) { n=expression(p,1); expect(p,')'); }
    else if (token=='-' || token=='!') {
        n->kind=N_UNARY; n->op=token; lex(p); n->a=expression(p,5);
    } else { parse_error(p,"expected expression"); return n; }
    while (!p->ctx->error && p->token=='(') {
        call=node(p,N_CALL); call->a=n; lex(p);
        if (p->token!=')') do {
            if (call->count==CS_ARGS) { parse_error(p,"too many arguments"); break; }
            call->args[call->count++]=expression(p,1);
        } while (parse_accept(p,','));
        expect(p,')'); n=call;
    }
    return n;
}

static struct Node *expression(struct Parser *p,int level)
{
    struct Node *left, *n;
    int prec;
    if (++p->depth>CS_DEPTH) {
        parse_error(p,"expression nesting limit exceeded"); p->depth--; return node(p,N_NULL);
    }
    left=primary(p);
    while (!p->ctx->error && (prec=precedence(p->token))>=level) {
        n=node(p,N_BINARY); n->op=p->token; lex(p);
        n->a=left; n->b=expression(p,prec+1); left=n;
    }
    p->depth--;
    return left;
}

static struct Node *block(struct Parser *p)
{
    struct Node *n=node(p,N_BLOCK), *last=NULL, *item;
    expect(p,'{');
    while (!p->ctx->error && p->token!='}' && p->token!=T_END) {
        item=statement(p);
        if (last) last->next=item;
        else n->a=item;
        last=item;
    }
    expect(p,'}'); return n;
}

static struct Node *statement(struct Parser *p)
{
    struct Node *n=node(p,N_EXPR);
    if (++p->depth>CS_DEPTH) {
        parse_error(p,"statement nesting limit exceeded"); p->depth--; return n;
    }
    if (parse_accept(p,T_LET)) {
        n->kind=N_LET; n->text=p->text; expect(p,T_NAME); expect(p,'=');
        n->a=expression(p,1);
    } else if (parse_accept(p,T_IF)) {
        n->kind=N_IF; n->a=expression(p,1); n->b=block(p);
        if (parse_accept(p,T_ELSE)) n->c=p->token==T_IF ? statement(p) : block(p);
    } else if (parse_accept(p,T_WHILE)) {
        n->kind=N_WHILE; n->a=expression(p,1); n->b=block(p);
    } else if (parse_accept(p,T_FN)) {
        if (p->functions) parse_error(p,"only top-level functions are supported");
        n->kind=N_FN; n->text=p->text; expect(p,T_NAME); expect(p,'(');
        if (p->token!=')') do {
            struct Node *arg=node(p,N_NAME); arg->text=p->text; expect(p,T_NAME);
            if (n->count==CS_ARGS) { parse_error(p,"too many parameters"); break; }
            for (int i=0;i<n->count && !p->ctx->error;i++)
                if (!strcmp(n->args[i]->text,arg->text)) parse_error(p,"duplicate parameter");
            n->args[n->count++]=arg;
        } while (parse_accept(p,','));
        expect(p,')'); p->functions++; n->a=block(p); p->functions--;
    } else if (parse_accept(p,T_RETURN)) {
        n->kind=N_RETURN;
        if (!p->functions) parse_error(p,"return outside function");
        if (p->token!='}' && p->token!=';') n->a=expression(p,1);
    } else if (p->token=='{') n=block(p);
    else {
        n->a=expression(p,1);
        if (parse_accept(p,'=')) {
            if (n->a->kind!=N_NAME) parse_error(p,"assignment requires a variable");
            n->kind=N_ASSIGN; n->text=n->a->text; n->a=expression(p,1);
        }
    }
    parse_accept(p,';'); p->depth--; return n;
}

struct Node *cs_parse(struct Context *ctx)
{
    struct Parser p;
    struct Node *root, *last=NULL, *item;
    __memset(&p,0,sizeof(p)); p.ctx=ctx; p.p=ctx->source; p.line=1; p.col=1;
    lex(&p); root=node(&p,N_BLOCK);
    while (!ctx->error && p.token!=T_END) {
        item=statement(&p);
        if (last) last->next=item;
        else root->a=item;
        last=item;
    }
    return root;
}
