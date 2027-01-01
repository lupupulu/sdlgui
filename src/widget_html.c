/* SPDX-License-Identifier: LGPL-3.0-or-later */
#include <SDL3/SDL.h>
#include <SDL3_image/SDL_image.h>
#include <SDL3_ttf/SDL_ttf.h>
#include <stdlib.h>
#include <string.h>
#include "sdlgui_internal.h"
#include "selection.h"
#include "CDS/markuplang.h"

typedef struct {
    float size,indent;
    TTF_FontStyleFlags flags;
    const char *href,*lang;
    TTF_Direction direction;
    int code,pre;
}html_style_t;

typedef enum { TEXT_RUN,IMAGE_RUN,BREAK_RUN,GAP_RUN,RULE_RUN,QUOTE_START,QUOTE_END,PRE_START,PRE_END }run_kind_t;

typedef struct html_run_t{
    struct html_run_t *next;
    run_kind_t kind;
    float indent;
    TTF_Font *font;
    char *text,*href;
    SDL_Texture *image;
    float width,height;
    int code,placeholder,rtl;
    size_t start;
}html_run_t;

/* 保留原始文本和图片，宽度变化时只重建分行后的文字纹理和命中区域。 */
typedef struct html_piece_t{
    struct html_piece_t *next,*outer;
    SDL_FRect rect;
    SDL_Texture *texture;
    uint32_t background;
    const char *href;
    int owns_texture;
    selection_span_t span;
}html_piece_t;

typedef struct {
    widget_html_t *box;
    html_run_t **tail;
    int space;
}html_builder_t;

static const char *attribute(const html_element_t *node,const char *key){
    for(size_t i=0;i<node->size;i++){
        if(!strcmp(node->attr[i].key,key)){
            return node->attr[i].content;
        }
    }
    return NULL;
}

static const html_element_t *find_tag(const html_element_t *nodes,size_t count,const char *tag){
    for(size_t i=0;i<count;i++){
        if(nodes[i].tag&&!strcmp(nodes[i].tag,tag)){
            return &nodes[i];
        }
    }
    return NULL;
}

static void inherit_language(html_style_t *style,const html_element_t *node){
    const char *lang=attribute(node,"lang");
    const char *dir=attribute(node,"dir");
    if(lang){
        style->lang=lang;
    }
    if(dir){
        if(!SDL_strcasecmp(dir,"rtl")){
            style->direction=TTF_DIRECTION_RTL;
        }else if(!SDL_strcasecmp(dir,"ltr")){
            style->direction=TTF_DIRECTION_LTR;
        }else if(!SDL_strcasecmp(dir,"auto")){
            style->direction=TTF_DIRECTION_INVALID;
        }
    }
}

/* 主题字体在窗口之间共享，语言、方向和回退链只设置在本控件的副本上。 */
typedef struct html_font_t{
    struct html_font_t *next;
    TTF_Font *base,*font;
    char *lang;
    TTF_Direction direction;
    Uint32 script;
    unsigned tried;
}html_font_t;

static int language_is(const char *lang,const char *code){
    size_t n=strlen(code);
    return !SDL_strncasecmp(lang,code,n)&&(!lang[n]||lang[n]=='-');
}

static float html_scale(void){
    float scale=sdlgui_get_scale();
    return scale>0.0f?scale:1.0f;
}

static const char *script_font(Uint32 script,const char *lang){
    if(script==TTF_StringToTag("Arab")){
        return "Noto Sans Arabic";
    }
    if(script==TTF_StringToTag("Hebr")){
        return "Noto Sans Hebrew";
    }
    if(script==TTF_StringToTag("Hang")||language_is(lang,"ko")){
        return "Noto Sans CJK KR";
    }
    if(script==TTF_StringToTag("Hira")||script==TTF_StringToTag("Kana")||language_is(lang,"ja")){
        return "Noto Sans CJK JP";
    }
    if(language_is(lang,"zh-TW")||language_is(lang,"zh-Hant")||
        language_is(lang,"zh-HK")||language_is(lang,"zh-MO")){
        return "Noto Sans CJK TC";
    }
    return "Noto Sans CJK SC";
}

