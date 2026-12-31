#ifndef SE_GLB_INTERNAL_H
#define SE_GLB_INTERNAL_H
#include "se/asset.h"
#include "cgltf_namespace.h"
#include "cgltf.h"
cgltf_data *GLBOpen(const char *path,GLBReport *report);
void GLBClose(cgltf_data *data);
const char *GLBImageFormat(const cgltf_image *image);
#endif
