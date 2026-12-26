/*
 * Copyright (C) 2026 Zhang Cw
 *
 * This file is part of pacman-gui.
 *
 * pacman-gui is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * pacman-gui is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public License
 * along with pacman-gui.  If not, see <https://www.gnu.org/licenses/>.
 *
 * SPDX-License-Identifier: LGPL-3.0-or-later
 */

#include <stdint.h>
#include "fontlookup.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---- 读取 OpenType/TrueType 的 name 表，按 PostScript 名找 face 序号 ----
 * 系统字体只是一个 .ttc 文件时，需要告诉 SDL3_ttf 打开第几个 face，
 * 所以这里自己读 name 表。CoreText 和 Android 后端共用。 */
#if defined(SDLGUI_FONT_BACKEND_CORETEXT)||defined(SDLGUI_FONT_BACKEND_ANDROID)

static uint16_t font_read_be16(const uint8_t *p){
    return (uint16_t)(((uint16_t)p[0]<<8)|p[1]);
}

static uint32_t font_read_be32(const uint8_t *p){
    return ((uint32_t)p[0]<<24)|((uint32_t)p[1]<<16)|((uint32_t)p[2]<<8)|p[3];
}

static int font_read_at(FILE *fp,long offset,void *buffer,size_t size){
    return fseek(fp,offset,SEEK_SET)==0&&fread(buffer,1,size,fp)==size;
}

/* 把 name 表里的字符串转成 C 字符串；只接受 ASCII 的 PostScript 名 */
static int font_copy_name(const uint8_t *raw,uint16_t length,int wide,char *out,size_t out_size){
    size_t n=0;
    if(wide){
        for(uint32_t i=0;i+1<length;i+=2){
            uint16_t ch=font_read_be16(raw+i);
            if(ch==0){
                continue;
            }
            if(ch>0x7F||n+1>=out_size){
                return 0;
            }
            out[n++]=(char)ch;
        }
    }else{
        for(uint32_t i=0;i<length;i++){
            if(raw[i]>0x7F||n+1>=out_size){
                return 0;
            }
            out[n++]=(char)raw[i];
        }
    }
    out[n]='\0';
    return n>0;
}

static int font_sfnt_ps_name(FILE *fp,long base,char *out,size_t out_size){
    uint8_t header[12];
    if(!font_read_at(fp,base,header,sizeof(header))){
        return 0;
    }

    uint16_t tables=font_read_be16(header+4);
    if(tables==0||tables>512){
        return 0;
    }

    long name_offset=-1;
    for(uint32_t i=0;i<tables;i++){
        uint8_t record[16];
        if(!font_read_at(fp,base+12+(long)i*16,record,sizeof(record))){
            return 0;
        }
        if(memcmp(record,"name",4)==0){
            name_offset=(long)font_read_be32(record+8);
            break;
        }
    }
    if(name_offset<0){
        return 0;
    }

    uint8_t table[6];
    if(!font_read_at(fp,name_offset,table,sizeof(table))){
        return 0;
    }
    uint16_t count=font_read_be16(table+2);
    uint16_t storage=font_read_be16(table+4);
    if(count==0||count>1024){
        return 0;
    }

    uint8_t best_rank=0;
    long best_offset=0;
    uint16_t best_length=0;

    for(uint32_t i=0;i<count;i++){
        uint8_t record[12];
        if(!font_read_at(fp,name_offset+6+(long)i*12,record,sizeof(record))){
            return 0;
        }
        uint16_t platform=font_read_be16(record);
        uint16_t name_id=font_read_be16(record+6);
        uint16_t length=font_read_be16(record+8);
        uint16_t offset=font_read_be16(record+10);
        if(name_id!=6||length==0||length>512){
            continue;
        }

        /* Windows/Unicode 的 UTF-16BE 优先，Mac Roman 次之 */
        uint8_t rank=(platform==3||platform==0)?2:(platform==1?1:0);
        if(rank>best_rank){
            best_rank=rank;
            best_offset=name_offset+(long)storage+offset;
            best_length=length;
        }
    }
    if(best_rank==0){
        return 0;
    }

    uint8_t raw[512];
    if(!font_read_at(fp,best_offset,raw,best_length)){
        return 0;
    }
    return font_copy_name(raw,best_length,best_rank==2,out,out_size);
}

