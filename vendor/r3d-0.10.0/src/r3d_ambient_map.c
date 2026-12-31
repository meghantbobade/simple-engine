/* r3d_ambient_map.c -- R3D Ambient Map Module.
 *
 * Copyright (c) 2025-2026 Le Juez Victor
 *
 * This software is provided 'as-is', without any express or implied warranty.
 * For conditions of distribution and use, see accompanying LICENSE file.
 */

#include <r3d/r3d_ambient_map.h>
#include <r3d/r3d_cubemap.h>
#include <r3d_config.h>
#include <raymath.h>
#include <stddef.h>
#include <glad.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "./common/r3d_helper.h"
#include "./common/r3d_pass.h"

#include "./modules/r3d_driver.h"
#include "./modules/r3d_render.h"
#include "./modules/r3d_env.h"

typedef struct {
    char magic[8];
    uint32_t version, flags, irradianceSize, prefilterSize, prefilterMips;
} r3d_ibl_cache_header_t;

static bool cache_header_valid(const r3d_ibl_cache_header_t *h)
{
    return !memcmp(h->magic,"SEIBL01",7) && h->version==1 &&
        (h->flags & ~(R3D_AMBIENT_ILLUMINATION|R3D_AMBIENT_REFLECTION))==0 &&
        h->flags!=0 && h->irradianceSize==R3D_CUBEMAP_IRRADIANCE_SIZE &&
        h->prefilterSize==R3D_CUBEMAP_PREFILTER_SIZE &&
        h->prefilterMips==(uint32_t)r3d_get_mip_levels_1d(R3D_CUBEMAP_PREFILTER_SIZE);
}

static bool cache_write_layer(FILE *file,GLuint texture,int level,int layer,int size,int layerCount)
{
    size_t faceFloats=(size_t)size*(size_t)size*3u;
    size_t allFloats=faceFloats*6u*(size_t)layerCount;
    float *all=RL_MALLOC(allFloats*sizeof(float));
    if(!all) return false;
    glBindTexture(GL_TEXTURE_CUBE_MAP_ARRAY,texture);
    glGetTexImage(GL_TEXTURE_CUBE_MAP_ARRAY,level,GL_RGB,GL_FLOAT,all);
    bool ok=true;
    for(int face=0;face<6&&ok;face++) {
        size_t offset=((size_t)layer*6u+(size_t)face)*faceFloats;
        ok=fwrite(all+offset,sizeof(float),faceFloats,file)==faceFloats;
    }
    RL_FREE(all); return ok;
}

static bool cache_read_layer(FILE *file,GLuint texture,int level,int layer,int size)
{
    size_t faceFloats=(size_t)size*(size_t)size*3u;
    float *faceData=RL_MALLOC(faceFloats*sizeof(float));
    if(!faceData) return false;
    glBindTexture(GL_TEXTURE_CUBE_MAP_ARRAY,texture);
    bool ok=true;
    for(int face=0;face<6&&ok;face++) {
        ok=fread(faceData,sizeof(float),faceFloats,file)==faceFloats;
        if(ok) glTexSubImage3D(GL_TEXTURE_CUBE_MAP_ARRAY,level,0,0,layer*6+face,size,size,1,GL_RGB,GL_FLOAT,faceData);
    }
    RL_FREE(faceData); return ok;
}

bool R3D_SaveAmbientMapPrecomputed(R3D_AmbientMap map,const char* fileName)
{
    if(!fileName||!fileName[0]||map.flags==0) return false;
    int irrLayers=R3D_MOD_ENV.irradiancePool.totalLayers;
    int preLayers=R3D_MOD_ENV.prefilterPool.totalLayers;
    if((map.irradiance && ((int)map.irradiance>irrLayers || !(map.flags&R3D_AMBIENT_ILLUMINATION))) ||
       (map.prefilter && ((int)map.prefilter>preLayers || !(map.flags&R3D_AMBIENT_REFLECTION)))) return false;
    FILE *file=fopen(fileName,"wb"); if(!file) return false;
    r3d_ibl_cache_header_t h={{'S','E','I','B','L','0','1',0},1,map.flags,
        R3D_CUBEMAP_IRRADIANCE_SIZE,R3D_CUBEMAP_PREFILTER_SIZE,
        (uint32_t)r3d_get_mip_levels_1d(R3D_CUBEMAP_PREFILTER_SIZE)};
    bool ok=fwrite(&h,sizeof(h),1,file)==1;
    if(ok && map.irradiance) ok=cache_write_layer(file,r3d_env_irradiance_get(),0,(int)map.irradiance-1,R3D_CUBEMAP_IRRADIANCE_SIZE,irrLayers);
    if(ok && map.prefilter) {
        for(uint32_t mip=0;mip<h.prefilterMips&&ok;mip++) {
            int size=R3D_CUBEMAP_PREFILTER_SIZE>>(int)mip; if(size<1)size=1;
            ok=cache_write_layer(file,r3d_env_prefilter_get(),(int)mip,(int)map.prefilter-1,size,preLayers);
        }
    }
    glBindTexture(GL_TEXTURE_CUBE_MAP_ARRAY,0);
    if(fclose(file)!=0) ok=false;
    return ok;
}

