#ifndef SE_ANIMATION_GRAPH_H
#define SE_ANIMATION_GRAPH_H

#include "se/animation/human.h"

typedef struct SEHumanGraph SEHumanGraph;
typedef enum {
    SE_ANIM_PARAM_GREATER,
    SE_ANIM_PARAM_GREATER_EQUAL,
    SE_ANIM_PARAM_LESS,
    SE_ANIM_PARAM_LESS_EQUAL,
    SE_ANIM_PARAM_EQUAL,
    SE_ANIM_PARAM_NOT_EQUAL
} SEAnimParamCompare;

/* Graphs hold a non-owning pointer to runtime; release the graph before the runtime. */
SEHumanGraph *se_human_graph_create(SEHumanRuntime *runtime);
void se_human_graph_release(SEHumanGraph *graph);
int se_human_graph_add_clip_state(SEHumanGraph *graph,const char *name,unsigned clip,bool loop,float speed);
int se_human_graph_add_blend1d_state(SEHumanGraph *graph,const char *name,const char *parameter,
    const unsigned *clips,const float *positions,unsigned count,bool loop,float speed);
int se_human_graph_add_blend2d_state(SEHumanGraph *graph,const char *name,const char *xParameter,
    const char *yParameter,const SEBlendPoint2D *points,unsigned pointCount,
    const SEBlendTriangle2D *triangles,unsigned triangleCount,bool loop,float speed);
bool se_human_graph_add_transition(SEHumanGraph *graph,const char *from,const char *to,
    const char *parameter,SEAnimParamCompare compare,float value,float crossfadeSeconds);
bool se_human_graph_set_state_phase_sync(SEHumanGraph *graph,const char *state,bool enabled,float cyclesPerSecond);
bool se_human_graph_set_float(SEHumanGraph *graph,const char *name,float value);
bool se_human_graph_start(SEHumanGraph *graph,const char *state,float crossfadeSeconds);
/* Evaluate parameter transitions and update an active blend space. Call once per frame. */
void se_human_graph_update(SEHumanGraph *graph);
const char *se_human_graph_active_state(const SEHumanGraph *graph);
/* Portable line-based graph asset format (versioned, UTF-8 names without spaces). */
bool se_human_graph_save(const SEHumanGraph *graph,const char *path);
SEHumanGraph *se_human_graph_load(SEHumanRuntime *runtime,const char *path);

#endif