#if defined(SDLGUI_FONT_BACKEND_CORETEXT)
/* 不是字体集合时返回 0；找不到匹配的 PostScript 名时也返回 0 */
static int font_face_index(const char *path,const char *ps_name){
    if(path==NULL||ps_name==NULL||ps_name[0]=='\0'){
        return 0;
    }

    FILE *fp=fopen(path,"rb");
    if(fp==NULL){
        return 0;
    }

    int index=0;
    uint8_t header[12];
    if(font_read_at(fp,0,header,sizeof(header))&&memcmp(header,"ttcf",4)==0){
        uint32_t count=font_read_be32(header+8);
        if(count>256){
            count=256;
        }
        for(uint32_t i=0;i<count;i++){
            uint8_t offset[4];
            if(!font_read_at(fp,12+(long)i*4,offset,sizeof(offset))){
                break;
            }
            char name[256];
            if(font_sfnt_ps_name(fp,(long)font_read_be32(offset),name,sizeof(name))&&strcmp(name,ps_name)==0){
                index=(int)i;
                break;
            }
        }
    }

    fclose(fp);
    return index;
}
#endif
#endif

#ifdef SDLGUI_FONT_BACKEND_WINDOWS
#include <SDL3/SDL.h>
#include <unistd.h>

char *sdlgui_font_lookup(const font_desc_t *desc,int *index,TTF_FontStyleFlags *matched){
    const char *name=desc->family;
    *matched=0;
    if(index!=NULL){
        *index=0;
    }
    static const char *const sans[]={"segoeui.ttf","segoeuib.ttf","segoeuii.ttf","segoeuiz.ttf"};
    static const char *const mono[]={"consola.ttf","consolab.ttf","consolai.ttf","consolaz.ttf"};
    static const char *const serif[]={"times.ttf","timesbd.ttf","timesi.ttf","timesbi.ttf"};
    const char *const *files=sans;
    if(strcmp(name,"monospace")==0){
        files=mono;
    }else if(strcmp(name,"serif")==0){
        files=serif;
    }
    const char *dir=getenv("WINDIR");
    char path[1024];
    unsigned variant=desc->style&(TTF_STYLE_BOLD|TTF_STYLE_ITALIC);
    for(;;){
        snprintf(path,sizeof(path),"%s/Fonts/%s",dir!=NULL?dir:"C:/Windows",files[variant]);
        if(access(path,R_OK)==0){
            *matched=variant;
            return strdup(path);
        }
        if(variant==0){
            break;
        }
        variant=(variant-1)&desc->style;
    }
    /* Wine 的默认前缀可能没有 Windows 系统字体。 */
    const char *base=SDL_GetBasePath();
    if(base==NULL){
        return NULL;
    }
    snprintf(path,sizeof(path),"%sassets/NotoSans-Regular.ttf",base);
    return access(path,R_OK)==0?strdup(path):NULL;
}
#elif defined(SDLGUI_FONT_BACKEND_CORETEXT)

#include <CoreFoundation/CoreFoundation.h>
#include <CoreText/CoreText.h>
#include <strings.h>

/* ---- CoreText 解析 ---- */

static CFStringRef font_cfstring(const char *text){
    if(text==NULL){
        return NULL;
    }
    return CFStringCreateWithCString(kCFAllocatorDefault,text,kCFStringEncodingUTF8);
}

static char *font_cfstring_copy(CFStringRef string){
    if(string==NULL){
        return NULL;
    }
    CFIndex max=CFStringGetMaximumSizeForEncoding(CFStringGetLength(string),kCFStringEncodingUTF8)+1;
    if(max<=1){
        return NULL;
    }
    char *buffer=malloc((size_t)max);
    if(buffer==NULL){
        return NULL;
    }
    if(!CFStringGetCString(string,buffer,max,kCFStringEncodingUTF8)){
        free(buffer);
        return NULL;
    }
    return buffer;
}

static char *font_trim(char *text){
    while(*text==' '||*text=='\t'){
        text++;
    }
    char *end=text+strlen(text);
    while(end>text&&(end[-1]==' '||end[-1]=='\t')){
        *--end='\0';
    }
    return text;
}

static int font_contains_case(const char *text,const char *word){
    size_t length=strlen(word);
    for(;*text!='\0';text++){
        if(strncasecmp(text,word,length)==0){
            return 1;
        }
    }
    return 0;
}

/* 通用族名映射到 macOS 的系统字体；返回 NULL 表示使用 ui_type */
static const char *font_generic_family(const char *family,CTFontUIFontType *ui_type){
    if(strcasecmp(family,"monospace")==0||strcasecmp(family,"mono")==0||
       strcasecmp(family,"fixed")==0||strcasecmp(family,"fixed-pitch")==0){
        *ui_type=kCTFontUIFontUserFixedPitch;
        return NULL;
    }
    if(strcasecmp(family,"sans-serif")==0||strcasecmp(family,"sans")==0||
       strcasecmp(family,"system-ui")==0||strcasecmp(family,"ui")==0){
        *ui_type=kCTFontUIFontSystem;
        return NULL;
    }
    if(strcasecmp(family,"serif")==0){
        return "Times New Roman";
    }
    if(strcasecmp(family,"cursive")==0){
        return "Apple Chancery";
    }
    if(strcasecmp(family,"fantasy")==0){
        return "Papyrus";
    }
    return family;
}