static TTF_Font *run_font(html_builder_t *b,html_style_t style,const char *text,int *rtl){
    const char *lang=style.lang?style.lang:"";
    Uint32 script=0,sample=0,cjk=0,cjk_script=0;
    for(const char *p=text;*p;){
        Uint32 ch=SDL_StepUTF8(&p,NULL);
        Uint32 value=TTF_GetGlyphScript(ch);
        if(value&&value!=TTF_StringToTag("Zyyy")&&value!=TTF_StringToTag("Zinh")){
            if(!script){
                script=value;
                sample=ch;
            }
            if(!cjk&&(value==TTF_StringToTag("Hani")||value==TTF_StringToTag("Hira")||
                value==TTF_StringToTag("Kana")||value==TTF_StringToTag("Hang")||
                value==TTF_StringToTag("Bopo"))){
                cjk=ch;
                cjk_script=value;
            }
        }
    }
    int reverse=script==TTF_StringToTag("Arab")||script==TTF_StringToTag("Hebr");
    *rtl=style.direction==TTF_DIRECTION_RTL||(style.direction==TTF_DIRECTION_INVALID&&reverse);
    TTF_Direction direction=*rtl?TTF_DIRECTION_RTL:TTF_DIRECTION_LTR;
    TTF_Font *base=theme_obtain_font_ex(style.code?"monospace":theme_get_font(TEXT_CONTEXT),style.size,style.flags);
    if(!base){
        return NULL;
    }
    /* 阿拉伯文需要在实际提供字形的字体上整段塑形。中文按元素的 lang
     * 选择地区字形，日文、韩文和繁体中文不能总是落到简体的回退字体。 */
    if(reverse){
        TTF_Font *local=theme_obtain_font_ex(script_font(script,lang),style.size,style.flags);
        if(local&&TTF_FontHasGlyph(local,sample?sample:(script==TTF_StringToTag("Arab")?0x627:0x5d0))){
            base=local;
        }
    }else if(cjk&&!style.code){
        TTF_Font *local=theme_obtain_font_ex(script_font(cjk_script,lang),style.size,style.flags);
        if(local&&TTF_FontHasGlyph(local,cjk)){
            base=local;
        }
    }
    html_font_t *entry=b->box->fonts;
    while(entry&&(entry->base!=base||entry->direction!=direction||entry->script!=script||strcmp(entry->lang,lang))){
        entry=entry->next;
    }
    if(!entry){
        entry=calloc(1,sizeof(*entry));
        if(!entry){
            return NULL;
        }
        entry->next=b->box->fonts;
        b->box->fonts=entry;
        entry->base=base;
        entry->direction=direction;
        entry->script=script;
        entry->lang=SDL_strdup(lang);
        entry->font=TTF_CopyFont(base);
        if(!entry->font||!entry->lang){
            return NULL;
        }
        if(*lang){
            TTF_SetFontLanguage(entry->font,lang);
        }
        if(script){
            TTF_SetFontScript(entry->font,script);
        }
        TTF_SetFontDirection(entry->font,direction);
    }
    for(const char *p=text;*p;){
        Uint32 ch=SDL_StepUTF8(&p,NULL);
        if(ch<32||TTF_FontHasGlyph(base,ch)){
            continue;
        }
        Uint32 missing=TTF_GetGlyphScript(ch);
        unsigned group=missing==TTF_StringToTag("Arab")?1:missing==TTF_StringToTag("Hebr")?2:
            ch<0x2e80?4:8;
        if(entry->tried&group){
            continue;
        }
        const char *names[]={group==4?"sans-serif":script_font(missing,lang),
            "Noto Sans CJK SC","Microsoft YaHei","PingFang SC","Arial",NULL};
        for(int i=0;names[i];i++){
            TTF_Font *font=theme_obtain_font_ex(names[i],style.size,style.flags);
            if(font&&font!=base&&TTF_FontHasGlyph(font,ch)&&TTF_AddFallbackFont(entry->font,font)){
                break;
            }
        }
        entry->tried|=group;
    }
    return entry->font;
}

