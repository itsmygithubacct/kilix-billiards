#include "kb_render_assets.h"
#include "kilix_assets.h"
#include <string.h>

bool kb_render_assets_v1_load(const char *path)
{
    static const char *const expected[] = {"cloth","cue","guide","pocket","rail-wood","shadow","ui-dark","ui-light"};
    kilix_asset_manifest manifest={0};size_t i;bool ok=false;
    if(kilix_asset_manifest_load_json(&manifest,path,65536u)!=KILIX_ASSET_OK)goto done;
    if(manifest.schema_version!=1u||strcmp(manifest.game,"kilix-billiards")||manifest.mesh_count||manifest.texture_count||manifest.material_count!=sizeof expected/sizeof expected[0])goto done;
    for(i=0u;i<sizeof expected/sizeof expected[0];++i)if(!kilix_asset_manifest_find_material(&manifest,expected[i]))goto done;
    ok=true;
done:kilix_asset_manifest_clear(&manifest);return ok;
}