static CTFontRef font_apply_traits(CTFontRef font,const char *style){
    if(font==NULL||style==NULL||style[0]=='\0'){
        return font;
    }

    CTFontSymbolicTraits traits=0;
    if((font_contains_case(style,"bold")&&!font_contains_case(style,"semi"))||
        font_contains_case(style,"black")){
        traits|=kCTFontBoldTrait;
    }
    if(font_contains_case(style,"italic")||font_contains_case(style,"oblique")){
        traits|=kCTFontItalicTrait;
    }
    if(traits==0){
        return font;
    }

    CTFontRef styled=CTFontCreateCopyWithSymbolicTraits(font,12.0,NULL,traits,traits);
    if(styled==NULL){
        return font;
    }
    CFRelease(font);
    return styled;
}

static CTFontRef font_create(CFStringRef family,CFStringRef style){
    if(family==NULL){
        return NULL;
    }

    CFMutableDictionaryRef attributes=CFDictionaryCreateMutable(
        kCFAllocatorDefault,0,&kCFTypeDictionaryKeyCallBacks,&kCFTypeDictionaryValueCallBacks);
    if(attributes==NULL){
        return NULL;
    }
    CFDictionarySetValue(attributes,kCTFontFamilyNameAttribute,family);
    if(style!=NULL){
        CFDictionarySetValue(attributes,kCTFontStyleNameAttribute,style);
    }

    CTFontDescriptorRef descriptor=CTFontDescriptorCreateWithAttributes(attributes);
    CFRelease(attributes);
    if(descriptor==NULL){
        return NULL;
    }

    CTFontDescriptorRef match=CTFontDescriptorCreateMatchingFontDescriptor(descriptor,NULL);
    CTFontRef font=CTFontCreateWithFontDescriptor(match!=NULL?match:descriptor,12.0,NULL);

    if(match!=NULL){
        CFRelease(match);
    }
    CFRelease(descriptor);
    return font;
}

static CTFontRef font_create_for_spec(const char *family,const char *style){
    CTFontUIFontType ui_type=0;
    const char *mapped=font_generic_family(family,&ui_type);
    CTFontRef font=NULL;

    if(mapped==NULL){
        font=CTFontCreateUIFontForLanguage(ui_type,12.0,NULL);
    }else{
        CFStringRef family_cf=font_cfstring(mapped);
        CFStringRef style_cf=font_cfstring((style!=NULL&&style[0]!='\0')?style:NULL);
        if(family_cf!=NULL){
            if(style_cf!=NULL){
                font=font_create(family_cf,style_cf);
                if(font!=NULL){
                    /* 已经按 style 精确匹配到，不再叠加 traits */
                    CFRelease(style_cf);
                    CFRelease(family_cf);
                    return font;
                }
            }
            font=font_create(family_cf,NULL);
            if(font==NULL){
                /* 未知族名交给 CoreText 做最后的回退 */
                font=CTFontCreateWithName(family_cf,12.0,NULL);
            }
            if(font!=NULL){
                font=font_apply_traits(font,style);
            }
            if(style_cf!=NULL){
                CFRelease(style_cf);
            }
            CFRelease(family_cf);
        }
        return font;
    }

    if(font!=NULL){
        font=font_apply_traits(font,style);
    }
    return font;
}

/* 从字体取文件路径，并补齐 .ttc 的 face 序号 */
static char *font_copy_file(CTFontRef font,int *index){
    if(font==NULL){
        return NULL;
    }

    CTFontDescriptorRef descriptor=CTFontCopyFontDescriptor(font);
    if(descriptor==NULL){
        return NULL;
    }
    CFTypeRef value=CTFontDescriptorCopyAttribute(descriptor,kCTFontURLAttribute);
    CFRelease(descriptor);
    if(value==NULL){
        return NULL;
    }

    char *path=NULL;
    if(CFGetTypeID(value)==CFURLGetTypeID()){
        CFStringRef file_path=CFURLCopyFileSystemPath((CFURLRef)value,kCFURLPOSIXPathStyle);
        if(file_path!=NULL){
            path=font_cfstring_copy(file_path);
            CFRelease(file_path);
        }
    }
    CFRelease(value);
    if(path==NULL){
        return NULL;
    }

    if(index!=NULL){
        *index=0;
        CFStringRef ps_name=CTFontCopyPostScriptName(font);
        if(ps_name!=NULL){
            char *ps=font_cfstring_copy(ps_name);
            if(ps!=NULL){
                *index=font_face_index(path,ps);
                free(ps);
            }
            CFRelease(ps_name);
        }
    }
    return path;
}

