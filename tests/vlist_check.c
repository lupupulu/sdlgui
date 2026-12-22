/* SPDX-License-Identifier: LGPL-3.0-or-later */
#define _GNU_SOURCE
#include <stdint.h>
#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#if defined(__linux__)
#include <features.h>
#ifdef __GLIBC__
#include <malloc.h>
#define HAVE_MALLINFO2 1
#endif
#endif
#include "layout.h"

#define CHECK(expr) do{ \
    if(!(expr)){ \
        fprintf(stderr,"vlist_check:%d: %s\n",__LINE__,#expr); \
        return 1; \
    } \
}while(0)

#define ROW_COUNT 20000
#define ROW_HEIGHT 30.0f
#define MAX_GENERATED 16

static size_t memory_used(void){
#ifdef HAVE_MALLINFO2
    return mallinfo2().uordblks;
#else
    return 0;
#endif
}

static float create_extent(size_t index,void *data){
    (void)data;
    return (index%2)==0?20.0f:40.0f;
}

static layout_t *create_row(size_t index,void *data){
    (void)data;
    uint32_t color=(index%2)==0?0xC0C0C0FFu:0xFFFFFFFFu;
    layout_rect_t *row=layout_rect_create(
        NULL,400.0f,ROW_HEIGHT,ALIGN_POS_FREE,ALIGN_SIZE_FIXED,color);
    if(row==NULL){
        return NULL;
    }
    layout_rect_t *dot=layout_rect_create(
        &row->l,24.0f,24.0f,ALIGN_POS(ALIGN_START,ALIGN_CENTER,8.0f,0.0f),
        ALIGN_SIZE_FIXED,0x808080FFu);
    if(dot==NULL){
        layout_delete(&row->l);
        return NULL;
    }
    return &row->l;
}

int main(void){
    CHECK(layout_vlist_create(NULL,400.0f,300.0f,ALIGN_POS_FREE,ALIGN_SIZE_FIXED,
        0,ROW_COUNT,create_row,NULL,0)==NULL);

    /* 普通列表：每个逻辑项都实际创建，内存随项目数增长。 */
    size_t base=memory_used();
    layout_t *plain_host=layout_create(
        sizeof(layout_t),NULL,400.0f,300.0f,NULL,ALIGN_POS_FREE,ALIGN_SIZE_FIXED);
    CHECK(plain_host!=NULL);
    layout_list_t *plain=layout_list_create(
        plain_host,400.0f,300.0f,ALIGN_POS_FREE,ALIGN_SIZE_FIXED,0,NULL);
    CHECK(plain!=NULL);
    for(size_t i=0;i<ROW_COUNT;i++){
        layout_t *row=create_row(i,NULL);
        CHECK(row!=NULL);
        CHECK(layout_list_add(plain,row));
    }
    layout_list_update(plain);
    CHECK(layout_list_get_content_height(plain)==(float)ROW_COUNT*ROW_HEIGHT);
    size_t plain_bytes=memory_used()-base;
    layout_delete(plain_host);

    /* 虚拟列表：只保存视口附近的项目，滚动后仍不超过上限。 */
    base=memory_used();
    layout_t *vlist_host=layout_create(
        sizeof(layout_t),NULL,400.0f,300.0f,NULL,ALIGN_POS_FREE,ALIGN_SIZE_FIXED);
    CHECK(vlist_host!=NULL);
    layout_vlist_t *vlist=layout_vlist_create(
        vlist_host,400.0f,300.0f,ALIGN_POS_FREE,ALIGN_SIZE_FIXED,
        0,ROW_COUNT,create_row,NULL,MAX_GENERATED);
    CHECK(vlist!=NULL);
    layout_vlist_update(vlist);
    CHECK(layout_vlist_get_generated(vlist)<=MAX_GENERATED);
    CHECK(layout_vlist_get_generated(vlist)>=1);
    CHECK(layout_vlist_get_content_height(vlist)==(float)ROW_COUNT*ROW_HEIGHT);

    layout_vlist_set_slide(vlist,(float)(ROW_COUNT/2)*ROW_HEIGHT);
    layout_vlist_update(vlist);
    CHECK(layout_vlist_get_generated(vlist)<=MAX_GENERATED);
    CHECK(layout_vlist_get_generated(vlist)>=1);

    layout_vlist_set_slide(vlist,100000000.0f);
    layout_vlist_update(vlist);
    CHECK(layout_vlist_get_generated(vlist)<=MAX_GENERATED);
    CHECK(layout_vlist_get_generated(vlist)>=1);
    float max_slide=layout_vlist_get_content_height(vlist)-300.0f;
    CHECK(SDL_fabsf(layout_vlist_get_slide(vlist)-max_slide)<0.5f);

    size_t vlist_bytes=memory_used()-base;

    CHECK(layout_vlist_set_extent_func(vlist,create_extent));
    CHECK(layout_vlist_reset(vlist,100));
    layout_vlist_update(vlist);
    CHECK(layout_vlist_get_content_height(vlist)==3000.0f);
    CHECK(layout_vlist_get_generated(vlist)<=MAX_GENERATED);
    layout_vlist_reset(vlist,10);
    layout_vlist_update(vlist);
    CHECK(layout_vlist_get_content_height(vlist)==300.0f);
    CHECK(layout_vlist_get_generated(vlist)>0);
    layout_delete(vlist_host);

#ifdef HAVE_MALLINFO2
    fprintf(stderr,"vlist_check: plain list=%zu bytes, virtual list=%zu bytes\n",
        plain_bytes,vlist_bytes);
    CHECK(plain_bytes>0);
    CHECK(vlist_bytes<plain_bytes/8);
#endif
    return 0;
}
