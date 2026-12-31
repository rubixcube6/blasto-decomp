/* model_cleanup.c: freeing the models that no entity uses any more. */
#include <sys/types.h>	/* u_long; u_char & co. for libgte.h */
#include <libgte.h>	/* SVECTOR */
#include "blasto.h"	/* the shared types and declarations */

/* Which picture is drawn, and a few variables of the game's start and end. */
u_long draw_frame;		/* which of the two pictures is drawn */
int PlayerStartPositionX, PlayerStartPositionZ;	/* where the player starts: x and z */
SVECTOR KeptCellsCorner;	/* the first column (vx) and row (vz) of the cells around the player that stay loaded */
int unused_boot_word_8;		/* set when the game is set up; nothing reads it */
void *UnsetExitMem, *never_used_memory;	/* two blocks main frees at the end; nothing sets them */
char unused_game_block[16];		/* nothing uses it */

/* Script native: frees the models unused for 90 ticks. */
int gp_blo_evict(void)
{
	unused_models_free(1);
	return GP_NEXT;
}

/* Frees every model that no entity uses and none has used for 450 ticks (soon: 90), and at once the solid ones that a loaded
   level has too. */
void unused_models_free(int soon)
{
	Model *model;
	Model *next;
	LevelNode *level;
	AssetRecord *asset;

	for (model = named_node_list; model != 0; model = next) {
		next = model->next;
		if (model->users != 0)
			continue;
		if (model->last_use < MainGameData->ticks - (soon ? 90 : 450)
		    || (model->solid != 0 && (level = level_with_object_find(model->name)) != 0 && level->loaded == LEVEL_LEAVING)) {
			asset = asset_find(model->name);
			if (asset->preloaded != 0)
				continue;
			if (model->jointed != 0) {
				model_free(model);
				jointed_asset_unload(model);
				asset->state = ASSET_ABSENT;
			} else if (model->solid != 0) {
				solid_model_free(model, level_with_object_find(model->name));
				solid_asset_unload(model);
				asset->state = ASSET_ABSENT;
			}
		}
	}
}