static int add_run(html_builder_t *b,html_style_t style,run_kind_t kind,const char *text){
    html_run_t *run=calloc(1,sizeof(*run));
    if(!run){
        return 0;
    }
    *b->tail=run;
    b->tail=&run->next;
    run->kind=kind;
    run->indent=style.indent;
    run->code=style.code;
    run->rtl=style.direction==TTF_DIRECTION_RTL;
    if(kind!=TEXT_RUN&&kind!=IMAGE_RUN){
        b->space=0;
        return 1;
    }
    if(style.href&&!(run->href=SDL_strdup(style.href))){
        return 0;
    }
    if(kind==IMAGE_RUN){
        b->space=0;
        return 1;
    }
    run->font=run_font(b,style,text,&run->rtl);
    if(!run->font||!(run->text=SDL_malloc(strlen(text)+2))){
        return 0;
    }
    char *out=run->text;
    for(;*text;text++){
        if(!style.pre&&strchr(" \t\r\n\f",*text)){
            b->space=1;
            continue;
        }
        if(b->space){
            *out++=' ';
            b->space=0;
        }
        *out++=*text;
    }
    *out=0;
    return 1;
}

/* HTML 图片尺寸使用正整数像素。未指定的一边从原图比例推导。 */
static float image_dimension(const html_element_t *node,const char *key){
    const char *s=attribute(node,key);
    if(!s||!*s){
        return 0;
    }
    unsigned value=0;
    for(;*s;s++){
        if(*s<'0'||*s>'9'||value>6553){
            return 0;
        }
        value=value*10+(*s-'0');
    }
    return value<=65535?(float)value:0;
}

static int svg_name(const char *name,const char *const *names){
    for(int i=0;names[i];i++){
        if(!strcmp(name,names[i])){
            return 1;
        }
    }
    return 0;
}

/* CDS 将属性名统一为小写。只恢复几何图形及其绘制属性，不传递外部引用。 */
static int svg_write(SDL_IOStream *io,const html_element_t *node){
    static const char *const tags[]={"svg","g","path","rect","circle","ellipse","line","polyline","polygon",NULL};
    static const char *const attrs[]={
        "width","height","viewbox","x","y","x1","x2","y1","y2","cx","cy","r","rx","ry","d",
        "points","transform","fill","fill-rule","opacity","fill-opacity","stroke","stroke-width",
        "stroke-opacity","stroke-linecap","stroke-linejoin",NULL
    };
    if(!node->tag||!svg_name(node->tag,tags)){
        return 1;
    }
    if(!SDL_IOprintf(io,"<%s",node->tag)){
        return 0;
    }
    for(size_t i=0;i<node->size;i++){
        const char *key=node->attr[i].key;
        const char *value=node->attr[i].content;
        if(!value||!svg_name(key,attrs)||strpbrk(value,"<>&\"'")||SDL_strcasestr(value,"url(")){
            continue;
        }
        if(!strcmp(key,"viewbox")){
            key="viewBox";
        }
        if(!SDL_strcasecmp(value,"currentColor")){
            if(!SDL_IOprintf(io," %s=\"#%06x\"",key,theme_get_text_color(TEXT_CONTEXT)>>8)){
                return 0;
            }
        }else if(!SDL_IOprintf(io," %s=\"%s\"",key,value)){
            return 0;
        }
    }
    if(!SDL_IOprintf(io,">")){
        return 0;
    }
    for(size_t i=0;i<node->content_size;i++){
        if(!svg_write(io,&node->content[i])){
            return 0;
        }
    }
    return SDL_IOprintf(io,"</%s>",node->tag)>0;
}

static SDL_Texture *inline_svg(const html_element_t *node,float w,float h,float scale){
    SDL_IOStream *io=SDL_IOFromDynamicMem();
    if(!io){
        return NULL;
    }
    SDL_Surface *surface=NULL;
    if(svg_write(io,node)&&SDL_SeekIO(io,0,SDL_IO_SEEK_SET)==0){
        int width=w>0?(int)SDL_max(1.0f,SDL_min(w*scale,2048.0f)):0;
        int height=h>0?(int)SDL_max(1.0f,SDL_min(h*scale,2048.0f)):0;
        surface=IMG_LoadSizedSVG_IO(io,width,height);
    }
    SDL_CloseIO(io);
    if(!surface){
        return NULL;
    }
    SDL_Texture *texture=SDL_CreateTextureFromSurface(sdlgui_get_renderer(),surface);
    SDL_DestroySurface(surface);
    return texture;
}

