/* Quake brush sectors for the SDL GPU renderer. GPL-2.0-or-later. */
#include "gpu_local.h"

static cvar_t r_sectorlighting = CVARD("r_sectorlighting", "0",
    "0 normal, 1 sector lighting, 2 modulate static lighting, 3 sectors with distance and wall shading.");

/* Each path from a submodel root to a solid leaf is a convex volume.
 * Bound both traversal and output for maps with deep or shared node trees. */
#define MAX_SECTOR_DEPTH 128
#define MAX_SECTOR_WORDS 65536
#define MAX_SECTORS 1024
typedef struct {
    int model, priority, style;
    vec3_t color;
} sector_t;
static sector_t sectors[MAX_SECTORS];
static unsigned count, used, visits;
static vec4_t *words;
static SDL_GPUBuffer *buffer;
static SDL_GPUTransferBuffer *transfer;
static qboolean dirty, requested;

static qboolean Sector_Path(const mnode_t *node, vec4_t *planes, unsigned depth,
                            const mmodel_t *model, unsigned index)
{
    if (++visits > MAX_SECTOR_WORDS) return false;
    if (node->contents) {
        if (node->contents != Q1CONTENTS_SOLID || !depth) return true;
        if (used+3+depth > MAX_SECTOR_WORDS) return false;
        /* Bounds and exclusive end offset let the shader skip an entire
         * convex piece. The third vector carries animated RGB and sector id. */
        VectorCopy(model->mins, words[used]);
        words[used][3] = used+3+depth;
        VectorCopy(model->maxs, words[used+1]);
        words[used+1][3] = 0;
        Vector4Set(words[used+2], 0,0,0,index);
        memcpy(words+used+3, planes, depth*sizeof(*planes));
        used += 3+depth;
        return true;
    }
    if (depth >= MAX_SECTOR_DEPTH) return false;
    for (int side = 0; side < 2; ++side) {
        float sign = side ? 1 : -1;
        VectorScale(node->plane->normal, sign, planes[depth]);
        planes[depth][3] = sign*node->plane->dist;
        if (!Sector_Path(node->children[side], planes, depth+1, model, index)) return false;
    }
    return true;
}

static void Sector_Parse(const char *data, int models)
{
    char key[128], value[1024];
    while ((data = COM_ParseOut(data,key,sizeof(key))) && !strcmp(key,"{")) {
        sector_t s = {0,0,0,{255,255,255}};
        float light = 255;
        qboolean sector = false;
        while ((data = COM_ParseOut(data,key,sizeof(key))) && strcmp(key,"}")) {
            if (!(data = COM_ParseOut(data,value,sizeof(value)))) return;
            if (!strcmp(key,"classname")) sector = !strcmp(value,"light_sector");
            else if (!strcmp(key,"model") && value[0]=='*') s.model = atoi(value+1);
            else if (!strcmp(key,"light")) light = atof(value);
            else if (!strcmp(key,"priority")) s.priority = atoi(value);
            else if (!strcmp(key,"style")) {
                if (!strcmp(value,"flicker")) s.style = 1;
                else if (!strcmp(value,"pulse")) s.style = 11;
                else if (!strcmp(value,"strobe")) s.style = 9;
                else s.style = atoi(value);
            } else if (!strcmp(key,"_color")) {
                float rgb[3];
                if (sscanf(value,"%f %f %f",rgb,rgb+1,rgb+2)==3)
                    VectorCopy(rgb,s.color);
            }
        }
        if (!data) return;
        if (!sector || s.model <= 0 || s.model >= models) continue;
        if (count == MAX_SECTORS) {
            Con_Printf("Too many light_sector entities\n");
            return;
        }
        if (s.style < 0 || s.style >= MAX_NET_LIGHTSTYLES) s.style = 0;
        for (int i=0; i<3; ++i)
            s.color[i] = bound(0,s.color[i],255)*bound(0,light,255)/(255.f*255.f);
        /* Stable descending priority, so the first matching volume wins. */
        unsigned i = count++;
        while (i && sectors[i-1].priority < s.priority) {
            sectors[i] = sectors[i-1];
            --i;
        }
        sectors[i] = s;
    }
}

