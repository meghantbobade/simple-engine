#ifndef SE_ASSET_H
#define SE_ASSET_H
#include "se/render.h"
typedef unsigned int GLBAssetID;
typedef struct { bool ok; char message[192]; int nodes, primitives, images; } GLBReport;
/* Validation is headless. Loading and releasing GPU assets require a window. */
GLBReport GLBValidate(const char *path);
/* World-space bounds of the default scene, without a window. */
bool GLBGetBounds(const char *path,BoundingBox *bounds);
GLBAssetID RenderLoadGLB(Renderer *r,const char *path,GLBReport *report);
void RenderReleaseGLB(Renderer *r,GLBAssetID id);
/* Borrow an embedded image as a texture. Valid until the last asset release. */
SETexture RenderGLBTexture(Renderer *r,GLBAssetID id,int imageIndex);
/* Call between RenderBegin and RenderEnd. */
void RenderDrawGLB(Renderer *r,GLBAssetID id,SETransform transform);
void RenderPrepare(Renderer *r,Camera3D camera);
#endif