static int build_image(html_builder_t *b,const html_element_t *node,html_style_t style){
    html_run_t **slot=b->tail;
    if(!add_run(b,style,IMAGE_RUN,NULL)){
        return 0;
    }
    html_run_t *run=*slot;
    const char *src=attribute(node,"src");
    const char *alt=attribute(node,"alt");
    run->width=image_dimension(node,"width");
    run->height=image_dimension(node,"height");
    float scale=html_scale();
    if(!strcmp(node->tag,"svg")){
        run->image=inline_svg(node,run->width,run->height,scale);
    }else if(src&&*src&&!strstr(src,"://")){
        run->image=IMG_LoadTexture(sdlgui_get_renderer(),src);
    }
    if(!run->image){
        run->placeholder=1;
        b->space=1;
    }
    float natural_w=run->image?run->image->w/scale:theme_get_text_size(TEXT_CONTEXT)*2;
    float natural_h=run->image?run->image->h/scale:natural_w;
    if(!run->width){
        run->width=run->height?run->height*natural_w/natural_h:natural_w;
    }
    if(!run->height){
        run->height=run->width*natural_h/natural_w;
    }
    return run->image||!alt||add_run(b,style,TEXT_RUN,alt);
}

static int build_nodes(html_builder_t *b,const html_element_t *nodes,size_t count,html_style_t style,int ordered);

static int build_element(html_builder_t *b,const html_element_t *node,html_style_t style,size_t number){
    const char *tag=node->tag;
    if(!tag||!strcmp(tag,"head")||!strcmp(tag,"script")||!strcmp(tag,"style")||
        !strcmp(tag,"title")||!strcmp(tag,"meta")||!strcmp(tag,"link")||!strcmp(tag,"base")||
        !strcmp(tag,"template")||!strcmp(tag,"iframe")){
        return 1;
    }
    inherit_language(&style,node);
    if(!strcmp(tag,"img")||!strcmp(tag,"svg")){
        return build_image(b,node,style);
    }
    if(!strcmp(tag,"br")||!strcmp(tag,"hr")){
        return add_run(b,style,*tag=='b'?BREAK_RUN:RULE_RUN,NULL);
    }
    int pre=!strcmp(tag,"pre")&&!style.pre;
    int quote=!strcmp(tag,"blockquote");
    int item=!strcmp(tag,"li");
    int ordered=!strcmp(tag,"ol");
    int heading=tag[0]=='h'&&tag[1]>='1'&&tag[1]<='6'&&!tag[2];
    int block=heading||quote||ordered||!strcmp(tag,"ul")||!strcmp(tag,"p")||
        !strcmp(tag,"pre")||!strcmp(tag,"div")||!strcmp(tag,"main")||!strcmp(tag,"section")||
        !strcmp(tag,"article")||!strcmp(tag,"header")||!strcmp(tag,"footer")||!strcmp(tag,"nav")||
        !strcmp(tag,"aside")||!strcmp(tag,"figure")||!strcmp(tag,"figcaption");
    if((block||item)&&!add_run(b,style,GAP_RUN,NULL)){
        return 0;
    }
    if(heading){
        style.size*=2.0f-0.2f*(tag[1]-'1');
    }
    if(heading||!strcmp(tag,"b")||!strcmp(tag,"strong")){
        style.flags|=TTF_STYLE_BOLD;
    }else if(!strcmp(tag,"i")||!strcmp(tag,"em")){
        style.flags|=TTF_STYLE_ITALIC;
    }else if(!strcmp(tag,"del")||!strcmp(tag,"s")||!strcmp(tag,"strike")){
        style.flags|=TTF_STYLE_STRIKETHROUGH;
    }else if(!strcmp(tag,"a")){
        style.href=attribute(node,"href");
        if(style.href){
            style.flags|=TTF_STYLE_UNDERLINE;
        }
    }else if(!strcmp(tag,"code")||!strcmp(tag,"pre")){
        style.code=1;
        style.pre|=!strcmp(tag,"pre");
    }else if(quote){
        if(!add_run(b,style,QUOTE_START,NULL)){
            return 0;
        }
        style.indent+=style.size;
    }else if(item){
        char marker[32]="•";
        if(number){
            SDL_snprintf(marker,sizeof(marker),"%zu.",number);
        }
        if(!add_run(b,style,TEXT_RUN,marker)){
            return 0;
        }
        style.indent+=style.size*1.6f;
        b->space=1;
    }
    if(pre&&!add_run(b,style,PRE_START,NULL)){
        return 0;
    }
    if(!build_nodes(b,node->content,node->content_size,style,ordered)){
        return 0;
    }
    if(pre&&!add_run(b,style,PRE_END,NULL)){
        return 0;
    }
    if(quote&&!add_run(b,style,QUOTE_END,NULL)){
        return 0;
    }
    return !(block||item)||add_run(b,style,GAP_RUN,NULL);
}