void GPU_SectorMap(model_t *world)
{
    vec4_t planes[MAX_SECTOR_DEPTH];
    count = used = visits = 0;
    dirty = requested = false;
    BZ_Free(words);
    words = NULL;
    if (!world || world->fromgame != fg_quake || !world->submodels || !world->nodes) return;
    const char *data = Mod_GetEntitiesString(world);
    if (data) Sector_Parse(data,world->numsubmodels);
    if (!count) return;
    words = BZ_Malloc(MAX_SECTOR_WORDS*sizeof(*words));
    for (unsigned i=0; i<count; ++i) {
        const mmodel_t *model = world->submodels + sectors[i].model;
        unsigned root = model->headnode[0];
        if (root >= (unsigned)world->numnodes) continue;
        if (!Sector_Path(world->nodes+root,planes,0,model,i)) {
            Con_Printf("light_sector BSP exceeds renderer limits, disabling sectors\n");
            used = 0;
            return;
        }
    }
    dirty = true;
}

void GPU_SectorRegister(void)
{
    if (Cvar_FindVar(r_sectorlighting.name) != &r_sectorlighting)
        Cvar_Register(&r_sectorlighting,"SDL GPU");
}

void GPU_SectorShutdown(void)
{
    GPU_SectorMap(NULL);
    if (buffer) SDL_ReleaseGPUBuffer(gpu.device,buffer);
    if (transfer) SDL_ReleaseGPUTransferBuffer(gpu.device,transfer);
    buffer = NULL;
    transfer = NULL;
}

void GPU_SectorDraw(float *settings)
{
    if (!used || r_sectorlighting.ival <= 0 || (r_refdef.flags & RDF_NOWORLDMODEL) || r_worldentity.model != cl.worldmodel) return;
    requested = true;
    settings[0] = min(r_sectorlighting.ival,3);
    settings[1] = used;
}

SDL_GPUBuffer *GPU_SectorUpload(void)
{
    if (!requested) return NULL;
    requested = false;
    for (unsigned i=0; i<used; i=(unsigned)words[i][3]) {
        float *rgb = words[i+2];
        const sector_t *s = &sectors[(unsigned)rgb[3]];
        float scale = s->style && s->style < cl_max_lightstyles ? d_lightstylevalue[s->style]/256.f : 1;
        vec3_t color;
        VectorScale(s->color,scale,color);
        if (!VectorEquals(color,rgb)) {
            VectorCopy(color,rgb);
            dirty = true;
        }
    }
    if (!dirty) return buffer;
    if (!buffer) {
        SDL_GPUBufferCreateInfo bi = {0};
        SDL_GPUTransferBufferCreateInfo ti = {0};
        bi.usage = SDL_GPU_BUFFERUSAGE_GRAPHICS_STORAGE_READ;
        ti.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
        bi.size = ti.size = MAX_SECTOR_WORDS*sizeof(*words);
        buffer = SDL_CreateGPUBuffer(gpu.device,&bi);
        transfer = SDL_CreateGPUTransferBuffer(gpu.device,&ti);
        if (!buffer || !transfer) GPU_Error("create sector buffers");
    }
    void *map = SDL_MapGPUTransferBuffer(gpu.device,transfer,true);
    if (!map) GPU_Error("map sector buffer");
    memcpy(map,words,used*sizeof(*words));
    SDL_UnmapGPUTransferBuffer(gpu.device,transfer);
    SDL_GPUTransferBufferLocation src = {transfer,0};
    SDL_GPUBufferRegion dst = {buffer,0,used*sizeof(*words)};
    SDL_GPUCopyPass *pass = SDL_BeginGPUCopyPass(gpu.command);
    SDL_UploadToGPUBuffer(pass,&src,&dst,true);
    SDL_EndGPUCopyPass(pass);
    dirty = false;
    return buffer;
}

void GPU_SectorInfo(void)
{
    Con_Printf("Lighting sectors: %u entities, %u vectors, mode %d\n",count,used,r_sectorlighting.ival);
}