char *sdlgui_font_lookup(const font_desc_t *desc,int *index,TTF_FontStyleFlags *matched){
    const char *name=desc->family;
    *matched=0;
    if(index!=NULL){
        *index=0;
    }
    if(name==NULL||name[0]=='\0'){
        return NULL;
    }

    size_t length=strlen(name);
    char *spec=malloc(length+1);
    if(spec==NULL){
        return NULL;
    }
    memcpy(spec,name,length+1);

    /* 只认识 fontconfig 写法里的 :style=...；其余属性忽略 */
    const char *style=NULL;
    char *colon=strchr(spec,':');
    if(colon!=NULL){
        *colon='\0';
        char *item=colon+1;
        while(*item!='\0'){
            char *end=strchr(item,':');
            if(end!=NULL){
                *end='\0';
            }
            char *equal=strchr(item,'=');
            if(equal!=NULL){
                *equal='\0';
                if(strcasecmp(font_trim(item),"style")==0){
                    style=font_trim(equal+1);
                }
            }
            if(end==NULL){
                break;
            }
            item=end+1;
        }
    }

    char variant[32];
    if(style==NULL&&(desc->weight!=FONT_WEIGHT_NORMAL||(desc->style&TTF_STYLE_ITALIC))){
        static const char *const weights[]={
            "Thin","ExtraLight","Light","","Medium","SemiBold","Bold","ExtraBold","Black"
        };
        int slot=SDL_clamp((desc->weight+50)/100,1,9)-1;
        const char *italic=(desc->style&TTF_STYLE_ITALIC)?(slot==3?"Italic":" Italic"):"";
        snprintf(variant,sizeof(variant),"%s%s",weights[slot],italic);
        style=variant;
    }
    char *family=font_trim(spec);
    char *path=NULL;
    if(family[0]!='\0'){
        CTFontRef font=font_create_for_spec(family,style);
        if(font!=NULL){
            CTFontSymbolicTraits traits=CTFontGetSymbolicTraits(font);
            if(traits&kCTFontBoldTrait){
                *matched|=TTF_STYLE_BOLD;
            }
            if(traits&kCTFontItalicTrait){
                *matched|=TTF_STYLE_ITALIC;
            }
            path=font_copy_file(font,index);
            CFRelease(font);
        }
    }

    free(spec);
    return path;
}

#elif defined(SDLGUI_FONT_BACKEND_ANDROID)

#include <unistd.h>

/* Android 没有 fontconfig，系统字体固定放在 /system/fonts。
 * 主题配置里的通用族名映射到系统自带字体；CJK 的 .ttc 再按 PostScript
 * 名挑简体中文 face，避免中文显示成日文字形。 */
static const char *const android_sans_fonts[]={
    "NotoSansCJK-Regular.ttc",
    "NotoSansCJKsc-Regular.otf",
    "NotoSansSC-Regular.otf",
    "Roboto-Regular.ttf",
    "NotoSans-Regular.ttf",
    "DroidSans.ttf",
    NULL
};
static const char *const android_serif_fonts[]={
    "NotoSerifCJK-Regular.ttc",
    "NotoSerifCJKsc-Regular.otf",
    "NotoSerifSC-Regular.otf",
    "NotoSerif-Regular.ttf",
    "DroidSerif-Regular.ttf",
    NULL
};
static const char *const android_mono_fonts[]={
    "DroidSansMono.ttf",
    "NotoSansMono-Regular.ttf",
    "CutiveMono.ttf",
    "RobotoMono-Regular.ttf",
    NULL
};

/* 在 .ttc 里按 PostScript 名子串找 face；找到返回序号，否则 -1 */
static int android_face_contains(const char *path,const char *needle){
    FILE *fp=fopen(path,"rb");
    if(fp==NULL){
        return -1;
    }
    int index=-1;
    uint8_t header[12];
    if(font_read_at(fp,0,header,sizeof(header))&&memcmp(header,"ttcf",4)==0){
        uint32_t count=font_read_be32(header+8);
        if(count>256){
            count=256;
        }
        for(uint32_t i=0;i<count;i++){
            uint8_t offset[4];
            if(!font_read_at(fp,12+(long)i*4,offset,sizeof(offset))){
                break;
            }
            char name[256];
            if(font_sfnt_ps_name(fp,(long)font_read_be32(offset),name,sizeof(name))&&
                strstr(name,needle)!=NULL){
                index=(int)i;
                break;
            }
        }
    }
    fclose(fp);
    return index;
}