static int build_nodes(html_builder_t *b,const html_element_t *nodes,size_t count,html_style_t style,int ordered){
    size_t number=0;
    for(size_t i=0;i<count;i++){
        const html_element_t *node=&nodes[i];
        if(node->type==HTML_STRING){
            if(!add_run(b,style,TEXT_RUN,node->text)){
                return 0;
            }
        }else{
            if(ordered&&node->tag&&!strcmp(node->tag,"li")){
                number++;
            }
            if(!build_element(b,node,style,number)){
                return 0;
            }
        }
    }
    return 1;
}

/* 在自动折行前记录字节位置，复制时只保留源文档中的换行。 */
static int build_plain_text(widget_html_t *box){
    size_t capacity=1;
    for(html_run_t *run=box->runs;run;run=run->next){
        size_t length=run->text?strlen(run->text):1;
        if(length>SIZE_MAX-capacity){
            return 0;
        }
        capacity+=length;
    }
    char *text=SDL_malloc(capacity);
    if(!text){
        return 0;
    }
    size_t used=0;
    for(html_run_t *run=box->runs;run;run=run->next){
        run->start=used;
        if(run->text){
            size_t length=strlen(run->text);
            memcpy(text+used,run->text,length);
            used+=length;
        }else if(run->kind==BREAK_RUN||
            ((run->kind==GAP_RUN||run->kind==RULE_RUN)&&used&&text[used-1]!='\n')){
            text[used++]='\n';
        }
    }
    text[used]=0;
    box->text=(draft_text_t){
        .parent=(sublayout_t *)box,.type=draft_text_type,.context=text,.selectable=1,.can_enter=1
    };
    return 1;
}

typedef struct {
    html_piece_t **tail;
    html_piece_t *quote,*pre;
    selection_span_t **span_tail;
    float padding;
    float width,x,y,height,gap;
    int line_rtl;
}html_flow_t;

static html_piece_t *place(html_flow_t *f,float w,float h,uint32_t background){
    html_piece_t *piece=calloc(1,sizeof(*piece));
    if(piece){
        *f->tail=piece;
        f->tail=&piece->next;
        piece->rect=(SDL_FRect){.x=f->x,.y=f->y,.w=w,.h=h};
        piece->background=background;
    }
    return piece;
}

static void finish_line(html_flow_t *f,float minimum){
    f->y+=SDL_max(minimum,f->height);
    f->x=f->height=0;
}

