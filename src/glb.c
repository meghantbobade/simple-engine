#define CGLTF_IMPLEMENTATION
#include "glb.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <float.h>
#include <math.h>

static void Fail(GLBReport *r,const char *msg) {
    if(r) { r->ok=false; snprintf(r->message,sizeof(r->message),"%s",msg); }
}
static unsigned BigEndian32(const unsigned char *p) {
    return ((unsigned)p[0]<<24)|((unsigned)p[1]<<16)|((unsigned)p[2]<<8)|p[3];
}
const char *GLBImageFormat(const cgltf_image *image) {
    if(!image || !image->mime_type) return NULL;
    if(!strcmp(image->mime_type,"image/png")) return ".png";
    if(!strcmp(image->mime_type,"image/jpeg")) return ".jpg";
    return NULL;
}
static bool ImageDimensions(const unsigned char *p,size_t size,const char *format) {
    unsigned w=0,h=0;
    if(!strcmp(format,".png")) {
        if(size<33 || memcmp(p,"\x89PNG\r\n\x1a\n",8) || memcmp(p+12,"IHDR",4)) return false;
        w=BigEndian32(p+16); h=BigEndian32(p+20);
    } else {
        if(size<4 || p[0]!=0xff || p[1]!=0xd8) return false;
        size_t i=2;
        while(i+3<size) {
            if(p[i++]!=0xff) return false;
            while(i<size && p[i]==0xff) i++;
            if(i>=size) return false;
            unsigned marker=p[i++];
            if(marker==0xda || marker==0xd9) return false;
            if(marker==0x01 || (marker>=0xd0 && marker<=0xd7)) continue;
            if(i+2>size) return false;
            unsigned len=(p[i]<<8)|p[i+1];
            if(len<2 || i+len>size) return false;
            if(marker>=0xc0 && marker<=0xcf && marker!=0xc4 && marker!=0xc8 && marker!=0xcc) {
                if(len<8) return false;
                h=(p[i+3]<<8)|p[i+4]; w=(p[i+5]<<8)|p[i+6]; break;
            }
            i+=len;
        }
    }
    return w && h && w<=4096 && h<=4096;
}
static bool SupportedView(cgltf_texture_view v) {
    return !v.texture || (v.texture->image && !v.texcoord && !v.has_transform);
}
cgltf_data *GLBOpen(const char *path,GLBReport *r) {
    if(r) *r=(GLBReport){0};
    if(!path) { Fail(r,"Missing path"); return NULL; }
    FILE *f=fopen(path,"rb");
    if(!f) { Fail(r,"Cannot open asset"); return NULL; }
    unsigned char h[12]; size_t n=fread(h,1,12,f); fseek(f,0,SEEK_END); long len=ftell(f); fclose(f);
    if(n!=12 || memcmp(h,"glTF",4) || h[4]!=2 || h[5] || h[6] || h[7] ||
       len<12 || len>256*1024*1024) { Fail(r,"Expected GLB 2.0, at most 256 MiB"); return NULL; }
    cgltf_options options={0}; cgltf_data *d=NULL;
    if(cgltf_parse_file(&options,path,&d)!=cgltf_result_success) { Fail(r,"GLB parse failed"); return NULL; }
    const char *error=NULL;
    if(d->file_type!=cgltf_file_type_glb || !d->asset.version || strcmp(d->asset.version,"2.0")) error="Expected glTF 2.0";
    else if(d->extensions_required_count) {
        for(cgltf_size i=0;i<d->extensions_required_count;i++)
            if(strcmp(d->extensions_required[i],"KHR_materials_unlit") &&
               strcmp(d->extensions_required[i],"KHR_materials_emissive_strength"))
                error="Required extension needs preparation with the GLB tool";
    }
    if(!error && (d->buffers_count!=1 || d->buffers[0].uri)) error="Asset must use one embedded buffer";
    if(!error && (d->nodes_count>1024 || d->images_count>64 || d->meshes_count>256 || d->materials_count>256))
        error="Asset exceeds import limits";
    if(!error && (d->skins_count || d->animations_count)) error="Animated assets need preparation as a static pose";
    if(!error && cgltf_load_buffers(&options,d,NULL)!=cgltf_result_success) error="Cannot read embedded buffer";
    if(!error && cgltf_validate(d)!=cgltf_result_success) error="Invalid glTF structure";
    for(cgltf_size i=0;!error && i<d->nodes_count;i++) {
        cgltf_node *n=&d->nodes[i];
        if(n->skin || n->has_mesh_gpu_instancing) error="Skinning and GPU instancing are unsupported";
        cgltf_size depth=0;
        while(n && depth++<=d->nodes_count) n=n->parent;
        if(n) error="Node hierarchy contains a cycle";
    }
    for(cgltf_size i=0;!error && i<d->images_count;i++) {
        cgltf_image *im=&d->images[i];
        const char *format=GLBImageFormat(im);
        if(im->uri || !im->buffer_view || !format || im->buffer_view->size>32*1024*1024 ||
           !cgltf_buffer_view_data(im->buffer_view))
            error="Images must be embedded PNG or JPEG; prepare other formats with the GLB tool";
        else if(!ImageDimensions(cgltf_buffer_view_data(im->buffer_view),im->buffer_view->size,format))
            error="Invalid image or dimensions above 4096; prepare with the GLB tool";
    }
    for(cgltf_size i=0;!error && i<d->materials_count;i++) {
        cgltf_material *m=&d->materials[i];
        cgltf_pbr_metallic_roughness *p=&m->pbr_metallic_roughness;
        if(m->has_pbr_specular_glossiness ||
           m->has_clearcoat || m->has_transmission || m->has_volume || m->has_ior || m->has_specular ||
           m->has_sheen || m->has_iridescence || m->has_anisotropy || m->has_dispersion ||
           !SupportedView(p->base_color_texture) || !SupportedView(p->metallic_roughness_texture) ||
           !SupportedView(m->normal_texture) || !SupportedView(m->occlusion_texture) || !SupportedView(m->emissive_texture))
            error="Material extensions or UV transforms need preparation with the GLB tool";
    }
    int primitives=0;
    for(cgltf_size i=0;!error && i<d->meshes_count;i++) for(cgltf_size j=0;j<d->meshes[i].primitives_count;j++) {
        cgltf_primitive *p=&d->meshes[i].primitives[j]; cgltf_accessor *pos=NULL,*norm=NULL,*uv=NULL,*color=NULL;
        if(p->type!=cgltf_primitive_type_triangles || p->targets_count || p->has_draco_mesh_compression)
            { error="Only uncompressed static triangles are supported"; break; }
        for(cgltf_size k=0;k<p->attributes_count;k++) {
            cgltf_attribute *a=&p->attributes[k];
            if(a->type==cgltf_attribute_type_position) pos=a->data;
            if(a->type==cgltf_attribute_type_normal) norm=a->data;
            if(a->type==cgltf_attribute_type_texcoord && a->index==0) uv=a->data;
            if(a->type==cgltf_attribute_type_color && a->index==0) color=a->data;
        }
        if(!pos || !norm || !uv || pos->count>65535 || !pos->count ||
           norm->count!=pos->count || uv->count!=pos->count || pos->type!=cgltf_type_vec3 ||
           norm->type!=cgltf_type_vec3 || uv->type!=cgltf_type_vec2 || pos->is_sparse || norm->is_sparse || uv->is_sparse ||
           (p->indices && (p->indices->is_sparse || p->indices->type!=cgltf_type_scalar ||
             (p->indices->component_type!=cgltf_component_type_r_8u && p->indices->component_type!=cgltf_component_type_r_16u &&
              p->indices->component_type!=cgltf_component_type_r_32u)))) error="Require POSITION, NORMAL, UV0; max 65535 vertices per primitive";
        if(color && (!pos || color->count!=pos->count || color->is_sparse ||
           (color->type!=cgltf_type_vec3 && color->type!=cgltf_type_vec4)))
            error="Invalid vertex color attribute";
        if(!error) {
            cgltf_size count=p->indices?p->indices->count:pos->count;
            if(!count || count%3 || count>3000000) error="Invalid or oversized triangle index count";
        }
        primitives++;
        if(primitives>1024) error="Too many primitives";
    }
    if(error) { Fail(r,error); cgltf_free(d); return NULL; }
    if(r) {
        r->ok=true; r->nodes=(int)d->nodes_count; r->primitives=primitives; r->images=(int)d->images_count;
        snprintf(r->message,sizeof(r->message),"Valid static GLB");
    }
    return d;
}
void GLBClose(cgltf_data *d) { if(d) cgltf_free(d); }
GLBReport GLBValidate(const char *path) {
    GLBReport r; cgltf_data *d=GLBOpen(path,&r); GLBClose(d); return r;
}
bool GLBGetBounds(const char *path,BoundingBox *bounds) {
    if(!bounds) return false;
    cgltf_data *d=GLBOpen(path,NULL); if(!d) return false;
    BoundingBox b={{FLT_MAX,FLT_MAX,FLT_MAX},{-FLT_MAX,-FLT_MAX,-FLT_MAX}};
    bool found=false;
    for(cgltf_size i=0;i<d->nodes_count;i++) {
        cgltf_node *node=&d->nodes[i]; if(!node->mesh) continue;
        if(d->scene) {
            cgltf_node *root=node;
            while(root->parent) root=root->parent;
            bool active=false;
            for(cgltf_size j=0;j<d->scene->nodes_count;j++) if(d->scene->nodes[j]==root) active=true;
            if(!active) continue;
        }
        float m[16]; cgltf_node_transform_world(node,m);
        for(cgltf_size j=0;j<node->mesh->primitives_count;j++) {
            cgltf_primitive *p=&node->mesh->primitives[j]; cgltf_accessor *pos=NULL;
            for(cgltf_size k=0;k<p->attributes_count;k++)
                if(p->attributes[k].type==cgltf_attribute_type_position) pos=p->attributes[k].data;
            if(!pos) continue;
            cgltf_size count=pos->has_min && pos->has_max?8:pos->count;
            for(cgltf_size k=0;k<count;k++) {
                float v[3];
                if(pos->has_min && pos->has_max) {
                    for(int axis=0;axis<3;axis++) v[axis]=(k&(1u<<axis))?pos->max[axis]:pos->min[axis];
                } else if(!cgltf_accessor_read_float(pos,k,v,3)) continue;
                float x=m[0]*v[0]+m[4]*v[1]+m[8]*v[2]+m[12];
                float y=m[1]*v[0]+m[5]*v[1]+m[9]*v[2]+m[13];
                float z=m[2]*v[0]+m[6]*v[1]+m[10]*v[2]+m[14];
                if(!isfinite(x) || !isfinite(y) || !isfinite(z)) continue;
                b.min.x=fminf(b.min.x,x); b.min.y=fminf(b.min.y,y); b.min.z=fminf(b.min.z,z);
                b.max.x=fmaxf(b.max.x,x); b.max.y=fmaxf(b.max.y,y); b.max.z=fmaxf(b.max.z,z);
                found=true;
            }
        }
    }
    GLBClose(d); if(found) *bounds=b; return found;
}