char *sdlgui_font_lookup(const font_desc_t *desc,int *index,TTF_FontStyleFlags *matched){
    const char *name=desc->family;
    *matched=0;
    if(index!=NULL){
        *index=0;
    }
    char family[128]="sans-serif";
    if(name!=NULL&&name[0]!='\0'){
        size_t n=strcspn(name,":");
        if(n>=sizeof(family)){
            n=sizeof(family)-1;
        }
        memcpy(family,name,n);
        family[n]='\0';
    }

    /* 先判断 sans：fontconfig 的 "sans-serif" 里也含有 "serif" */
    const char *const *fonts=android_sans_fonts;
    if(strstr(family,"mono")!=NULL){
        fonts=android_mono_fonts;
    }else if(strstr(family,"sans")==NULL&&strstr(family,"serif")!=NULL){
        fonts=android_serif_fonts;
    }

    for(size_t i=0;fonts[i]!=NULL;i++){
        char path[256];
        const char *regular=strstr(fonts[i],"-Regular.");
        unsigned variant=regular!=NULL?desc->style&(TTF_STYLE_BOLD|TTF_STYLE_ITALIC):0;
        static const char *const styles[]={"Regular","Bold","Italic","BoldItalic"};
        while(variant!=0){
            snprintf(path,sizeof(path),"/system/fonts/%.*s-%s%s",
                (int)(regular-fonts[i]),fonts[i],styles[variant],regular+8);
            if(access(path,R_OK)==0){
                break;
            }
            variant=(variant-1)&desc->style;
        }
        *matched=variant;
        int length=variant!=0?(int)strlen(path):snprintf(path,sizeof(path),"/system/fonts/%s",fonts[i]);
        if(length<=0||(size_t)length>=sizeof(path)||access(path,R_OK)!=0){
            continue;
        }
        if(index!=NULL&&strstr(fonts[i],"CJK")!=NULL&&strstr(fonts[i],".ttc")!=NULL){
            int face=android_face_contains(path,"CJKSC");
            if(face<0){
                face=0;
            }
            *index=face;
        }
        return strdup(path);
    }
    return NULL;
}

#else

#include <fontconfig/fontconfig.h>

char *sdlgui_font_lookup(const font_desc_t *desc,int *index,TTF_FontStyleFlags *matched){
    const char *name=desc->family;
    *matched=0;
    if(index!=NULL){
        *index=0;
    }
    if(name==NULL||name[0]=='\0'){
        return NULL;
    }

    FcPattern *pattern=FcNameParse((const FcChar8 *)name);
    if(pattern==NULL){
        return NULL;
    }
    if(desc->weight!=FONT_WEIGHT_NORMAL){
        FcPatternDel(pattern,FC_WEIGHT);
        FcPatternAddInteger(pattern,FC_WEIGHT,FcWeightFromOpenType(desc->weight));
    }
    if(desc->style&TTF_STYLE_ITALIC){
        FcPatternDel(pattern,FC_SLANT);
        FcPatternAddInteger(pattern,FC_SLANT,FC_SLANT_ITALIC);
    }
    FcConfigSubstitute(NULL,pattern,FcMatchPattern);
    FcDefaultSubstitute(pattern);

    FcResult result=FcResultMatch;
    FcPattern *match=FcFontMatch(NULL,pattern,&result);
    FcPatternDestroy(pattern);
    if(match==NULL){
        return NULL;
    }

    FcChar8 *file=NULL;
    if(FcPatternGetString(match,FC_FILE,0,&file)!=FcResultMatch||file==NULL){
        FcPatternDestroy(match);
        return NULL;
    }

    int weight=0;
    int slant=0;
    if(FcPatternGetInteger(match,FC_WEIGHT,0,&weight)==FcResultMatch&&weight>=FC_WEIGHT_BOLD){
        *matched|=TTF_STYLE_BOLD;
    }
    if(FcPatternGetInteger(match,FC_SLANT,0,&slant)==FcResultMatch&&slant!=FC_SLANT_ROMAN){
        *matched|=TTF_STYLE_ITALIC;
    }
    int face=0;
    FcPatternGetInteger(match,FC_INDEX,0,&face);

    char *path=malloc(strlen((const char *)file)+1);
    if(path!=NULL){
        strcpy(path,(const char *)file);
        if(index!=NULL){
            *index=face;
        }
    }
    FcPatternDestroy(match);
    return path;
}

#endif