static int flow_text(html_flow_t *f,html_run_t *run,float indent){
    uint32_t color=run->href?theme_color_or("html.link",theme_get_text_color(TEXT_CONTEXT)):theme_get_text_color(TEXT_CONTEXT);
    SDL_Color fg={color>>24,color>>16,color>>8,color};
    float scale=html_scale();
    const char *p=run->text;
    while(*p){
        if(*p=='\n'){
            finish_line(f,(float)TTF_GetFontHeight(run->font)/scale);
            p++;
            continue;
        }
        if(!f->height&&!run->code&&*p==' '){
            p++;
            continue;
        }
        if(!f->height){
            f->x=indent;
            f->line_rtl=run->rtl;
        }
        size_t length=strcspn(p,"\n"),fit=0;
        int available=(int)SDL_floorf((f->width-f->x)*scale);
        if(available>0&&!TTF_MeasureString(run->font,p,length,available,NULL,&fit)){
            return 0;
        }
        if(!fit&&f->height){
            finish_line(f,0);
            continue;
        }
        if(!fit){
            const char *next=p;
            SDL_StepUTF8(&next,NULL);
            fit=(size_t)(next-p);
        }else if(fit<length&&!run->code){
            size_t split=fit;
            while(split&&p[split]!=' '){
                split--;
            }
            if(split){
                fit=split;
            }
        }
        SDL_Surface *surface=TTF_RenderText_Blended(run->font,p,fit,fg);
        if(!surface){
            return 0;
        }
        html_piece_t *piece=place(f,surface->w/scale,surface->h/scale,run->code&&!f->pre?theme_color_or("html.code",theme_get_color("color.1")):0);
        if(piece){
            piece->texture=SDL_CreateTextureFromSurface(sdlgui_get_renderer(),surface);
            piece->owns_texture=1;
            piece->href=run->href;
        }
        SDL_DestroySurface(surface);
        if(!piece||!piece->texture){
            return 0;
        }
        selection_span_t *span=&piece->span;
        span->metrics=TTF_CreateText(NULL,run->font,p,fit);
        if(!span->metrics){
            return 0;
        }
        if(f->line_rtl){
            piece->rect.x=f->width-f->x-piece->rect.w;
        }
        span->rect=piece->rect;
        span->start=run->start+(size_t)(p-run->text);
        span->end=span->start+fit;
        *f->span_tail=span;
        f->span_tail=&span->next;
        f->height=SDL_max(f->height,piece->rect.h);
        f->x+=piece->rect.w;
        p+=fit;
        if(fit<length){
            finish_line(f,0);
        }
    }
    return 1;
}

static int flow_run(html_flow_t *f,html_run_t *run){
    float indent=SDL_min(run->indent,f->width*0.75f);
    if(f->pre){
        indent+=f->padding;
    }
    if(run->kind==TEXT_RUN){
        return flow_text(f,run,indent);
    }
    if(run->kind==IMAGE_RUN){
        float side=theme_get_text_size(TEXT_CONTEXT)*2;
        SDL_Texture *image=run->placeholder?theme_obtain_icon("lost",side):run->image;
        float w=SDL_min(run->width,f->width-indent);
        float h=run->height*(w/run->width);
        if(f->x+w>f->width){
            finish_line(f,0);
        }
        if(!f->height){
            f->x=indent;
            f->line_rtl=run->rtl;
        }
        html_piece_t *piece=place(f,w,h,0);
        if(!piece){
            return 0;
        }
        if(f->line_rtl){
            piece->rect.x=f->width-f->x-piece->rect.w;
        }
        piece->texture=image;
        piece->href=run->href;
        f->x+=w;
        /* 保留图片的实际纵横比，行高覆盖缩放后不足一个像素的底边。 */
        f->height=SDL_max(f->height,SDL_ceilf(piece->rect.h));
        return 1;
    }
    if(run->kind==PRE_START){
        f->x=indent;
        f->pre=place(f,f->width-indent,0,theme_color_or("html.code",theme_get_color("color.1")));
        if(!f->pre){
            return 0;
        }
        f->padding=SDL_min(SDL_max(6.0f,f->gap),(f->width-indent)*0.2f);
        f->width-=f->padding;
        f->y+=f->padding;
        return 1;
    }
    if(run->kind==PRE_END){
        finish_line(f,0);
        f->y+=f->padding;
        f->width+=f->padding;
        f->pre->rect.h=f->y-f->pre->rect.y;
        f->pre=NULL;
        f->y+=f->gap;
        return 1;
    }
    if(run->kind==BREAK_RUN){
        finish_line(f,theme_get_text_size(TEXT_CONTEXT));
        return 1;
    }
    if(f->height){
        finish_line(f,0);
        f->y+=f->gap;
    }
    if(run->kind==RULE_RUN){
        f->x=indent;
        if(!place(f,f->width-indent,1,theme_get_color("divider"))){
            return 0;
        }
        f->y+=1+f->gap;
    }else if(run->kind==QUOTE_START){
        f->x=indent;
        html_piece_t *bar=place(f,3,0,theme_color_or("html.link",theme_get_text_color(TEXT_CONTEXT)));
        if(!bar){
            return 0;
        }
        bar->outer=f->quote;
        f->quote=bar;
    }else if(run->kind==QUOTE_END){
        f->quote->rect.h=f->y-f->quote->rect.y;
        f->quote=f->quote->outer;
    }
    return 1;
}