R3D_AmbientMap R3D_LoadAmbientMapPrecomputed(const char* fileName)
{
    R3D_AmbientMap map={0};
    if(!fileName||!fileName[0]) return map;
    FILE *file=fopen(fileName,"rb"); if(!file) return map;
    r3d_ibl_cache_header_t h;
    bool ok=fread(&h,sizeof(h),1,file)==1&&cache_header_valid(&h);
    if(ok && (h.flags&R3D_AMBIENT_ILLUMINATION)) {
        int layer=r3d_env_irradiance_reserve_layer();
        if(layer<0) ok=false;
        else { map.irradiance=(uint32_t)layer+1; map.flags|=R3D_AMBIENT_ILLUMINATION;
            ok=cache_read_layer(file,r3d_env_irradiance_get(),0,layer,R3D_CUBEMAP_IRRADIANCE_SIZE); }
    }
    if(ok && (h.flags&R3D_AMBIENT_REFLECTION)) {
        int layer=r3d_env_prefilter_reserve_layer();
        if(layer<0) ok=false;
        else { map.prefilter=(uint32_t)layer+1; map.flags|=R3D_AMBIENT_REFLECTION;
            for(uint32_t mip=0;mip<h.prefilterMips&&ok;mip++) {
                int size=R3D_CUBEMAP_PREFILTER_SIZE>>(int)mip; if(size<1)size=1;
                ok=cache_read_layer(file,r3d_env_prefilter_get(),(int)mip,layer,size);
            }
        }
    }
    fclose(file);
    glBindTexture(GL_TEXTURE_CUBE_MAP_ARRAY,0);
    if(!ok) { R3D_UnloadAmbientMap(map); return (R3D_AmbientMap){0}; }
    return map;
}

// ========================================
// PUBLIC API
// ========================================

R3D_AmbientMap R3D_LoadAmbientMap(const char* fileName, R3D_CubemapLayout layout, R3D_AmbientFlags flags)
{
    Image image = LoadImage(fileName);
    R3D_AmbientMap ambientMap = R3D_LoadAmbientMapFromImage(image, layout, flags);
    UnloadImage(image);

    return ambientMap;
}

R3D_AmbientMap R3D_LoadAmbientMapFromImage(Image image, R3D_CubemapLayout layout, R3D_AmbientFlags flags)
{
    R3D_AmbientMap ambientMap = {0};

    if (image.width <= 0 || image.height <= 0) {
        R3D_TRACELOG(LOG_WARNING, "Invalid image for ambient map (width=%d, height=%d)", image.width, image.height);
        return ambientMap;
    }

    R3D_Cubemap cubemap = R3D_LoadCubemapFromImage(image, layout);
    ambientMap = R3D_GenAmbientMap(cubemap, flags);
    R3D_UnloadCubemap(cubemap);

    bool success = !(
        ((flags & R3D_AMBIENT_ILLUMINATION) && !ambientMap.irradiance) ||
        ((flags & R3D_AMBIENT_REFLECTION) && !ambientMap.prefilter)
    );

    if (success) {
        R3D_TRACELOG(LOG_INFO, "Ambient map loaded successfully (irradiance: %s | reflection: %s)",
            (ambientMap.irradiance ? "yes" : "no"), (ambientMap.prefilter ? "yes" : "no")
        );
    }

    return ambientMap;
}

R3D_AmbientMap R3D_GenAmbientMap(R3D_Cubemap cubemap, R3D_AmbientFlags flags)
{
    R3D_AmbientMap ambientMap = {0};

    r3d_driver_invalidate_cache();
    r3d_driver_store_viewport();
    r3d_render_prepare_drawing();

    int irradiance = -1;
    if (BIT_TEST(flags, R3D_AMBIENT_ILLUMINATION)) {
        irradiance = r3d_env_irradiance_reserve_layer();
        if (irradiance < 0) {
            R3D_TRACELOG(LOG_WARNING, "Failed to reserve irradiance cubemap for ambient map");
            return ambientMap;
        }
        r3d_pass_prepare_irradiance(irradiance, cubemap.texture, cubemap.size);
    }

    int prefilter = -1;
    if (BIT_TEST(flags, R3D_AMBIENT_REFLECTION)) {
        prefilter = r3d_env_prefilter_reserve_layer();
        if (prefilter < 0) {
            R3D_TRACELOG(LOG_WARNING, "Failed to reserve irradiance cubemap for ambient map");
            r3d_env_irradiance_release_layer(irradiance);
            return ambientMap;
        }
        r3d_pass_prepare_prefilter(prefilter, cubemap.texture, cubemap.size);
    }

    glBindVertexArray(0);
    r3d_driver_restore_viewport();

    ambientMap.irradiance = irradiance + 1;
    ambientMap.prefilter = prefilter + 1;
    ambientMap.flags = flags;

    return ambientMap;
}

void R3D_UnloadAmbientMap(R3D_AmbientMap ambientMap)
{
    if (ambientMap.irradiance > 0) {
        r3d_env_irradiance_release_layer((int)ambientMap.irradiance - 1);
    }

    if (ambientMap.prefilter > 0) {
        r3d_env_prefilter_release_layer((int)ambientMap.prefilter - 1);
    }
}

void R3D_UpdateAmbientMap(R3D_AmbientMap ambientMap, R3D_Cubemap cubemap)
{
    r3d_driver_invalidate_cache();
    r3d_driver_store_viewport();
    r3d_render_prepare_drawing();

    if (BIT_TEST(ambientMap.flags, R3D_AMBIENT_ILLUMINATION) && ambientMap.irradiance > 0) {
        r3d_pass_prepare_irradiance((int)ambientMap.irradiance - 1, cubemap.texture, cubemap.size);
    }

    if (BIT_TEST(ambientMap.flags, R3D_AMBIENT_REFLECTION) && ambientMap.prefilter > 0) {
        r3d_pass_prepare_prefilter((int)ambientMap.prefilter - 1, cubemap.texture, cubemap.size);
    }

    glBindVertexArray(0);
    r3d_driver_restore_viewport();
}
