#include "se/asset.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(x) do { if(!(x)) { fprintf(stderr,"Asset test failed line %d: %s\n",__LINE__,#x); return 1; } } while(0)
int main(void) {
    GLBReport r=GLBValidate("assets/sample.glb");
    CHECK(r.ok); CHECK(r.nodes==2); CHECK(r.primitives==2); CHECK(r.images==1);
    BoundingBox bounds;
    CHECK(GLBGetBounds("assets/sample.glb",&bounds));
    CHECK(bounds.min.x<bounds.max.x && bounds.min.y<bounds.max.y && bounds.min.z<bounds.max.z);
    CHECK(!GLBGetBounds("assets/does-not-exist.glb",&bounds));
    r=GLBValidate("assets/does-not-exist.glb"); CHECK(!r.ok);
    r=GLBValidate(NULL); CHECK(!r.ok);
    FILE *in=fopen("assets/sample.glb","rb"); CHECK(in);
    CHECK(fseek(in,0,SEEK_END)==0); long size=ftell(in); CHECK(size>12);
    rewind(in); unsigned char *data=malloc((size_t)size); CHECK(data);
    CHECK(fread(data,1,(size_t)size,in)==(size_t)size); fclose(in);
    data[4]=1; FILE *out=fopen("build/invalid_test.glb","wb"); CHECK(out);
    CHECK(fwrite(data,1,(size_t)size,out)==(size_t)size); fclose(out);
    r=GLBValidate("build/invalid_test.glb"); CHECK(!r.ok);
    data[4]=2;
    size_t png=0;
    while(png+24<(size_t)size && memcmp(data+png,"\x89PNG\r\n\x1a\n",8)) png++;
    CHECK(png+24<(size_t)size);
    data[png+16]=0; data[png+17]=0; data[png+18]=16; data[png+19]=1;
    out=fopen("build/invalid_test.glb","wb"); CHECK(out);
    CHECK(fwrite(data,1,(size_t)size,out)==(size_t)size); fclose(out); free(data);
    r=GLBValidate("build/invalid_test.glb"); CHECK(!r.ok); remove("build/invalid_test.glb");
    puts("GLB validation tests passed."); return 0;
}