static void clear_pieces(widget_html_t *box){
    selection_text_clear(&box->text);
    box->spans=NULL;
    while(box->pieces){
        html_piece_t *piece=box->pieces;
        box->pieces=piece->next;
        if(piece->owns_texture&&piece->texture){
            SDL_DestroyTexture(piece->texture);
        }
        if(piece->span.metrics){
            TTF_DestroyText(piece->span.metrics);
        }
        free(piece);
    }
}

static int reflow(widget_html_t *box){
    clear_pieces(box);
    box->cached_width=0;
    box->content_height=0;
    if(box->l.width<1){
        return 1;
    }
    html_flow_t flow={.width=box->l.width,.tail=&box->pieces,.span_tail=&box->spans,.gap=theme_get_size("html.gap")};
    for(html_run_t *run=box->runs;run;run=run->next){
        if(!flow_run(&flow,run)){
            clear_pieces(box);
            return 0;
        }
    }
    box->cached_width=box->l.width;
    box->content_height=flow.y+flow.height;
    return 1;
}

static const char *html_link_at(widget_html_t *box,SDL_FPoint point){
    for(html_piece_t *piece=box->pieces;piece;piece=piece->next){
        if(piece->href&&SDL_PointInRectFloat(&point,&piece->rect)){
            return piece->href;
        }
    }
    return NULL;
}

/* 只有指针在可视区域内且落在链接片段上时才显示手型，和文本框里的 URL 一致。 */
static void html_hover_cursor(widget_html_t *box){
    if(!box->l.mouse_inside){
        return;
    }
    float x=sdlgui_get_mouse_x(),y=sdlgui_get_mouse_y();
    if(x<box->l.x||x>=box->l.x+box->l.width||y<box->l.y||y>=box->l.y+box->l.height){
        return;
    }
    SDL_FPoint point={x-box->l.x,y-box->l.y+box->offset};
    if(!html_link_at(box,point)){
        return;
    }
    SDL_Cursor **cursor=&sdlgui_current->state->hand;
    if(!*cursor){
        *cursor=SDL_CreateSystemCursor(SDL_SYSTEM_CURSOR_POINTER);
    }
    if(*cursor){
        sdlgui_current->state->hover=*cursor;
    }
}

static void html_draw(widget_html_t *box){
    SDL_Rect old;
    int clipped;
    layout_t *l=&box->l;
    if(!layout_clip_begin(l->x,l->y,l->width,l->height,&old,&clipped)){
        return;
    }
    SDL_Renderer *renderer=sdlgui_get_renderer();
    for(html_piece_t *piece=box->pieces;piece;piece=piece->next){
        SDL_FRect rect=piece->rect;
        rect.x+=l->x;
        rect.y+=l->y-box->offset;
        if(rect.y+rect.h<=l->y||rect.y>=l->y+l->height){
            continue;
        }
        uint32_t c=piece->background;
        if(c){
            SDL_SetRenderDrawColor(renderer,c>>24,c>>16,c>>8,c);
            SDL_RenderFillRect(renderer,&rect);
        }
        if(piece->texture){
            SDL_RenderTexture(renderer,piece->texture,NULL,&rect);
        }
    }
    if(box->spans){
        box->text.cache_top=box->offset*html_scale();
        selection_spans_draw(&box->text,(SDL_FRect){l->x,l->y,l->width,l->height},box->spans);
    }
    html_hover_cursor(box);
    layout_clip_end(&old,clipped);
}

static void html_mouse(widget_html_t *box){
    int down=sdlgui_get_mouse_left()!=0;
    const char *href=NULL;
    if(box->l.mouse_inside){
        float limit=box->content_height-box->l.height;
        float wheel=sdlgui_get_mouse_wheel_y();
        if(limit>0&&wheel){
            box->offset=SDL_clamp(box->offset-wheel*theme_get_text_size(TEXT_CONTEXT)*3,0,limit);
            sdlgui_consume_wheel();
        }
        SDL_FPoint point={sdlgui_get_mouse_x()-box->l.x,sdlgui_get_mouse_y()-box->l.y+box->offset};
        href=html_link_at(box,point);
    }
    if(down&&!box->pressed){
        box->press_x=sdlgui_get_mouse_x();
        box->press_y=sdlgui_get_mouse_y();
    }
    if(SDL_fabsf(sdlgui_get_mouse_x()-box->press_x)>=3||SDL_fabsf(sdlgui_get_mouse_y()-box->press_y)>=3){
        box->pressed_link=NULL;
    }
    int clicked=!down&&box->pressed&&href&&href==box->pressed_link;
    if(!box->pressed||!down){
        box->pressed_link=down?href:NULL;
    }
    box->pressed=down;
    if(clicked&&box->on_link){
        box->on_link(href,box->data);
    }
}

static int html_event(void *p,layout_event_t ev,...){
    widget_html_t *box=p;
    switch(ev){
    case LAYOUT_EV_UPDATE:
        layout_update(box);
        if(box->cached_width!=box->l.width){
            reflow(box);
        }
        box->offset=SDL_max(0,SDL_min(box->offset,box->content_height-box->l.height));
        return 0;
    case LAYOUT_EV_DRAW: html_draw(box);return 0;
    case LAYOUT_EV_MOUSE_UPDATE: html_mouse(box);return 0;
    case LAYOUT_EV_CLEAR:
        clear_pieces(box);
        SDL_free(box->text.context);
        SDL_free((void *)box->title);
        while(box->fonts){
            html_font_t *entry=box->fonts;
            box->fonts=entry->next;
            if(entry->font){
                TTF_CloseFont(entry->font);
            }
            SDL_free(entry->lang);
            free(entry);
        }
        while(box->runs){
            html_run_t *run=box->runs;
            box->runs=run->next;
            SDL_free(run->text);
            SDL_free(run->href);
            if(run->image){
                SDL_DestroyTexture(run->image);
            }
            free(run);
        }
        return 0;
    default: return LAYOUT_EVENT_UNHANDLED;
    }
}

static int build_document(widget_html_t *box,const html_t *doc){
    html_builder_t builder={.box=box,.tail=&box->runs};
    html_style_t style={.size=theme_get_text_size(TEXT_CONTEXT)};
    const html_element_t *nodes=doc->elements;
    size_t count=doc->size;
    const html_element_t *root=find_tag(nodes,count,"html");
    if(root){
        inherit_language(&style,root);
        nodes=root->content;
        count=root->content_size;
    }
    const html_element_t *head=find_tag(nodes,count,"head");
    const html_element_t *title=head?find_tag(head->content,head->content_size,"title"):find_tag(nodes,count,"title");
    if(title&&title->content_size&&title->content[0].text){
        char *value=SDL_strdup(title->content[0].text);
        if(!value){
            return 0;
        }
        char *out=value;
        int space=0;
        for(const char *p=value;*p;p++){
            if(strchr(" \t\n\r\f",*p)){
                space=out!=value;
            }else{
                if(space){
                    *out++=' ';
                    space=0;
                }
                *out++=*p;
            }
        }
        *out=0;
        box->title=value;
    }
    const html_element_t *body=find_tag(nodes,count,"body");
    if(body){
        inherit_language(&style,body);
        nodes=body->content;
        count=body->content_size;
    }
    return build_nodes(&builder,nodes,count,style,0);
}

const layout_type_t widget_html_type[]={WIDGET_HTML,LAYOUT_DEFAULT,TYPE_END};

widget_html_t *widget_html_create_from_tree(void *parent,float w,float h,align_pos_t pos,align_size_t size,const void *tree){
    const html_t *doc=tree;
    if(!doc||w<=0||h<=0){
        return NULL;
    }
    widget_html_t *box=layout_create_typed(
        widget_html_type,sizeof(*box),parent?parent:layout_root_get(),w,h,html_event,pos,size
    );
    if(!box){
        return NULL;
    }
    if(!build_document(box,doc)||!build_plain_text(box)||!reflow(box)){
        layout_detach(&box->l);
        layout_delete(&box->l);
        return NULL;
    }
    return box;
}

widget_html_t *widget_html_create(void *parent,float w,float h,align_pos_t pos,align_size_t size,const char *html){
    html_t *doc=html_load_from(html);
    if(!doc){
        return NULL;
    }
    widget_html_t *box=widget_html_create_from_tree(parent,w,h,pos,size,doc);
    html_unload(doc);
    return box;
}
