/*	SCCS Id: @(#)artifact.c 3.4	2003/08/11	*/
/* Copyright (c) Stichting Mathematisch Centrum, Amsterdam, 1985. */
/* NetHack may be freely redistributed.  See license for details. */

#include "hack.h"
#include "artifact.h"
#include "edog.h"
#ifdef OVLB
#include "artilist.h"
struct artifact artilist[SIZE(artilist_pre)];		/* the master list of artifacts */
#else
STATIC_DCL struct artifact artilist_pre[];
struct artifact artilist[SIZE(artilist_pre)];		/* the master list of artifacts */
#endif
/*
 * Note:  both artilist_pre[] and artiexist[] have a dummy element #0,
 *	  so loops over them should normally start at #1.  The primary
 *	  exception is the save & restore code, which doesn't care about
 *	  the contents, just the total size.
 *
 * Amy note: artifact_exists() is the function called when creating an artifact, strangely enough. If we want to add
 * special code that runs upon the artifact's generation, such as extra-high charge counts for a lightsaber artifact,
 * that is where we need to put it.
 */

static const char all_count[] = { ALLOW_COUNT, ALL_CLASSES, 0 };
static const char allowall[] = { ALL_CLASSES, 0 };
static const char allnoncount[] = { ALL_CLASSES, 0 };

extern boolean notonhead;	/* for long worms */

#define get_artifact(o) \
		(((o)&&(o)->oartifact) ? &artilist[(int) ((unsigned int) (o)->oartifact)] : 0)
/* big thanks to Chris, I'd never have found out that the "unsigned char" part would fix the bug where
 * any artifacts after #127 were segfaulting and giving random effects instead of the desired ones... --Amy */

STATIC_DCL int spec_applies(const struct artifact *,struct monst *);
STATIC_DCL int spec_applies_number(const struct artifact *,struct monst *, struct obj *);
STATIC_DCL int arti_invoke(struct obj*);
STATIC_DCL boolean Mb_hit(struct monst *magr,struct monst *mdef,
			  struct obj *,int *,int,BOOLEAN_P,char *, int);

/* The amount added to the victim's total hit points to insure that the
   victim will be killed even after damage bonus/penalty adjustments.
   Most such penalties are small, and 200 is plenty; the exception is
   half physical damage.  3.3.1 and previous versions tried to use a very
   large number to account for this case; now, we just compute the fatal
   damage by adding it to 2 times the total hit points instead of 1 time.
   Note: this will still break if they have more than about half the number
   of hit points that will fit in a 15 bit integer. */
#define FATAL_DAMAGE_MODIFIER 200

#ifndef OVLB
STATIC_DCL int spec_dbon_applies;
STATIC_DCL int artidisco[NROFARTIFACTS];
#else	/* OVLB */
/* coordinate effects from spec_dbon() with messages in artifact_hit() */
STATIC_OVL int spec_dbon_applies = 0;

/* flags including which artifacts have already been created */
static boolean artiexist[1+NROFARTIFACTS+1];
/* and a discovery list for them (no dummy first entry here) */

STATIC_OVL int artidisco[NROFARTIFACTS];

STATIC_DCL void hack_artifacts(void);
STATIC_DCL boolean attacks(int,struct obj *);

STATIC_PTR void do_megafloodingO(int, int, void *);

STATIC_PTR void
terraincleanupY(x, y, roomcnt)
int x, y;
void * roomcnt;
{
	if (Is_waterlevel(&u.uz)) return;

	if (levl[x][y].typ < GRAVEWALL)
		return;
	if (levl[x][y].typ >= SDOOR && levl[x][y].typ <= SCORR)
		return;
	if ((levl[x][y].wall_info & W_NONDIGGABLE) != 0)
		return;
	if (levl[x][y].typ == DRAWBRIDGE_UP || levl[x][y].typ == DRAWBRIDGE_DOWN)
		return;
	if (levl[x][y].typ >= DOOR && levl[x][y].typ <= STRAWMATTRESS)
		return;

	(*(int *)roomcnt)++;

	/* Get rid of stone at x, y */
	levl[x][y].typ = CORR;
	blockorunblock_point(x,y);
	if (!(levl[x][y].wall_info & W_HARDGROWTH)) levl[x][y].wall_info |= W_EASYGROWTH;
	newsym(x,y);
}

STATIC_PTR void
do_lockfloodP(x, y, poolcnt)
int x, y;
void * poolcnt;
{
	register struct monst *mtmp;
	register struct trap *ttmp;
	int randomamount = 0;
	int randomx, randomy;
	if (!rn2(25)) randomamount += rnz(2);
	if (!rn2(125)) randomamount += rnz(5);
	if (!rn2(625)) randomamount += rnz(20);
	if (!rn2(3125)) randomamount += rnz(50);
	if (isaquarian) {
		if (!rn2(25)) randomamount += rnz(2);
		if (!rn2(125)) randomamount += rnz(5);
		if (!rn2(625)) randomamount += rnz(20);
		if (!rn2(3125)) randomamount += rnz(50);
	}

	if (In_sokoban(&u.uz) && rn2(5)) return;

	while (randomamount) {
		randomamount--;
		randomx = rn1(COLNO-3,2);
		randomy = rn2(ROWNO);
		if (isok(randomx, randomy) && ((levl[randomx][randomy].wall_info & W_NONDIGGABLE) == 0) && (levl[randomx][randomy].typ == ROOM || levl[randomx][randomy].typ == CORR || (levl[randomx][randomy].typ == DOOR && levl[randomx][randomy].doormask == D_NODOOR) ) ) {

			if (rn2(3)) doorlockX(randomx, randomy, TRUE);
			else {
				if (levl[randomx][randomy].typ != DOOR) levl[randomx][randomy].typ = STONE;
				else levl[randomx][randomy].typ = CROSSWALL;
				blockorunblock_point(randomx,randomy);
				if (!(levl[randomx][randomy].wall_info & W_EASYGROWTH)) levl[randomx][randomy].wall_info |= W_HARDGROWTH;
				del_engr_at(randomx, randomy);

				if ((mtmp = m_at(randomx, randomy)) != 0) {
					(void) minliquid(mtmp);
				} else {
					newsym(randomx,randomy);
				}

			}
		}
	}

	if (rn2(3)) doorlockX(x, y, TRUE);

	if ((rn2(1 + distmin(u.ux, u.uy, x, y))) ||
	    (sobj_at(BOULDER, x, y)) || (levl[x][y].wall_info & W_NONDIGGABLE) != 0 || (levl[x][y].typ != CORR && levl[x][y].typ != ROOM && (levl[x][y].typ != DOOR || levl[x][y].doormask != D_NODOOR) ))
		return;

	(*(int *)poolcnt)++;

	if (!((*(int *)poolcnt) && (x == u.ux) && (y == u.uy))) {
		/* Put a wall at x, y */
		if (levl[x][y].typ != DOOR) levl[x][y].typ = STONE;
		else levl[x][y].typ = CROSSWALL;
		blockorunblock_point(x,y);
		if (!(levl[x][y].wall_info & W_EASYGROWTH)) levl[x][y].wall_info |= W_HARDGROWTH;
		del_engr_at(x, y);

		if ((mtmp = m_at(x, y)) != 0) {
			(void) minliquid(mtmp);
		} else {
			newsym(x,y);
		}
	} else if ((x == u.ux) && (y == u.uy)) {
		(*(int *)poolcnt)--;
	}

}

STATIC_PTR void
do_megafloodingO(x, y, poolcnt)
int x, y;
void * poolcnt;
{
	register struct monst *mtmp;
	register struct trap *ttmp;
	int randomamount = 0;
	int randomx, randomy;
	if (!rn2(25)) randomamount += rnz(2);
	if (!rn2(125)) randomamount += rnz(5);
	if (!rn2(625)) randomamount += rnz(20);
	if (!rn2(3125)) randomamount += rnz(50);
	if (isaquarian) {
		if (!rn2(25)) randomamount += rnz(2);
		if (!rn2(125)) randomamount += rnz(5);
		if (!rn2(625)) randomamount += rnz(20);
		if (!rn2(3125)) randomamount += rnz(50);
	}

	if (In_sokoban(&u.uz) && rn2(5)) return;

	if (Aggravate_monster) {
		u.aggravation = 1;
		reset_rndmonst(NON_PM);
	}

	while (randomamount) {
		randomamount--;
		randomx = rn1(COLNO-3,2);
		randomy = rn2(ROWNO);
		if (isok(randomx, randomy) && !MON_AT(randomx, randomy) && (levl[randomx][randomy].typ == ROOM || levl[randomx][randomy].typ == CORR) ) {

			levl[randomx][randomy].typ = MOAT;
			if (!rn2(3)) makemon(mkclass(S_EEL,0), randomx, randomy, NO_MM_FLAGS);

			del_engr_at(randomx, randomy);
	
			if ((mtmp = m_at(randomx, randomy)) != 0) {
				(void) minliquid(mtmp);
			} else {
				newsym(randomx,randomy);
			}

		}
	}

	if ((rn2(1 + distmin(u.ux, u.uy, x, y))) || !rn2(3) || 
	    (sobj_at(BOULDER, x, y)) || (levl[x][y].typ != ROOM && levl[x][y].typ != CORR) || MON_AT(x, y))
		return;

	(*(int *)poolcnt)++;

	if (!((*(int *)poolcnt) && (x == u.ux) && (y == u.uy))) {
		/* Put a pool at x, y */

		levl[x][y].typ = MOAT;
		if (!rn2(3)) makemon(mkclass(S_EEL,0), x, y, NO_MM_FLAGS);

		del_engr_at(x, y);

		if ((mtmp = m_at(x, y)) != 0) {
			(void) minliquid(mtmp);
		} else {
			newsym(x,y);
		}
	} else if ((x == u.ux) && (y == u.uy)) {
		(*(int *)poolcnt)--;
	}

	u.aggravation = 0;

}

STATIC_PTR void
do_terrainfloodP(x, y, poolcnt)
int x, y;
void * poolcnt;
{
	register struct monst *mtmp;
	register struct trap *ttmp;
	int randomamount = 0;
	int randomx, randomy;
	if (!rn2(25)) randomamount += rnz(2);
	if (!rn2(125)) randomamount += rnz(5);
	if (!rn2(625)) randomamount += rnz(20);
	if (!rn2(3125)) randomamount += rnz(50);
	if (isaquarian) {
		if (!rn2(25)) randomamount += rnz(2);
		if (!rn2(125)) randomamount += rnz(5);
		if (!rn2(625)) randomamount += rnz(20);
		if (!rn2(3125)) randomamount += rnz(50);
	}

	if (In_sokoban(&u.uz) && rn2(5)) return;

	while (randomamount) {
		randomamount--;
		randomx = rn1(COLNO-3,2);
		randomy = rn2(ROWNO);
		if (isok(randomx, randomy) && (levl[randomx][randomy].typ == ROOM || levl[randomx][randomy].typ == CORR) ) {
			levl[randomx][randomy].typ = randomwalltype();
			blockorunblock_point(randomx,randomy);
			if (!(levl[randomx][randomy].wall_info & W_EASYGROWTH)) levl[randomx][randomy].wall_info |= W_HARDGROWTH;
			del_engr_at(randomx, randomy);
	
			if ((mtmp = m_at(randomx, randomy)) != 0) {
				(void) minliquid(mtmp);
			} else {
				newsym(randomx,randomy);
			}

		}
	}

	if ((rn2(1 + distmin(u.ux, u.uy, x, y))) ||
	    (sobj_at(BOULDER, x, y)) || (levl[x][y].typ != ROOM && levl[x][y].typ != CORR))
		return;

	(*(int *)poolcnt)++;

	if (!((*(int *)poolcnt) && (x == u.ux) && (y == u.uy))) {
		/* Put a pool at x, y */
		levl[x][y].typ = randomwalltype();
		blockorunblock_point(x,y);
		if (!(levl[x][y].wall_info & W_EASYGROWTH)) levl[x][y].wall_info |= W_HARDGROWTH;
		del_engr_at(x, y);

		if ((mtmp = m_at(x, y)) != 0) {
			(void) minliquid(mtmp);
		} else {
			newsym(x,y);
		}
	} else if ((x == u.ux) && (y == u.uy)) {
		(*(int *)poolcnt)--;
	}

}

/** Remove water tile at x,y. */
STATIC_PTR void
undo_floodM(x, y, roomcnt)
int x, y;
void * roomcnt;
{
	if ((levl[x][y].typ != POOL) &&
	    (levl[x][y].typ != MOAT) &&
	    (levl[x][y].typ != WATER) &&
	    (levl[x][y].typ != FOUNTAIN))
		return;

	(*(int *)roomcnt)++;

	/* Get rid of a pool at x, y */
	levl[x][y].typ = ROOM;
	newsym(x,y);
}

void
elemental_imbue(elemtype)
int elemtype;
{
	if (!uwep) return; /* bug */

	switch (elemtype) {
		case 1:
			artilist[ART_FIRE_SWING].otyp = uwep->otyp;
			break;
		case 2:
			artilist[ART_FROST_SWING].otyp = uwep->otyp;
			break;
		case 3:
			artilist[ART_SHOCK_SWING].otyp = uwep->otyp;
			break;
	}
}

/* Amy change: reaching certain milestones allows specific artifacts to randomly generate from that point on
 * this is done by removing the NOGEN flag from them; that change is saved into the savegame file */
void
de_energise_artifact(artinum)
int artinum;
{
	artilist[artinum].spfx &= ~SPFX_NOGEN;
}

/* handle some special cases; must be called after role_init() */
STATIC_OVL void
hack_artifacts()
{
	struct artifact *art;
	int alignmnt = aligns[flags.initalign].value;

	memcpy(artilist, artilist_pre, sizeof(artilist));

	/* Fix up the alignments of "gift" artifacts */
	for (art = artilist+1; art->otyp; art++) {
	    if (art->role == Role_switch && art->alignment != A_NONE)
		art->alignment = alignmnt;

		if (art->attk.adtyp > AD_PHYS && !(art->spfx & (SPFX_DBONUS | SPFX_ATTK)) ) {
			impossible("BUG! artifact %s lacks SPFX_ATTK flag", art->name);
		}

	}

	/* Excalibur can be used by any lawful character, not just knights */
	if (!Role_if(PM_KNIGHT))
	    artilist[ART_EXCALIBUR].role = NON_PM;

	init_randarts();

#if 0
	/* Fix up the gifts */
	if (urole.gift1arti) {
		artilist[urole.gift1arti].alignment = alignmnt;
		artilist[urole.gift1arti].role = Role_switch;
	}
	if (urole.gift2arti) {
		artilist[urole.gift2arti].alignment = alignmnt;
		artilist[urole.gift2arti].role = Role_switch;
	}
#endif
	/* Fix up the quest artifact */
	if (urole.questarti) {
	    artilist[urole.questarti].alignment = alignmnt;
	    artilist[urole.questarti].role = Role_switch;
	}
	return;
}

void
init_randarts()
{
	/* randarts - the code in this file is from dnethack (thanks Chris) with adaptations --Amy */
	/* base item: LONG_SWORD = melee weapon, BOW = launcher, DART = missile, LEATHER_ARMOR = suit,
	 * VICTORIAN_UNDERWEAR = shirt, ORCISH_CLOAK = cloak, HELMET = helm, REGULAR_GLOVES = gloves,
	 * SHIELD = shield, LOW_BOOTS = boots, RIN_AGGRAVATE_MONSTER = ring, AMULET_OF_STRANGULATION = amulet,
	 * WAN_MAKE_INVISIBLE = wand, SPE_MAGICTORCH = spellbook */

	artilist[ART_SOULCALIBUR].otyp = randartmeleeweapon();
	artilist[ART_PLAY_FIGUT_EIGHT].otyp = randartmeleeweapon();
	artilist[ART_DAMON_S_SHOCK].otyp = randartmeleeweapon();
	artilist[ART_MOURNBLADE].otyp = randartmeleeweapon();
	artilist[ART_NERF_BRAND].otyp = randartmeleeweapon();
	artilist[ART_GRISGREN].otyp = randartmeleeweapon();
	artilist[ART_POSTSCHEME_M].otyp = randartmeleeweapon();
	artilist[ART_WINTERHOLD_S_KEEP].otyp = randartmeleeweapon();
	artilist[ART_DAT_S_GOD].otyp = randartmeleeweapon();
	artilist[ART_HER_UNREACHABLE_BROOK].otyp = randartmeleeweapon();
	artilist[ART_KOPKILLER].otyp = randartmeleeweapon();
	artilist[ART_THIS_TRENCH_WAR_HAS_BEEN_F].otyp = randartmeleeweapon();
	artilist[ART_SKOGLO].otyp = randartmeleeweapon();
	artilist[ART_UNDEADBANE].otyp = randartmeleeweapon();
	artilist[ART_RAINBOWSWANDIR].otyp = randartmeleeweapon();
	artilist[ART_MAGDALENA_S_CUDDLEWEAPON].otyp = randartmeleeweapon();
	artilist[ART_WIZARDBANE].otyp = randartmeleeweapon();
	artilist[ART_VORPAL_EDGE].otyp = randartmeleeweapon();
	artilist[ART_FINAL_CONSEQUENCE].otyp = randartmeleeweapon();
	artilist[ART_DARK_MAGIC].otyp = randartsuit();
	artilist[ART_ENCHANTED__OF_DEFUSING].otyp = randartsuit();
	artilist[ART_COMPLETE_ARMORING].otyp = randartsuit();
	artilist[ART_RAND_ARM].otyp = randartsuit();
	artilist[ART_HEART_INFACT].otyp = randartsuit();
	artilist[ART_AMMY_S_WAIL].otyp = randartsuit();
	artilist[ART_STAND_YOU_FORWARDS__THERE_].otyp = randartsuit();
	artilist[ART_BEAM_CONTROL].otyp = randartmeleeweapon();
	artilist[ART_SANDRA_S_SECRET_WEAPON].otyp = randartmeleeweapon();
	artilist[ART_FINAL_DOOR_SOLUTION].otyp = randartmeleeweapon();
	artilist[ART_DUMBOAK_S_HEW].otyp = randartmeleeweapon();
	artilist[ART_POWER_AMMO].otyp = randartmissile();
	artilist[ART_DARTHADART].otyp = randartmissile();
	artilist[ART_MAGISTUS].otyp = randartmissile();
	artilist[ART_PAUERED_BY_THE_CAP].otyp = randartmissile();
	artilist[ART_DESSINTERGRATE].otyp = randartmissile();
	artilist[ART_BLOBLOBLOBLOBLO].otyp = randartlauncher();
	artilist[ART_SHENA_S_PANTY].otyp = randartlauncher();
	artilist[ART_BUCK_SHOT].otyp = randartlauncher();
	artilist[ART_PSCHIUDITT].otyp = randartlauncher();
	artilist[ART_RATTATTATTATTATT].otyp = randartlauncher();
	artilist[ART_FLAM_R].otyp = randartlauncher();
	artilist[ART_SURESHOT].otyp = randartlauncher();
	artilist[ART_STINGWING].otyp = randartmissile();
	artilist[ART_PLEINLY].otyp = randartshirt();
	artilist[ART_NOBILE_MOBILITY].otyp = randartshirt();
	artilist[ART_ALL_IN_ONE_EFF].otyp = randartshirt();
	artilist[ART_TILLMANN_S_TARGET].otyp = randartshirt();
	artilist[ART_THEY_ALL_FEEL_FLEECY].otyp = randartshirt();
	artilist[ART_ANTIMAGIC_FIELD].otyp = randartshirt();
	artilist[ART_NATALIA_IS_LOVELY_BUT_DANG].otyp = randartshirt();
	artilist[ART_TAPE_ARMAMENT].otyp = randartsuit();
	artilist[ART_NARYA].otyp = randartring();
	artilist[ART_ADELISA_S_HIDING_GAME].otyp = randartring();
	artilist[ART_LAISHA_DEAL].otyp = randartring();
	artilist[ART_SHARD_FROM_MORGOTH_S_CROWN].otyp = randartring();
	artilist[ART_CATHAN_S_SIGIL].otyp = randartring();
	artilist[ART_XANATHAR_S_RING_OF_PROOF].otyp = randartring();
	artilist[ART_RING_OF_EVERYTHING_RESISTA].otyp = randartring();
	artilist[ART_VERSION_CONTROL].otyp = randartring();
	artilist[ART_FLEEING_MINE_MAIL].otyp = randartsuit();
	artilist[ART_GREY_FUCKERY].otyp = randartsuit();
	artilist[ART_LITTLE_PENIS_WANKER].otyp = randartsuit();
	artilist[ART_D_TYPE_EQUIPMENT].otyp = randartsuit();
	artilist[ART_INCREDIBLE_SWEETNESS].otyp = randartsuit();
	artilist[ART_QUEEN_ARTICUNO_S_HULL].otyp = randartsuit();
	artilist[ART_IT_POWER_KNOEPP].otyp = randartsuit();
	artilist[ART_DON_SUICUNE_USED_SELFDESTR].otyp = randartsuit();
	artilist[ART_WONDERCLOAK].otyp = randartcloak();
	artilist[ART_LIGNES_ENZYMES].otyp = randartcloak();
	artilist[ART_WHISPERWIND_CLOAK].otyp = randartcloak();
	artilist[ART_GLAE].otyp = randartmeleeweapon();
	artilist[ART_FIRM_TOP].otyp = randartcloak();
	artilist[ART_SHROUD].otyp = randartcloak();
	artilist[ART_PREIM_OH].otyp = randartcloak();
	artilist[ART_LIBRARY_HIDING].otyp = randartcloak();
	artilist[ART_BAMSEL_IN_THE_WAY].otyp = randartcloak();
	artilist[ART_EVELINE_S_CIVIL_MANTLE].otyp = randartcloak();
	artilist[ART_INA_S_OVERCOAT].otyp = randartcloak();
	artilist[ART_GROUNDBUMMER].otyp = randartcloak();
	artilist[ART_RITA_S_LOVELY_OVERGARMENT].otyp = randartcloak();
	artilist[ART_LUNAR_ECLIPSE_TONIGHT].otyp = randartcloak();
	artilist[ART_FONEUZIK].otyp = randarthelm();
	artilist[ART_TEJUS__VACANCY].otyp = randarthelm();
	artilist[ART_SAGE_S_HELM].otyp = randarthelm();
	artilist[ART_LORSKEL_S_SPEED].otyp = randarthelm();
	artilist[ART_HEAD_W].otyp = randarthelm();
	artilist[ART_EFFICIENT_SHARING].otyp = randarthelm();
	artilist[ART_NUTRITION_AND_DIETETICS].otyp = randarthelm();
	artilist[ART_COMPLETE_SIGHT].otyp = randarthelm();
	artilist[ART_SUK_ME_HAHAHAHAHAH].otyp = randarthelm();
	artilist[ART_TEN_MINUTES_COLDER].otyp = randarthelm();
	artilist[ART_KAWA_JUR_FES].otyp = randarthelm();
	artilist[ART____DOT__ALIEN_RADIO].otyp = randarthelm();
	artilist[ART_NADJA_S_DARKNESS_GENERATOR].otyp = randarthelm();
	artilist[ART_THA_WALL].otyp = randartsuit();
	artilist[ART_LLLLLLLLLLLLLM].otyp = randarthelm();
	artilist[ART_SPELLSNIPE].otyp = randartgloves();
	artilist[ART_GLENNIS_DOWNS].otyp = randartgloves();
	artilist[ART_ENTROPI_CONTACT].otyp = randartgloves();
	artilist[ART_REAL_FORCE].otyp = randartgloves();
	artilist[ART_RED_CORDS_OF_ILMATER].otyp = randartgloves();
	artilist[ART_MELUGAS_ROCKET].otyp = randartgloves();
	artilist[ART_ARABELLA_S_GREAT_BANISHER].otyp = randartgloves();
	artilist[ART_KROL_GR].otyp = randartgloves();
	artilist[ART_A_LITTLE_SUGAR].otyp = randartgloves();
	artilist[ART_TARTSCH].otyp = randartshield();
	artilist[ART_SCUTUM_].otyp = randartshield();
	artilist[ART_SHIELD_OF_THORN].otyp = randartshield();
	artilist[ART_NO_FUTURE_BUT_AGONY].otyp = randartshield();
	artilist[ART_OF_VOIDING].otyp = randartshield();
	artilist[ART_THERMO_NUCLEAR_CHAMBER].otyp = randartshield();
	artilist[ART_FLUIDSHIELD].otyp = randartshield();
	artilist[ART_BONUS_HOLD].otyp = randartshield();
	artilist[ART_GREXIT_IS_NEAR].otyp = randartshield();
	artilist[ART_REAL_MEN_WEAR_PSYCHOS].otyp = randartshield();
	artilist[ART_ALLYNONE].otyp = randartboots();
	artilist[ART_JABINE_S_ORTHOGRAPHY].otyp = randartboots();
	artilist[ART_AMYBSOD_S_NEW_FOOTWEAR].otyp = randartboots();
	artilist[ART_FLYGEL_BOOTS].otyp = randartboots();
	artilist[ART_HIGHWAY_HUNTER].otyp = randartboots();
	artilist[ART_MANUELA_S_UNKNOWN_HEELS].otyp = randartboots();
	artilist[ART_HADES_THE_MEANIE].otyp = randartboots();
	artilist[ART_AMY_LOVES_AUTOCURSING_ITEM].otyp = randartboots();
	artilist[ART_BS_____].otyp = randartboots();
	artilist[ART_KHOR_S_REQUIRED_IDEA].otyp = randartboots();
	artilist[ART_ERROR_IN_PLAY_ENCHANTMENT].otyp = randartboots();
	artilist[ART_WHOA_HOLD_ON_DUDE].otyp = randartring();
	artilist[ART_PALMIA_PRIDE].otyp = randartring();
	artilist[ART_MAXIMUM_SHUTLOCK].otyp = randartring();
	artilist[ART_ACHROMANTIC_RING].otyp = randartring();
	artilist[ART_GOLDENIVY_S_ENGAGEMENT_RIN].otyp = randartring();
	artilist[ART_BUEING].otyp = randartamulet();
	artilist[ART_ROSINE_S_RAISE].otyp = randartamulet();
	artilist[ART_RAYVON_S_BEAM].otyp = randartamulet();
	artilist[ART_TYRANITAR_S_OWN_GAME].otyp = randartamulet();
	artilist[ART_PURPLE_ARBALEST].otyp = randartamulet();
	artilist[ART_BEGGER_S_PENDANT].otyp = randartamulet();
	artilist[ART_ONE_MOMENT_IN_TIME].otyp = randartamulet();
	artilist[ART_NAZGUL_S_REVENGE].otyp = randartamulet();
	artilist[ART_HARRY_S_BLACKTHORN_WAND].otyp = randartwand();
	artilist[ART_VIVARIUM_STICK].otyp = randartwand();
	artilist[ART_PROFESSOR_SNAPE_S_DILDO].otyp = randartwand();
	artilist[ART_FRENCH_MAGICAL_DEVICE].otyp = randartwand();
	artilist[ART_SAGGITTII].otyp = randartmissile();
	artilist[ART_BENTSHOT].otyp = randartlauncher();
	artilist[ART_JELLYWHACK].otyp = randartmeleeweapon();
	artilist[ART_SKODIT].otyp = randartmeleeweapon();
	artilist[ART_ONE_THROUGH_FOUR_SCEPTER].otyp = randartmeleeweapon();
	artilist[ART_AL_CANONE].otyp = randartlauncher();
	artilist[ART_VEIL_OF_MINISTRY].otyp = randartcloak();
	artilist[ART_SOVNGARDE_TUM_DA_SAL].otyp = randartcloak();
	artilist[ART_ZANKAI_HUNG_ZE_TUNG_DO_HAI].otyp = randartmeleeweapon();
	artilist[ART_AWKWARDNESS].otyp = randartmeleeweapon();
	artilist[ART_SCHWANZUS_LANGUS].otyp = randartmeleeweapon();
	artilist[ART_TRAP_DUNGEON_OF_SHAMBHALA].otyp = randartshirt();
	artilist[ART_ZERO_PERCENT_FAILURE].otyp = randarthelm();
	artilist[ART_RULE_CONFORMING_SCHWANZLUT].otyp = randarthelm();
	artilist[ART_HENRIETTA_S_HEAVY_CASTER].otyp = randartcloak();
	artilist[ART_ROFLCOPTER_WEB].otyp = randartsuit();
	artilist[ART_SHIVANHUNTER_S_UNUSED_PRIZ].otyp = randartsuit();
	artilist[ART_ARABELLA_S_ARTIFACT_CREATI].otyp = randartmeleeweapon();
	artilist[ART_VERSUS_ELECTRICALLY_BASED_].otyp = randartmeleeweapon();
	artilist[ART_ULTRA_ANNOYANCE].otyp = randartpolearm();
	artilist[ART_SHARDS_BRING_LUCK].otyp = randartpolearm();
	artilist[ART_ALABALAM_EN_VACUO_MAGICKA_].otyp = randartpolearm();
	artilist[ART_JENSEMAN_S_LUCK].otyp = randartpolearm();
	artilist[ART_CHATGPT_S_FREEZE].otyp = randartpolearm();
	artilist[ART_THUNDERING_GLAIVE].otyp = randartpolearm();
	artilist[ART_FROSTBITE_PIKE].otyp = randartpolearm();
	artilist[ART_FINALLY__A_USABLE_POLEARM_].otyp = randartpolearm();
	artilist[ART_TOTAL_GAUCHE].otyp = randartdagger();
	artilist[ART_ETHER_DAGGER].otyp = randartdagger();
	artilist[ART_HELICOPTER_TWIRL].otyp = randartquarterstaff();
	artilist[ART_SHIVERING_STAFF].otyp = randartquarterstaff();
	artilist[ART_HYSTERESIS_X].otyp = randartquarterstaff();
	artilist[ART_CASTOR_BOOST].otyp = randartquarterstaff();
	artilist[ART_GARBAGE_STAFF].otyp = randartquarterstaff();
	artilist[ART_WHY_DOES_THE_GAME_GENERATE].otyp = randartquarterstaff();
	artilist[ART_CUTRELEASE].otyp = randartknife();
	artilist[ART_FIRSTACKE].otyp = randartknife();
	artilist[ART_KNIFE_EM].otyp = randartknife();
	artilist[ART_GIVE_CRAP_A_BAD_NAME].otyp = randartknife();
	artilist[ART_TIARA_OF_AMNESIA].otyp = randarthelm();
	artilist[ART_FLUE_FLUE_FLUEFLUE_FLUE].otyp = randarthelm();
	artilist[ART_LIXERTYPIE].otyp = randartmeleeweapon();
	artilist[ART_SAMENESS_OF_CHRIS].otyp = randartmeleeweapon();
	artilist[ART_DONALD_TRUMP_S_RAGE].otyp = randartmeleeweapon();
	artilist[ART_PRICK_PASS].otyp = randartmeleeweapon();
	artilist[ART_THRANDUIL_LOSSEHELIN].otyp = randartmeleeweapon();
	artilist[ART_FEANARO_SINGOLLO].otyp = randartmeleeweapon();
	artilist[ART_WINSETT_S_BIG_DADDY].otyp = randartlauncher();
	artilist[ART_FEMINIST_GIRL_S_PURPLE_WEA].otyp = randartshirt();
	artilist[ART_LEA_S_SPOKESWOMAN_UNIFORM].otyp = randartcloak();
	artilist[ART_HERETICAL_FIGURE].otyp = randartcloak();
	artilist[ART_JANA_S_SECRET_CAR].otyp = randartcloak();
	artilist[ART_UNIMPLEMENTED_FEATURE].otyp = randarthelm();
	artilist[ART_FLAT_INSANITY].otyp = randarthelm();
	artilist[ART_FREEZE_OR_YES].otyp = randartgloves();
	artilist[ART_PRINCESS_BITCH].otyp = randartgloves();
	artilist[ART_WOULD_YOU_RAIGHT_THAT].otyp = randartgloves();
	artilist[ART_REFRACTURA].otyp = randartcontainernotricks();
	artilist[ART_FORTH_TOOLBOX].otyp = randartcontainernotricks();
	artilist[ART_MARC_S_WEAPON_MEMORY].otyp = randartcontainernotricks();
	artilist[ART_ANTIDOORBANE].otyp = randartunlocking();
	artilist[ART_GALLUS__TRINKET].otyp = randartunlocking();
	artilist[ART_BRASS_CLOSEL].otyp = randartunlocking();
	artilist[ART_CLIRR].otyp = randartlightsource();
	artilist[ART_COMPLETELY_QUIET___].otyp = randartlightsource();
	artilist[ART_OVERPOWEREMENT_RADII].otyp = randartlightsource();
	artilist[ART_XAW_MUNNATS_PFOUT].otyp = randartlightsource();
	artilist[ART_SELF_SIMILARITY].otyp = randartcontainernotricks();
	artilist[ART_FLATGIRL].otyp = randartcontainerplustricks();
	artilist[ART_BESTANDING_IN_THE_WEATHER].otyp = randartcontainerplustricks();
	artilist[ART_NO_STOPPING_THE_COURIER].otyp = randartcontainerplustricks();
	artilist[ART_DIFFICULTY__].otyp = randartgloves();
	artilist[ART_SWARM_SOFT_HIGH_HEELS].otyp = randartboots();
	artilist[ART_WEAK_FROM_HUNGER].otyp = randartboots();
	artilist[ART_ARABELLA_S_RESIST_COLD].otyp = randartring();
	artilist[ART_RATSCH_WATSCH].otyp = randartamulet();
	artilist[ART_ARABELLA_S_PRECIOUS_GADGET].otyp = randartamulet();
	artilist[ART_ARABELLA_S_WARDING_HOE].otyp = randartmeleeweapon();
	artilist[ART_SHAPETAKE_NUMBER_FIVE].otyp = randartcloak();
	artilist[ART_ARABELLA_S_WAND_BOOSTER].otyp = randartcloak();
	artilist[ART_INTELLIGENT_POPE].otyp = randartlauncher();
	artilist[ART_RNG_S_PRIDE].otyp = randartsuit();
	artilist[ART_RNG_S_JOY].otyp = randartgloves();
	artilist[ART_HOLIER_THAN_THOU].otyp = randartcontainerplustricks();
	artilist[ART_RNG_S_SEXINESS].otyp = randartboots();
	artilist[ART_RNG_S_EMBRACE].otyp = randartcloak();
	artilist[ART_RNG_S_GRIMACE].otyp = randarthelm();
	artilist[ART_JUBELJUBIJEEAH].otyp = randartspellbook();
	artilist[ART_IF_I____HEAVEN_GOT_YOU_].otyp = randartspellbook();
	artilist[ART_KITCHI_KITCHI_JAJA_SADSA].otyp = randartspellbook();
	artilist[ART_SEVE_BEFORE__SEVE_BEFINE].otyp = randartspellbook();
	artilist[ART_SHE_S_PUSH_IS_SO_PUSH].otyp = randartspellbook();
	artilist[ART_DOUBLE_U_BAEIBAE].otyp = randartspellbook();
	artilist[ART_MY_SIGHT_IS_VITAL].otyp = randartspellbook();
	artilist[ART_LOOKING_FOR_A_CURE_FOR_MAD].otyp = randartspellbook();
	artilist[ART_TELE_FANTASTIC].otyp = randartspellbook();
	artilist[ART_PURPLE_RAIN__PURPLE_RAIN__].otyp = randartspellbook();
	artilist[ART_I__GONNA_SUCK_UP_THE_SUN__].otyp = randartspellbook();
	artilist[ART_IN_THE_BED_GEWICKED].otyp = randartspellbook();
	artilist[ART_BAD_BEY].otyp = randartspellbook();
	artilist[ART_LEVALA_STING_LOVE].otyp = randartspellbook();
	artilist[ART_I_PONSER_TO_MAKE_STINGER_B].otyp = randartspellbook();
	artilist[ART_SCARS_ETCHED_BY_FLAME].otyp = randartspellbook();
	artilist[ART_O_SACCADO].otyp = randartspellbook();
	artilist[ART_BUILDING_M_WORK].otyp = randartspellbook();
	artilist[ART_ORANI_IS_SOMEBODY].otyp = randartspellbook();
	artilist[ART_COMPLETE_MON_DIEU].otyp = randartspellbook();
	artilist[ART_AGATHE_BAUER].otyp = randartspellbook();
	artilist[ART_ANNELIESE_BROWN].otyp = randartspellbook();
	artilist[ART_I_WILL_THINK_ABOUT_YOU].otyp = randartspellbook();
	artilist[ART_DEL_OLELONG].otyp = randartspellbook();
	artilist[ART_DUEDELDUEDELDUEDELDUEDELDU].otyp = randartspellbook();
	artilist[ART_CAUSE_I_M_A_CHEATER].otyp = randartspellbook();
	artilist[ART_BATMAN_NIGHT].otyp = randartspellbook();
	artilist[ART_NIKKENIKKENIK].otyp = randartspellbook();
	artilist[ART_POLITICAL_CORRECTNESS_FOR_].otyp = randartspellbook();
	artilist[ART_DOWNDRIVE].otyp = randartimplant();
	artilist[ART_I_LL_GIVE_YOU_A_GENDER_STA].otyp = randartimplant();
	artilist[ART_CORTEX_COPROCESSOR].otyp = randartimplant();
	artilist[ART_ND___NND_D___NDMD__DM_D_D_].otyp = randartimplant();
	artilist[ART_ARABELLA_S_EXCHANGER].otyp = randartimplant();
	artilist[ART_SYMPLANT].otyp = randartimplant();
	artilist[ART_MAXHIT_BOOST].otyp = randartimplant();
	artilist[ART_AMULET_OF_SPLENDOR].otyp = randartamulet();
	artilist[ART_FASTPLANT].otyp = randartimplant();
	artilist[ART_IRON_OF_INNERMOST_JOY].otyp = randartimplant();
	artilist[ART_UPSIDE_DOWN_PLAYING_CARD].otyp = randartscroll();
	artilist[ART_BERRYBREW].otyp = randartpotion();
	artilist[ART_CURSED_WITH_THE_WORST].otyp = randartbadgraystone();
	artilist[ART_USELESS_THING_BECOMES_USEF].otyp = randartbadgraystone();
	artilist[ART_WOE_AKUET_AAAAAAA].otyp = randartbadgraystone();
	artilist[ART_MI_AKUS_NEEEEEE].otyp = randartbadgraystone();
	artilist[ART_ONE_IN_FOUR].otyp = randartbadgraystone();
	artilist[ART_HAVE_IT_ALL_BUT_NOT_GET].otyp = randartbadgraystone();
	artilist[ART_DOUBLESHELL].otyp = randartfeminismjewel();
	artilist[ART_ALL_THE_FRAGRANT_GIRLS].otyp = randartfeminismjewel();
	artilist[ART_HOW_LONG_LASTS_IT_].otyp = randartfeminismjewel();
	artilist[ART_FEMITY_SOLVE].otyp = randartfeminismjewel();
	artilist[ART_MINIMAL_MINI_ME].otyp = randartfeminismjewel();
	artilist[ART_NOT_GONNA_CONTAMINATE].otyp = randartfeminismjewel();
	artilist[ART_JYL__NOT_XLATED_CALL_KEN].otyp = randartfeminismjewel();
	artilist[ART_QUE_TANGHERISONJA].otyp = randartfeminismjewel();
	artilist[ART_PHILOSOPHER_S_STONE].otyp = randartfeminismjewel();
	artilist[ART_VAPER_BAPER].otyp = randartball();
	artilist[ART_ICED_OUT_COMPUTER_ON_A_CHA].otyp = randartball();
	artilist[ART_DOCKEM_GOOD].otyp = randartball();
	artilist[ART_ARABELLA_S_THINNER].otyp = randartball();
	artilist[ART_YES_OCCIFER].otyp = randartchain();
	artilist[ART_STREEEEEAM].otyp = randartchain();
	artilist[ART_DON_T_GO_AWAY].otyp = randartchain();
	artilist[ART_TSCHEND_FOR_ETERNITY].otyp = randartchain();
	artilist[ART_CHAINS_OF_MALCANTHET].otyp = randartchain();
	artilist[ART_MACHINE_THAT_GOES_PLING].otyp = randartgem();
	artilist[ART_BURTHYST___DO_THIS].otyp = randartgem();
	artilist[ART_COCKBANGER_ARMOR].otyp = randartsuit();
	artilist[ART_WHILEHOLD].otyp = randartlightsaber();
	artilist[ART_TAVION_S_CHARGE].otyp = randartlightsaber();
	artilist[ART_LORD_SIDIOUS__SECRET_WEAPO].otyp = randartlightsaber();
	artilist[ART_FOR_STYGWYR_].otyp = randartlightsaber();
	artilist[ART_LIGHT_____STATED_].otyp = randartlightsaber();
	artilist[ART_OWENER].otyp = randartlightsaber();
	artilist[ART_CHARGING_MADE_EASY].otyp = randartlightsaber();
	artilist[ART_THAIFORCE].otyp = randartlightsaber();
	artilist[ART_HALF_SUPER_ENCHANTMENT].otyp = randartlightsaber();
	artilist[ART_WEDIFORCE].otyp = randartvenom();
	artilist[ART_RIDGET_PHASTO].otyp = randartvenom();
	artilist[ART_ACIDFALL].otyp = randartlongsword();
	artilist[ART_GUILDED_MISDIRECTION].otyp = randartlongsword();
	artilist[ART_FLYING_DRAGON_SWORD].otyp = randartlongsword();
	artilist[ART_SILVER_SKY].otyp = randartlongsword();
	artilist[ART_AVENGER].otyp = randartlongsword();
	artilist[ART_SINGING_SWORD].otyp = randartlongsword();
	artilist[ART_ACIDIRGE].otyp = randartlongsword();
	artilist[ART_ITAK_HONE].otyp = randartlongsword();
	artilist[ART_AVALON].otyp = randartscimitar();
	artilist[ART_PIRATTERY].otyp = randartscimitar();
	artilist[ART_WORSE_CARNWENNAN].otyp = randartknife();
	artilist[ART_SEAFOAM].otyp = randarttrident();
	artilist[ART_UNLIMITED_MOON].otyp = randartflail();
	artilist[ART_DISMOUNTER].otyp = randartlance();
	artilist[ART_PHOENIX_LANCE].otyp = randartlance();
	artilist[ART_FINAL_DEATH].otyp = randartwhip();
	artilist[ART_MANEATER].otyp = randartshortsword();
	artilist[ART_HOMICIDE___].otyp = randartshortsword();
	artilist[ART_DIABLO_S_COLD_SMACKAGE].otyp = randartshortsword();
	artilist[ART_SKULL_SWORD].otyp = randartshortsword();
	artilist[ART_UNATTAINABLE_NINETEEN].otyp = randartshortsword();
	artilist[ART_GNOLLBANE].otyp = randarthammer();
	artilist[ART_HAMMA_HAMMA].otyp = randarthammer();
	artilist[ART_EMMA_S_SYMPATHY].otyp = randarthammer();
	artilist[ART_EMERALD_SWORD].otyp = randarttwohandedsword();
	artilist[ART_BLACK_MAW].otyp = randarttwohandedsword();
	artilist[ART_EXTREME_ENCHANTMENT].otyp = randarttwohandedsword();
	artilist[ART_BRUTISH_CLAYMORE].otyp = randarttwohandedsword();
	artilist[ART_AMALGAMATED_SKIES].otyp = randarttwohandedsword();
	artilist[ART_ATLANTEAN_ROYAL_SWORD].otyp = randarttwohandedsword();
	artilist[ART_SMASHIN].otyp = randartmace();
	artilist[ART_CELESTIAL_SCEPTRE].otyp = randartmace();
	artilist[ART_LOOKS_LIKE_A_DILDO].otyp = randartmace();
	artilist[ART_INDOBURDENIA_VIRII].otyp = randartmace();
	artilist[ART_KLOEB].otyp = randartclub();
	artilist[ART_SERRATE_STRIKE_ON_IT].otyp = randartclub();
	artilist[ART_BLOOD_MOON].otyp = randartclub();
	artilist[ART_NOOBY_BONUS_STYLE].otyp = randartaxe();
	artilist[ART_SEA_ANGERANCHOR].otyp = randartaxe();
	artilist[ART_HAKUNA_MAALUM].otyp = randartspear();
	artilist[ART_HOLYBASHER].otyp = randartflail();
	artilist[ART_RAISING_HEART].otyp = randartquarterstaff();
	artilist[ART_PSI_STAFF].otyp = randartquarterstaff();
	artilist[ART_LANCE_ARMSTRONG].otyp = randartlance();
	artilist[ART_GOLIATHBANE].otyp = randartsling();
	artilist[ART_ANCIENT_BIBLE_VERSE].otyp = randartsling();
	artilist[ART_VITRIOL_FROM_THE_LAB].otyp = randartsling();
	artilist[ART_FIREBIRD].otyp = randartboomerang();
	artilist[ART_STEAMBRINGER].otyp = randartbroadsword();
	artilist[ART_SKY_REFLECTED].otyp = randartbroadsword();
	artilist[ART_PENDULUM_OF_BALANCE].otyp = randartmace();
	artilist[ART_BLOODY_MACE].otyp = randartmace();
	artilist[ART_POLAR_STAR].otyp = randartmorningstar();
	artilist[ART_WHAT_A_BEAUTIFUL_MORNING].otyp = randartmorningstar();
	artilist[ART_OGRE_AND_GIANTSLAYER].otyp = randartmorningstar();
	artilist[ART_PARRYINGSTAFF].otyp = randartquarterstaff();
	artilist[ART_STONEBITER].otyp = randartpickaxe();
	artilist[ART_Y_SWORD].otyp = randartpickaxe();
	artilist[ART_HIBERNIA_SKIRIMI].otyp = randartpickaxe();
	artilist[ART_TSCHUEUU].otyp = randartcrossbow();
	artilist[ART_PIN_EM_ONCE].otyp = randartcrossbow();
	artilist[ART_SOUTHERN_CROSS].otyp = randartcrossbow();
	artilist[ART_SNATCHER].otyp = randartshortsword();
	artilist[ART_LUX_REGINA].otyp = randartflail();
	artilist[ART_REGINA_LUX].otyp = randartmorningstar();
	artilist[ART_HARPOON_OF_TRITON].otyp = randarttrident();
	artilist[ART_MERCILESS_MARE].otyp = randartunihorn();
	artilist[ART_CURE_GOOD].otyp = randartunihorn();
	artilist[ART_ENRAI].otyp = randartpolearm();
	artilist[ART_PRINCIPIUM_INCERTI].otyp = randartpolearm();
	artilist[ART_BOW_OF_HERCULES].otyp = randartbow();
	artilist[ART_BIBLICAL_PLAGUE].otyp = randartbow();
	artilist[ART_DOLORES__WINNING_STRAT].otyp = randartbow();
	artilist[ART_GRADIUS].otyp = randartshortsword();
	artilist[ART_U_TSCHELLI].otyp = randartpaddle();
	artilist[ART_TELESTAFFEN].otyp = randartrobe();
	artilist[ART_EVELYN_S_ROBE_OF_REVERSAL].otyp = randartrobe();
	artilist[ART_ZURA_S_DRESSCODE].otyp = randartrobe();
	artilist[ART_HANDSOME_THREESOME].otyp = randartrobe();
	artilist[ART_ROBUN_NUMBER].otyp = randartrobe();
	artilist[ART_ROBXOR_ZSCH].otyp = randartrobe();
	artilist[ART_PLEOGOLBE].otyp = randartblindfold();
	artilist[ART_SYLBE_S_LACK].otyp = randartblindfold();
	artilist[ART_JUSTIN_S_LIGHT].otyp = randartblindfold();
	artilist[ART_DIVINE_SEER].otyp = randartblindfold();
	artilist[ART_INKSCOVER].otyp = randartrobe();
	artilist[ART_ALTADOON_HERMA_MORA].otyp = randartrobe();
	artilist[ART_ETERNAL_BAMMELING].otyp = randartrobe();
	artilist[ART_CLAW_OF_GIERZAHN].otyp = randartclaw();
	artilist[ART_STOP_THE_SCRIPT_NONSENSE].otyp = randartclaw();
	artilist[ART_VIHAT_BAGUETTEN_BUS_STOP].otyp = randartclaw();
	artilist[ART_UT_RULER].otyp = randartsaber();
	artilist[ART_BREAD_FOR_THE_WORLD].otyp = randartgrinder();
	artilist[ART_MANABOOST].otyp = randartorb();
	artilist[ART_STEEL_ON_STEEL].otyp = randartknuckles();
	artilist[ART_FIVEONPIN].otyp = randartcrossbowbolt();
	artilist[ART_D____].otyp = randartarrow();
	artilist[ART_BE_CONSERVED].otyp = randartdart();
	artilist[ART_COB_AUTO].otyp = randartdart();
	artilist[ART_AMHIMITL].otyp = randartjavelin();
	artilist[ART_REGROWN_RESOURCE].otyp = randartjavelin();
	artilist[ART_NINJINGY].otyp = randartshuriken();
	artilist[ART_LET_IT_STAY].otyp = randartdragonscales();
	artilist[ART_PALATINO_S_CHOICE].otyp = randartdragonscales();
	artilist[ART_MENGHETA_MATIC].otyp = randartdragonscales();
	artilist[ART_HANGING_THREAD].otyp = randartdragonscales();
	artilist[ART_JACINTA_S_PRECIOUS].otyp = randartdragonscales();
	artilist[ART_KRAH_HOOOOO].otyp = randartdragonscales();
	artilist[ART_CLEAR_FIRST].otyp = randartdragonscales();
	artilist[ART_ICE_FROM_THE_NORTH].otyp = randartdragonscales();
	artilist[ART_PROTPOW].otyp = randartdragonscalemail();
	artilist[ART_PHILIPPO_S_VEST].otyp = randartdragonscalemail();
	artilist[ART_PARADOX_PUZZLE].otyp = randartdragonscalemail();
	artilist[ART_STRONG_SECOND].otyp = randartdragonscalemail();
	artilist[ART_IMPORTANT_DESIGN].otyp = randartdragonscalemail();
	artilist[ART_DONNICA_S_SUPERLATIVE].otyp = randartdragonscalemail();
	artilist[ART_HA_MONK].otyp = randartdragonscalemail();
	artilist[ART_CUDDLE_CHALLENGE].otyp = randartdragonscalemail();
	artilist[ART_PRISMATIC_DRAGON_PLATE].otyp = randartdragonscalemail();
	artilist[ART_POFFGO].otyp = randartdragonscaleshield();
	artilist[ART_QUENTIN_S_WARD].otyp = randartdragonscaleshield();
	artilist[ART_LOW_SURPRISE].otyp = randartdragonscaleshield();
	artilist[ART_DISTANT_THIRD].otyp = randartdragonscaleshield();
	artilist[ART_MYSTERIOUS_SYMBOL].otyp = randartdragonscaleshield();
	artilist[ART_EDIVA_S_SEE_THROUGH].otyp = randartdragonscaleshield();
	artilist[ART_IT_IS_COMPLETE_NOW].otyp = randartdragonscaleshield();
	artilist[ART_FROM_MASHHAD_TO_AHVAZ].otyp = randartdragonscaleshield();
	artilist[ART_DIG__OF_COURSE].otyp = randartmattock();
	artilist[ART_ZIN_BA].otyp = randartsaddle();
	artilist[ART_MARIKE_S_WALL_BUTT].otyp = randartsaddle();
	artilist[ART_VANCE_S_TAX].otyp = randartsaddle();
	artilist[ART_YET_ANOTHER__JUST_WATCH].otyp = randartsaddle();
	artilist[ART_AUTORA].otyp = randartsaddle();
	artilist[ART_KERSTIN_S_WILD_RIDE].otyp = randartsaddle();
	artilist[ART_YARA_S_HANDLE].otyp = randartsaddle();
	artilist[ART_RHINE_CROSSING].otyp = randartsaddle();
	artilist[ART_MARLOWE_S_CAMEL].otyp = randartsaddle();
	artilist[ART_INFINITE_RANGE].otyp = randartleash();
	artilist[ART_LUCY_S_CONFETTI_SHOWER].otyp = randartleash();
	artilist[ART_ELIJAH_S_MIGHT].otyp = randartleash();
	artilist[ART_MELANIE_S_ANIMOTALK].otyp = randartleash();
	artilist[ART_FEELDRAWERLOAD].otyp = randartelementhorn();
	artilist[ART_A_HOHES_U].otyp = randartelementhorn();
	artilist[ART_TURN_TO_ELEVEN].otyp = randartelementhorn();

	artilist[ART_RITA_S_CUTE_CHEAT].otyp = randartcloakX();
	artilist[ART_JANA_S_GRAVE_WALL].otyp = randartcloakX();
	artilist[ART_NIMER_AGAIN].otyp = randartcloakX();
	artilist[ART_GODOT_S_COFFEE_SUPPLY].otyp = randartcloakX();
	artilist[ART_ANCHORAGE_BATTLECOAT].otyp = randartcloakX();
	artilist[ART_SKI_CAN_CERIUM_FORM].otyp = randartcloakX();
	artilist[ART_CLOAK_OF_THE_UNHELD_POTATO].otyp = randartcloakX();
	artilist[ART_UNBINDALL_CHEAT].otyp = randartcloakX();
	artilist[ART_FIND_ME_NEVERTHELESS].otyp = randartcloakX();
	artilist[ART_OLD_PERSON_TALK].otyp = randartcloakX();
	artilist[ART_ROWALLAN_S_BALLING].otyp = randartbootsX();
	artilist[ART_GRAVE_ROUSE].otyp = randartbootsX();
	artilist[ART_NEIMA_S_GATE].otyp = randartbootsX();
	artilist[ART_VERA_S_EMBERTRAIL_BOOTS].otyp = randartbootsX();
	artilist[ART_HENRIETTA_S_DOGSHIT_BOOTS].otyp = randartbootsX();
	artilist[ART_FANNY_S_BROOK_THAT_YOU_MIS].otyp = randartbootsX();
	artilist[ART_IDEAL_BASE].otyp = randartbootsX();
	artilist[ART_DAT_NIGGA_S_GOT_DA_BLING].otyp = randartbootsX();
	artilist[ART_BUGBOOTS_OF_ERRORNESS].otyp = randartbootsX();
	artilist[ART_I_DON_T_PARTICULARLY_LIKE_].otyp = randartbootsX();
	artilist[ART_HOHO_DINGO].otyp = randartbootsX();
	artilist[ART_HIGHWAY_FIGHTER].otyp = randartbootsX();
	artilist[ART_SESDERIRO].otyp = randartmeleeweaponX();
	artilist[ART_JASIEEN_S_MESSING].otyp = randartmeleeweaponX();
	artilist[ART_BALL_SHOT_].otyp = randartmeleeweaponX();
	artilist[ART_ALL_IN_ALL_IS_THE_BEST_BAC].otyp = randartmeleeweaponX();
	artilist[ART_VORPALITY_TEMPTATION].otyp = randartmeleeweaponX();
	artilist[ART_ABSURD_OVERPOWEREDNESS].otyp = randartmeleeweaponX();
	artilist[ART_CHRISTIAN_SKY].otyp = randartmeleeweaponX();
	artilist[ART_POTATO_SKY].otyp = randartmeleeweaponX();
	artilist[ART_IGTOS_CORP__INC_].otyp = randartmeleeweaponX();
	artilist[ART_FOOTPRINTS_IN_THE_LABYRINT].otyp = randartmeleeweaponX();
	artilist[ART_GLELDRERAL].otyp = randartmeleeweaponX();
	artilist[ART_FIREPROOF_WALL].otyp = randartmeleeweaponX();
	artilist[ART_KHALIM_S_FEMUR].otyp = randartmeleeweaponX();
	artilist[ART_SPEARBLADE].otyp = randartmeleeweaponX();
	artilist[ART_EWW_THAT_S_DISGUSTING].otyp = randartmeleeweaponX();
	artilist[ART_GENDERGENDERGENDER].otyp = randartmeleeweaponX();
	artilist[ART_GALLOW_DIGS].otyp = randartmeleeweaponX();
	artilist[ART_RADIATOR_AREA].otyp = randartmeleeweaponX();
	artilist[ART_JESSICA_S_WINNING_STRIKE].otyp = randartmeleeweaponX();
	artilist[ART_MARKUS_S_JUSTICE].otyp = randartmeleeweaponX();
	artilist[ART_KATHARINA_S_MELEE_PROWESS].otyp = randartmeleeweaponX();
	artilist[ART_LICHBANE].otyp = randartmeleeweaponX();
	artilist[ART_FORKED_TONGUE].otyp = randartmeleeweaponX();
	artilist[ART_PROOFINGNESS_POOFS].otyp = randartmeleeweaponX();
	artilist[ART_ALL_SERIOUSNESS].otyp = randartmeleeweaponX();
	artilist[ART_KRONSCH_ZADROER_WOFF].otyp = randartmeleeweaponX();
	artilist[ART_SPECIAL_LACK].otyp = randartmeleeweaponX();
	artilist[ART_WING_WING].otyp = randartmeleeweaponX();
	artilist[ART_CARMOUFALSCH].otyp = randartspellbookX();
	artilist[ART_UUUUUU_UUU____FRIEND_WOULD].otyp = randartspellbookX();
	artilist[ART_COMUNDA_TRAENENGABE].otyp = randartspellbookX();
	artilist[ART_MARIA_MAGDALENA_AMONG_THE_].otyp = randartspellbookX();
	artilist[ART_AISHA__E_CU_TE_MOIR].otyp = randartspellbookX();
	artilist[ART_ABISIMIBAALA_].otyp = randartspellbookX();
	artilist[ART_YEAH__YEAH__ON_BARAKTO_N_G].otyp = randartspellbookX();
	artilist[ART_NO__THEY_MAY_NOT_DO_THIS_].otyp = randartspellbookX();
	artilist[ART_AMY_WHY_DO_YOU_ADD_ALL_THO].otyp = randartspellbookX();
	artilist[ART_AND_A_SWORD_TAKES_ME_III_A].otyp = randartspellbookX();
	artilist[ART_WONNENE_STARS_ABOVE_US].otyp = randartspellbookX();
	artilist[ART_DEMO_HAS_BOGUS_NUMBER_OF_D].otyp = randartspellbookX();
	artilist[ART_MY_CRUDE_DISTORTION].otyp = randartspellbookX();
	artilist[ART_CHANGE_CHANGE_CHANGE_CHANG].otyp = randartspellbookX();
	artilist[ART_LOVE_IS_A_GREAT_STORY__LOV].otyp = randartspellbookX();
	artilist[ART_WHEN_THE_CITY_SWEEPS].otyp = randartspellbookX();
	artilist[ART_YOU_SMELL_GEESH_MAMA].otyp = randartspellbookX();
	artilist[ART_ARMANDO_S_DRIVING_FORCE].otyp = randartspellbookX();
	artilist[ART_WIE_ES_AUCH_SEI].otyp = randartspellbookX();
	artilist[ART_MORTON_THEIRS_OF_RAVEL_RAD].otyp = randartspellbookX();
	artilist[ART_DEEP_FRIENDS].otyp = randartspellbookX();
	artilist[ART_HAE_HAE_HIIII].otyp = randartspellbookX();
	artilist[ART_FOR_MOMMY_EVER_FORSELESSAU].otyp = randartspellbookX();
	artilist[ART_LAWFIRE].otyp = randartspellbookX();
	artilist[ART_WAE_WAE_WAE_DAEDELDAEDELDA].otyp = randartspellbookX();
	artilist[ART_PRESIDENT_SCHIESSKANISTA].otyp = randartspellbookX();
	artilist[ART_KNBLOELOELOELODRIO].otyp = randartspellbookX();
	artilist[ART_DESERT_MAID].otyp = randartmeleeweaponX();
	artilist[ART_CYGNISWAN].otyp = randartmeleeweaponX();
	artilist[ART_TALKATOR].otyp = randartmeleeweaponX();
	artilist[ART_TRISMAGISTUS].otyp = randartmissileX();
	artilist[ART_MAGESOOZE].otyp = randartmeleeweaponX();
	artilist[ART_RESISTANT_RESISTOR].otyp = randartmeleeweaponX();
	artilist[ART_VERNON_S_POTTERBASHER].otyp = randartmeleeweaponX();
	artilist[ART_SCHWOINGELOINGELOING_OOOAR].otyp = randartmeleeweaponX();
	artilist[ART_GONDOLIN_S_HIDDEN_PASSAGE].otyp = randartmeleeweaponX();
	artilist[ART_FEMMY_S_LASH].otyp = randartmeleeweaponX();
	artilist[ART_CASQUE_OUTLOOK].otyp = randartmeleeweaponX();
	artilist[ART_UNFAIR_PEE].otyp = randartmeleeweaponX();
	artilist[ART_SEA_CAPTAIN_PIERCER].otyp = randartmeleeweaponX();
	artilist[ART_END_OF_LOOK_WORSE].otyp = randartmeleeweaponX();
	artilist[ART_SPACE_BEGINS_AFTER_HERE].otyp = randartmeleeweaponX();
	artilist[ART_CORINA_S_THUNDER].otyp = randartmeleeweaponX();
	artilist[ART_INNER_TUBE].otyp = randartmeleeweaponX();
	artilist[ART_SOLO_SLACKER].otyp = randartlauncherX();
	artilist[ART_SCENTFUL_PANTY].otyp = randartlauncherX();
	artilist[ART_AMMO_OF_THE_MACHINE].otyp = randartmissileX();
	artilist[ART_STREW_ANYWHERE].otyp = randartmissileX();
	artilist[ART_PIERCETHROUGH].otyp = randartmissileX();
	artilist[ART_DAE_OE_OE_OE_OE_OE].otyp = randartlauncherX();
	artilist[ART_CANNONEER].otyp = randartlauncherX();
	artilist[ART_SPEEDHACK].otyp = randartlauncherX();
	artilist[ART_RAYSWANDIR].otyp = randartquarterstaffX();
	artilist[ART_PIPPA_S_URGE].otyp = randartquarterstaffX();
	artilist[ART_STAFF_OF_INSANITY].otyp = randartquarterstaffX();
	artilist[ART_ELEMENTAL_STAFF].otyp = randartquarterstaffX();
	artilist[ART_FRISIA_S_TAIL].otyp = randartquarterstaffX();
	artilist[ART_MAGE_STAFF_OF_ETERNITY].otyp = randartquarterstaffX();
	artilist[ART_STAFF_OF_WILD_MAGIC].otyp = randartquarterstaffX();
	artilist[ART_CELL].otyp = randartquarterstaffX();
	artilist[ART_LYST_ERG].otyp = randartquarterstaffX();
	artilist[ART_DROWSING_ROD].otyp = randartquarterstaffX();
	artilist[ART_PAINBOWSWANDIR].otyp = randartbowX();
	artilist[ART_SHOTTE_RAIGHT].otyp = randartbowX();
	artilist[ART_DECREO_TALAM_LA_NOSTER_].otyp = randartbowX();
	artilist[ART_KRASCHEEP].otyp = randartbowX();
	artilist[ART_ARROW_RAIN].otyp = randartbowX();
	artilist[ART_EARTH_GAS_GUN].otyp = randartlauncherX();
	artilist[ART_FIRE_ALREADY].otyp = randartmissileX();
	artilist[ART_HUMAN_WIPEOUT].otyp = randartmeleeweaponX();
	artilist[ART_ESPECIALLYRANDARM].otyp = randartsuitX();
	artilist[ART_ODRA_ABILIO_BRIARIUM_DA_MA].otyp = randartsuitX();
	artilist[ART_GO_MIEFTLY_THEN_QUEUE__DAE].otyp = randartsuitX();
	artilist[ART_SPLINTER_ARMAMENT].otyp = randartsuitX();
	artilist[ART_BELLY_W].otyp = randartsuitX();
	artilist[ART_GENDERGENDERGENDERGENDERGE].otyp = randartsuitX();
	artilist[ART_CHIP_INFACT].otyp = randartsuitX();
	artilist[ART_AMMY_S_RNG_CHANGER].otyp = randartsuitX();
	artilist[ART_ADD_THE_MISSING_STAIRCASE].otyp = randartsuitX();
	artilist[ART_THERE_GOES_SHE_TO].otyp = randartsuitX();
	artilist[ART_HUNKSTERMAN].otyp = randartsuitX();
	artilist[ART_DUH_BEWEGEO_ZISCH].otyp = randartsuitX();
	artilist[ART_SEVEBREAKYOU__SEVEBREAK_].otyp = randartsuitX();
	artilist[ART_PLANTOPLIM].otyp = randartsuitX();
	artilist[ART_ELMHERE].otyp = randartsuitX();
	artilist[ART_LU_NONNAME].otyp = randartsuitX();
	artilist[ART_ALPHA_TAURI].otyp = randartsuitX();
	artilist[ART_ABSOLUTE_MONSTER_MAIL].otyp = randartsuitX();
	artilist[ART_RITA_S_TENDER_STILETTOS].otyp = randartbootsX();
	artilist[ART_EROTIC_STAT_TRAIN].otyp = randartbootsX();
	artilist[ART_POLYFITTED].otyp = randartrobeX();
	artilist[ART_GREGOR_S_STARLIT_VESTMENTS].otyp = randartrobeX();
	artilist[ART_SPECIAL_ROBUNG].otyp = randartrobeX();
	artilist[ART_COME_ON_AMMY].otyp = randartrobeX();
	artilist[ART_YETA_S_BEAR_BEING].otyp = randartrobeX();
	artilist[ART_ARMERVAULT].otyp = randartcontainernotricksX();
	artilist[ART_DIMSTORAGE].otyp = randartcontainernotricksX();
	artilist[ART_SEVERAL_DUNGEONS_WORTH_OF_].otyp = randartcontainernotricksX();
	artilist[ART_BRICK_CLOSEL].otyp = randartunlockingX();
	artilist[ART_KARLIAH_S_NUKA_BREAK].otyp = randartunlockingX();
	artilist[ART_RIMSKY_S_HAND_STAR].otyp = randartunlockingX();
	artilist[ART_NEVER_STOP_NOP].otyp = randartlightsourceX();
	artilist[ART_A_YARD_IS_NOT_A_METER].otyp = randartlightsourceX();
	artilist[ART_HOLE_IN_THE_TREE].otyp = randartlightsourceX();
	artilist[ART_D_N_H__D_N_H_].otyp = randartlightsourceX();
	artilist[ART_OMMMMMMMG_WISH_GET].otyp = randartcontainernotricksX();
	artilist[ART_TITODESC].otyp = randartcontainerplustricksX();
	artilist[ART_THREE_OF_CHARM].otyp = randartcontainerplustricksX();
	artilist[ART_CLONE_DYKE_TREASURE].otyp = randartcontainerplustricksX();
	artilist[ART_TINPLAGUE].otyp = randartcontainerplustricksX();
	artilist[ART_UPPERWEAVER_S_THREAD].otyp = randartrobeX();
	artilist[ART_LESS_PROTECTED_GLASS_CANNO].otyp = randartrobeX();
	artilist[ART_CHAOSWEAVER_ROBES].otyp = randartrobeX();
	artilist[ART_COPE_OF_THE_ELDRITCH_KNIGH].otyp = randartrobeX();
	artilist[ART_ROBE_OF_CLOSED_EYES].otyp = randartrobeX();
	artilist[ART_PANTAP].otyp = randartcloakX();
	artilist[ART_DAENNAE_DAENNAE_SCHNAEDDAE].otyp = randartcloakX();
	artilist[ART_HALF_MOON_TONIGHT].otyp = randartcloakX();
	artilist[ART_RUTH_S_DARK_FORCE].otyp = randarthelmX();
	artilist[ART_FIVE_HORNED_HELM].otyp = randarthelmX();
	artilist[ART_PEOPLE_DUMBING].otyp = randarthelmX();
	artilist[ART_HELM_OF_THE_ARCANE_ARCHER].otyp = randarthelmX();
	artilist[ART_MASK_OF_TLALOC].otyp = randarthelmX();
	artilist[ART_HOW_CAN_ONE_PLEASE_LOOK_LI].otyp = randarthelmX();
	artilist[ART_WEAR_OFF_THE_DAMN_RNG].otyp = randarthelmX();
	artilist[ART_REJU_GLUCK_GLUCK_GLUCK_BUG].otyp = randarthelmX();
	artilist[ART_POLINTOTAH].otyp = randartblindfoldX();
	artilist[ART_BERIT_S_SAGE].otyp = randartblindfoldX();
	artilist[ART_FRENCH_VERDICT].otyp = randartblindfoldX();
	artilist[ART_TRULY_AWESOMELIG].otyp = randartblindfoldX();
	artilist[ART_HAMBURG_ONE].otyp = randarthelmX();
	artilist[ART_ARABELLA_S_MELEE_POWER].otyp = randartmeleeweaponX();
	artilist[ART_ASBESTOS_MATERIAL].otyp = randartmeleeweaponX();
	artilist[ART_DO_NOT_DISPLAY_THE_CHARGES].otyp = randartmeleeweaponX();
	artilist[ART_GHAND].otyp = randartglovesX();
	artilist[ART_GODOT_S_DESK_SLAM].otyp = randartglovesX();
	artilist[ART_TANKS_A_LOT].otyp = randartglovesX();
	artilist[ART_GAUNTLETS_OF_YIN_AND_YANG].otyp = randartglovesX();
	artilist[ART_DIMVISION].otyp = randartglovesX();
	artilist[ART_AL_UD].otyp = randartshieldX();
	artilist[ART_I_M_GETTING_HUNGRY].otyp = randartshieldX();
	artilist[ART_DNETHACKC_NOONISHNESS].otyp = randartshieldX();
	artilist[ART_SHIELD_OF_THE_PALADIN].otyp = randartshieldX();
	artilist[ART_PROTECTION_SET].otyp = randartshieldX();
	artilist[ART_ALTERNATE_SPELLWEAVE].otyp = randartshieldX();
	artilist[ART_THATS_ENOUGH_RIGHT_THERE].otyp = randartshieldX();
	artilist[ART_CASTLE_CRUSH_GLITCH].otyp = randartshieldX();
	artilist[ART_FETTIS_SLOT].otyp = randartshieldX();
	artilist[ART_RONDITSCH].otyp = randartshieldX();
	artilist[ART_OF_NULLING].otyp = randartshieldX();
	artilist[ART_SUPER_ENERGY_LINES].otyp = randartshieldX();
	artilist[ART_CCC_CCC_CCCCCCC].otyp = randartshieldX();
	artilist[ART_FIVE_STAR_PARTY].otyp = randartshieldX();
	artilist[ART_GOEFFELBOEFFEL].otyp = randartbootsX();
	artilist[ART_GODOT_S_SUIT_SHOES].otyp = randartbootsX();
	artilist[ART_GUDRUN_S_STOMPING].otyp = randartbootsX();
	artilist[ART_TEMPERATOR].otyp = randartbootsX();
	artilist[ART_PEWWWWWWW].otyp = randartjavelinX();
	artilist[ART_VILYA].otyp = randartringX();
	artilist[ART_PREMATURE_RADIO_TRANSMISSI].otyp = randartringX();
	artilist[ART_TANGO_ALPHA_BRAVO].otyp = randartringX();
	artilist[ART_TO_JUDITHBIS].otyp = randartringX();
	artilist[ART_RING_OF_STEEL_DRAGON].otyp = randartringX();
	artilist[ART_MARK_OF_THE_RIGHTFUL_SCION].otyp = randartringX();
	artilist[ART_STAR_EMPEROR_S_RING].otyp = randartringX();
	artilist[ART_LOMYA].otyp = randartringX();
	artilist[ART_GREEN_COLOR].otyp = randartringX();
	artilist[ART_SCARAB_OF_ADORNMENT].otyp = randartringX();
	artilist[ART_SCHWUEU].otyp = randartamuletX();
	artilist[ART_ADELAIDE_S_RACING].otyp = randartamuletX();
	artilist[ART_CURSING_BROOCH].otyp = randartamuletX();
	artilist[ART_CURSING_SCARAB].otyp = randartamuletX();
	artilist[ART_CURSING_CHARM].otyp = randartamuletX();
	artilist[ART_CURSING_PENDANT].otyp = randartamuletX();
	artilist[ART_TWIN_EDGE].otyp = randartamuletX();
	artilist[ART_UNKNOWN_SHELL].otyp = randartamuletX();
	artilist[ART_CURSE_THE_TIME_SHIFT].otyp = randartamuletX();
	artilist[ART_YOUR_LUCKY_DAY].otyp = randartwandX();
	artilist[ART_DIFFUSION_WAVE].otyp = randartwandX();
	artilist[ART_FULLY_THE_LONG_PENIS].otyp = randartwandX();
	artilist[ART_WORLD_OF_COQ].otyp = randartwandX();
	artilist[ART_GIVE_IT_ME_YOUR_WILL].otyp = randartimplantX();
	artilist[ART_CHOOSE_EMATISCRACE_AND_ELE].otyp = randartimplantX();
	artilist[ART_ND_D___N_NDMNN_ND___NDMN_N].otyp = randartimplantX();
	artilist[ART_WHOOSHZAP].otyp = randartwandX();
	artilist[ART_CLOUDYBAND].otyp = randartshirtX();
	artilist[ART_UNDERWEAR_OF_CARMEN_ELEKTR].otyp = randartshirtX();
	artilist[ART_STOCKTON_BRAND].otyp = randartshirtX();
	artilist[ART_DAMAGO_KLARA].otyp = randartshirtX();
	artilist[ART_GUAH_AVERT_SUEUE].otyp = randartshirtX();
	artilist[ART_JEDE_SIZE_HIZE].otyp = randartshirtX();
	artilist[ART_CRIMSON_PLATE].otyp = randartshirtX();
	artilist[ART_LISE_S_UNDERWEAR].otyp = randartshirtX();
	artilist[ART_FIRST_THERE_WE_WERE].otyp = randartshirtX();
	artilist[ART_MENSTRUATION_HURTS].otyp = randartshirtX();
	artilist[ART_NOW_YOU_MADE_HER_SAD].otyp = randartshirtX();
	artilist[ART_HA_HA_HA_HA___].otyp = randartshirtX();
	artilist[ART_GREENTOP].otyp = randartshirtX();
	artilist[ART_ZANTETSU].otyp = randartmeleeweaponX();
	artilist[ART_NADJA_S_SILENCE].otyp = randartmeleeweaponX();
	artilist[ART_A_SWORD_NAMED_SWORD].otyp = randartmeleeweaponX();
	artilist[ART_HERITAGE_IGNORER].otyp = randartmeleeweaponX();
	artilist[ART_MIMICBANE].otyp = randartmeleeweaponX();
	artilist[ART_HAHAHAHAHAHAHAAAAAAAAAAAA].otyp = randartmeleeweaponX();
	artilist[ART_POISON_PEN_LETTER].otyp = randartmeleeweaponX();
	artilist[ART_SUNALI_S_SUMMONING_STORM].otyp = randartbootsX();
	artilist[ART_LIGHT_DAL_I_THALION].otyp = randartbootsX();
	artilist[ART_FILTHY_PRESS].otyp = randartlauncherX();
	artilist[ART_MUB_PUH_MUB_DIT_DIT].otyp = randartmeleeweaponX();
	artilist[ART_DONNNNNNNNNNNNG].otyp = randartmeleeweaponX();
	artilist[ART_PROVOCATEUR].otyp = randartmeleeweaponX();
	artilist[ART_FOEOEOEOEOEOEOE].otyp = randartlauncherX();
	artilist[ART_NEVER_WILL_THIS_BE_USEFUL].otyp = randartmeleeweaponX();
	artilist[ART_QUARRY].otyp = randartsuitX();
	artilist[ART_KUSE_MUSE].otyp = randartsuitX();
	artilist[ART_NOTHING_BUT_FILLER].otyp = randartsuitX();
	artilist[ART_CONNY_S_COMBAT_COAT].otyp = randartcloakX();
	artilist[ART_ACIDSHOCK_CASTLECRUSHER].otyp = randartcloakX();
	artilist[ART_LAURA_S_SWIMSUIT].otyp = randartcloakX();
	artilist[ART_PROTECT_WHAT_CANNOT_BE_PRO].otyp = randartcloakX();
	artilist[ART_DOEDOEDOEDOEDOEDOEDOE_TEST].otyp = randartcloakX();
	artilist[ART_GIRLFUL_FARTING_NOISES].otyp = randarthelmX();
	artilist[ART_GODOT_S_INFRARED_MASK].otyp = randarthelmX();
	artilist[ART_YOU_SEE_HERE_AN_ARTIFACT].otyp = randarthelmX();
	artilist[ART_NUMB_OR_MAYBE].otyp = randartglovesX();
	artilist[ART_GLOVES_OF_VESDA].otyp = randartglovesX();
	artilist[ART_DEAD_SLAM_THE_TIME_SHUT].otyp = randartglovesX();
	artilist[ART_ANASTASIA_S_UNEXPECTED_ABI].otyp = randartbootsX();
	artilist[ART_FORMO____].otyp = randartbootsX();
	artilist[ART_ELIANE_S_SHIN_SMASH].otyp = randartbootsX();
	artilist[ART_MYSTERIOUS_MAGIC].otyp = randartamuletX();
	artilist[ART_KUNO_S_TRANSCEIVER].otyp = randartamuletX();
	artilist[ART_BAKURETU_KEN].otyp = randartamuletX();
	artilist[ART_BANGCOCK].otyp = randartlauncherX();
	artilist[ART_RNG_S_COMPLETION].otyp = randartsuitX();
	artilist[ART_WEGEO_ACQUA_DE_EISU_FORTE].otyp = randartsuitX();
	artilist[ART_RNG_S_BEAUTY].otyp = randartbootsX();
	artilist[ART_RNG_S_SAFEGUARD].otyp = randartshieldX();
	artilist[ART_CREMATED].otyp = randartshieldX();
	artilist[ART_BLACK_DARKNESS].otyp = randartamuletX();
	artilist[ART_FLEECY_GREEN].otyp = randartamuletX();
	artilist[ART_PEEK].otyp = randartmeleeweaponX();
	artilist[ART_TAILCUTTER].otyp = randartmeleeweaponX();
	artilist[ART_MULTIPOT].otyp = randartpotionX();
	artilist[ART_ALCHEM_LOAD].otyp = randartpotionX();
	artilist[ART_JOHN_CALEB_S_INGENIOSITY].otyp = randartpotionX();
	artilist[ART_WONDER_WATERING_PLACE].otyp = randartpotionX();
	artilist[ART_ULTRALASER].otyp = randartscrollX();
	artilist[ART_SCRIBBELN].otyp = randartscrollX();
	artilist[ART_SECRET_RECIPE].otyp = randartscrollX();
	artilist[ART_MAPS_TO_PLAY].otyp = randartscrollX();
	artilist[ART_DESIGN_YOUR_OWN].otyp = randartscrollX();
	artilist[ART_HEAVY_HEAVY_BABE].otyp = randartballX();
	artilist[ART_KLONG_RIGHT].otyp = randartballX();
	artilist[ART_GORMALER].otyp = randartballX();
	artilist[ART_SIYID].otyp = randartchainX();
	artilist[ART_AXELLE_S_CHAIN].otyp = randartchainX();
	artilist[ART_JIN_GANG_ZUO].otyp = randartchainX();
	artilist[ART_HAMSTRUNG_FOUR_SURE].otyp = randartchainX();
	artilist[ART_RACE_ALONG_THE_HIGHWAY].otyp = randartchainX();
	artilist[ART_PAWNERMASTER].otyp = randartgemX();
	artilist[ART_SHINING_ROCK].otyp = randartgemX();
	artilist[ART_ONE_TO_DAMAGE].otyp = randartgemX();
	artilist[ART_FLAMBLOW].otyp = randartgemX();
	artilist[ART_SLOW_CHILL].otyp = randartgemX();
	artilist[ART_DISSOLVE_STYLE].otyp = randartgemX();
	artilist[ART_LITHBANE].otyp = randartgemX();
	artilist[ART_SNIPOBLOW].otyp = randartgemX();
	artilist[ART_DRAIN_BRAND].otyp = randartgemX();
	artilist[ART_GERNIT_H].otyp = randartgemX();
	artilist[ART_TSCHENEREYT_DA_SCHAINYS].otyp = randartgemX();
	artilist[ART_SOME_SINISTER_DIFFICULTY].otyp = randartgemX();
	artilist[ART_SYLVIE_S_INADVERTENT_GLITC].otyp = randartgemX();
	artilist[ART_WELL_MIXED].otyp = randartgemX();
	artilist[ART_LESSER_MIX].otyp = randartgemX();
	artilist[ART_AMMOFORM].otyp = randartgemX();
	artilist[ART_GANTULETS_OF_MISPEALING].otyp = randartglovesX();
	artilist[ART_SECRET_BOOK_OF_VENOM].otyp = randartspellbookX();
	artilist[ART_W_W_W_W_W_W_W_W_W_W_W_].otyp = randartspellbookX();
	artilist[ART_ENCYCLOPEDIA_GALACTICA].otyp = randartspellbookX();
	artilist[ART_HENRIETTENFORCE].otyp = randartlightsaberX();
	artilist[ART_SUCKSTRIKE].otyp = randartlightsaberX();
	artilist[ART_RISE_OF_VENTRESS].otyp = randartlightsaberX();
	artilist[ART_DESANN_S_WRATH].otyp = randartlightsaberX();
	artilist[ART_DONGOR].otyp = randartvenomX();
	artilist[ART_STAB_ALL_OVER].otyp = randartunihornX();
	artilist[ART_UNICR_N].otyp = randartunihornX();
	artilist[ART_HOL_ON_MAN].otyp = randartvenomX();
	artilist[ART_CHOCKERSHOCKER].otyp = randartpolearmX();
	artilist[ART_POWLBOWL].otyp = randartpolearmX();
	artilist[ART_CAT_S_TAIL].otyp = randartpolearmX();
	artilist[ART_POWER_POLE].otyp = randartpolearmX();
	artilist[ART_BALANCE_PSEUDOSHIELD].otyp = randartquarterstaffX();
	artilist[ART_STAFF_OF_ROT].otyp = randartquarterstaffX();
	artilist[ART_MAGIHEX].otyp = randartquarterstaffX();
	artilist[ART_STAFF_OF_THE_ARCHMAGIGI].otyp = randartquarterstaffX();
	artilist[ART_BLU_TOE].otyp = randartorbX();
	artilist[ART_GIGANTIC_SUN].otyp = randartorbX();
	artilist[ART_POSSO_CONTINUARE_LATERALE].otyp = randartorbX();
	artilist[ART_SCHWI_SCHWI].otyp = randartorbX();
	artilist[ART_MR__AHLBLOW_S_SIGNAGE].otyp = randartorbX();
	artilist[ART_UNSTOPPABLE].otyp = randartcrossbowX();
	artilist[ART_P_U_E_U_U_U].otyp = randartcrossbowX();
	artilist[ART_EVERCONSUMING_HELLFIRE].otyp = randartcrossbowX();
	artilist[ART_HEAVY_CROSSBOW_OF_ETERNITY].otyp = randartcrossbowX();
	artilist[ART_CROSSBOW_OF_THE_GNOLL_LORD].otyp = randartcrossbowX();
	artilist[ART_HOWLING_FLAIL].otyp = randartflailX();
	artilist[ART_WARBOEMMEN].otyp = randartmaceX();
	artilist[ART_CLOPPING_RHYTHM].otyp = randartmaceX();
	artilist[ART_MACE_OF_ORCUS].otyp = randartmaceX();
	artilist[ART_MACE_OF_THE_EVANGELIST].otyp = randartmaceX();
	artilist[ART_UNWIELDYTINE].otyp = randarttridentX();
	artilist[ART_ANIMO_EATER].otyp = randarttridentX();
	artilist[ART_THUNDERDOME_BAR].otyp = randarttridentX();
	artilist[ART_LOGGERS_S_OVERKILL].otyp = randarttridentX();
	artilist[ART_POSEIDON_S_TRIDENT].otyp = randarttridentX();
	artilist[ART_TURVANG_S_THUNDER].otyp = randarthammerX();
	artilist[ART_DREMER_HAMMER].otyp = randarthammerX();
	artilist[ART_LERYN_S_HAMMER].otyp = randarthammerX();
	artilist[ART_GAIA_HAMMER].otyp = randarthammerX();
	artilist[ART_FORGE_HAMMER_OF_THE_ARTIFI].otyp = randarthammerX();
	artilist[ART_HAVING_HAMMA].otyp = randarthammerX();
	artilist[ART_SLAM_SHUT_AND_BE_DONE].otyp = randarthammerX();
	artilist[ART_OGRE_POWER].otyp = randarthammerX();
	artilist[ART_MORTALITY_DIAL].otyp = randartmaceX();
	artilist[ART_ARK_OF_THE_COVENANT].otyp = randartpickaxeX();
	artilist[ART_MFFAP].otyp = randartpickaxeX();
	artilist[ART_NOTHING_FOR_IT].otyp = randartpickaxeX();
	artilist[ART_REPAIR_YOUR_BRAIN].otyp = randartpickaxeX();
	artilist[ART_FAMOUS_LANCE].otyp = randartlanceX();
	artilist[ART_HOLY_RANCE].otyp = randartlanceX();
	artilist[ART_SERPENT_RING_OF_SET].otyp = randartringX();
	artilist[ART_TRUE_SPEED_RING].otyp = randartringX();
	artilist[ART_HOLY_GRAIL].otyp = randartquarterstaffX();
	artilist[ART_FEEBILITY].otyp = randartflailX();
	artilist[ART_LIBRA_OF_JUSTICE].otyp = randartflailX();
	artilist[ART_TENRAI].otyp = randartspearX();
	artilist[ART_SYLVIE_S_EASY_MODE].otyp = randartspearX();
	artilist[ART_QUIXOTIC_SPIRIT].otyp = randartlanceX();
	artilist[ART_BANGSPRANG].otyp = randartclubX();
	artilist[ART_GODAWFUL_ENCHANTMENT].otyp = randartclubX();
	artilist[ART_LOG_OF_THE_CURATOR].otyp = randartclubX();
	artilist[ART_FULLY_ON_IT].otyp = randartclubX();
	artilist[ART_PULVERIZE_EM].otyp = randartclubX();
	artilist[ART_AQUARHAPSODY].otyp = randartbowX();
	artilist[ART_FIRE_SOUL].otyp = randartshortswordX();
	artilist[ART_DIABLO_S_LBOD].otyp = randartshortswordX();
	artilist[ART_TERROR_DROP].otyp = randartshortswordX();
	artilist[ART_DAEFAROTH].otyp = randartdaggerX();
	artilist[ART_DAGGER_SURROUNDED_BY_WIND].otyp = randartdaggerX();
	artilist[ART_THIN_DAGGER].otyp = randartdaggerX();
	artilist[ART_FERRUM_D].otyp = randartdaggerX();
	artilist[ART_EN_GARDE____TOUCHE_].otyp = randartdaggerX();
	artilist[ART_GEB_ME_ALL_YOUR_MONEY].otyp = randartdaggerX();
	artilist[ART_NOCLAF].otyp = randartscimitarX();
	artilist[ART_BETTER_HALF_MOON].otyp = randartscimitarX();
	artilist[ART_BLUE_CORSAR_SWIMMING].otyp = randartscimitarX();
	artilist[ART_FONLAUSCHI].otyp = randartpolearmX();
	artilist[ART_RANKIS].otyp = randartpolearmX();
	artilist[ART_TREVER_POLE].otyp = randartpolearmX();
	artilist[ART_SOUL_REAPER].otyp = randartpolearmX();
	artilist[ART_DOOMSDAY_HALBERD].otyp = randartpolearmX();
	artilist[ART_VOID_SCYTHE].otyp = randartpolearmX();
	artilist[ART_AVAL_N].otyp = randartscimitarX();
	artilist[ART_EUTATS_ENOTS].otyp = randartaxeX();
	artilist[ART_TREVER_AXE].otyp = randartaxeX();
	artilist[ART_AXE_OF_DESTRUCTION].otyp = randartaxeX();
	artilist[ART_FOREST_FIRE].otyp = randartaxeX();
	artilist[ART_FUNE_NO_IKARI].otyp = randartaxeX();
	artilist[ART_BRAINSTORM].otyp = randartflailX();
	artilist[ART_NO_MOON_AT_ALL].otyp = randartflailX();
	artilist[ART_POLARIS].otyp = randartmorningstarX();
	artilist[ART_HAXORTROLL].otyp = randartmorningstarX();
	artilist[ART_WEE_HOUR_EFFECT].otyp = randartmorningstarX();
	artilist[ART_SONICBOOM_BABY__LET_S_DO_T].otyp = randartmorningstarX();
	artilist[ART_GO_FULLY_OFF].otyp = randartmorningstarX();
	artilist[ART_FLAMESNIPER].otyp = randartbowX();
	artilist[ART_SHAKING_BOW].otyp = randartbowX();
	artilist[ART_BOW_SURROUNDED_BY_WIND].otyp = randartbowX();
	artilist[ART_THUNDERBIRD].otyp = randartboomerangX();
	artilist[ART_STELLARIS_MATERIA].otyp = randartshortswordX();
	artilist[ART_ATLACH_NACHA].otyp = randartscimitarX();
	artilist[ART_KEMONONOYARI].otyp = randartspearX();
	artilist[ART_MONS_INFERNALIS_X_].otyp = randartspearX();
	artilist[ART_NIUR_KRAD].otyp = randartpolearmX();
	artilist[ART_ARABELLA_S_LEVERAGE].otyp = randartpolearmX();
	artilist[ART_ARM_OF_OLYMPIA].otyp = randartspearX();
	artilist[ART_KAZAANA].otyp = randartglovesX();
	artilist[ART_GAUNTLETS_OF_THE_HEALING_H].otyp = randartglovesX();
	artilist[ART_GAUNTLETS_OF_THE_BERSERKER].otyp = randartglovesX();
	artilist[ART_UNKNOWINGNESS_AS_A_WEAPON].otyp = randartglovesX();
	artilist[ART_GIANTCRUSHER].otyp = randartlongswordX();
	artilist[ART_VIOLENT_SKULL_SWORD].otyp = randartlongswordX();
	artilist[ART_MOST_IS_NOT_A_GOOD_TERM].otyp = randartlongswordX();
	artilist[ART_SWORD_THAT_ENDS_ALL].otyp = randartlongswordX();
	artilist[ART_PURE_BLACK_DIABLO].otyp = randartlongswordX();
	artilist[ART_LONG_SWORD_OF_ETERNITY].otyp = randartlongswordX();
	artilist[ART_HOLY_MOONLIGHT_SWORD].otyp = randartlongswordX();
	artilist[ART_GAUGE_REDUCE].otyp = randartlongswordX();
	artilist[ART_GLAMDRING__CHINESE_BOOTLEG].otyp = randartlongswordX();
	artilist[ART_M__M__M_].otyp = randartpaddleX();
	artilist[ART_ASS_ASS_IN_ASS].otyp = randartclawX();
	artilist[ART_VILEA_S_SECRET].otyp = randartclawX();
	artilist[ART_SUPERSTAB].otyp = randartclawX();
	artilist[ART_VORPAL_RULER].otyp = randartsaberX();
	artilist[ART_MI_BOMBO].otyp = randartsaberX();
	artilist[ART_GUROSHIVETU_].otyp = randartsaberX();
	artilist[ART_VENERATION_SABRE].otyp = randartsaberX();
	artilist[ART_BLOOD_SMEARED_SAW].otyp = randartgrinderX();
	artilist[ART_NAIL_IMPACT].otyp = randartknucklesX();
	artilist[ART_SIGMUND_S_SMALL_LOAD].otyp = randartcrossbowboltX();
	artilist[ART_FLAI_AWEI].otyp = randartarrowX();
	artilist[ART_CREAMRES].otyp = randartslingX();
	artilist[ART_FLIUFLIUFLIUUUUUUU_].otyp = randartdartX();
	artilist[ART_FLIUFLIUFLIUFLIUFLIUUUUU_].otyp = randartdartX();
	artilist[ART_GOLDEN_SPIRIT_GEL].otyp = randartdartX();
	artilist[ART_DART_OF_THE_ASSASSIN].otyp = randartdartX();
	artilist[ART_CAPAUER].otyp = randartshurikenX();
	artilist[ART_ETERNALE_DELAY].otyp = randartmattockX();
	artilist[ART_TWISTED_TURN].otyp = randartknifeX();
	artilist[ART_UNFAIR_SHEARS_OF_THE_PROST].otyp = randartknifeX();
	artilist[ART_SUPERDRAGONBANE].otyp = randartbroadswordX();
	artilist[ART_BROADWPN_HEAD].otyp = randartbroadswordX();
	artilist[ART_MCCAULEY_S_INTELLIGENCE].otyp = randartbroadswordX();
	artilist[ART_NARROWNESSCAPE].otyp = randartshortswordX();
	artilist[ART_MCCAULEY_S_ARGUMENT].otyp = randartshortswordX();
	artilist[ART_SWORD_OF_THE_KLEPTOMANIAC].otyp = randartshortswordX();
	artilist[ART_ASHIKAGA_S_REVENGE].otyp = randarttwohandedswordX();
	artilist[ART_DEATH_MAW].otyp = randarttwohandedswordX();
	artilist[ART_TWO_EDGED_GREAT_SWORD].otyp = randarttwohandedswordX();
	artilist[ART_DARK_CLAYMORE].otyp = randarttwohandedswordX();
	artilist[ART_TSCHAPSNAP].otyp = randartwhipX();
	artilist[ART_FRANZISKA_S_COMPENSATOR].otyp = randartwhipX();
	artilist[ART_MAGYAR_IDEA].otyp = randartwhipX();
	artilist[ART_TRUSTY_ADVENTURER_S_WHIP].otyp = randartwhipX();
	artilist[ART_NEEDLESSLY_MEAN].otyp = randartwhipX();
	artilist[ART_MOUNT_BOND].otyp = randartsaddleX();
	artilist[ART_ALIGNMENT_GOLDEN].otyp = randartsaddleX();
	artilist[ART_KERSIE_PERSIE].otyp = randartsaddleX();
	artilist[ART_MILAGROS_CURVE].otyp = randartsaddleX();
	artilist[ART_WI_O_WI_O_WACKIWE_].otyp = randartsaddleX();
	artilist[ART_KERSTIN_S_CLEARSOUND].otyp = randartsaddleX();
	artilist[ART_SADDLE_OF_BRYNHILDR].otyp = randartsaddleX();
	artilist[ART_ANNOYING_PET_MONITOR].otyp = randartleashX();
	artilist[ART_STEFAN_S_ETERNAL_GRIN].otyp = randartleashX();
	artilist[ART_INTERMINABLE_DILEMMA].otyp = randartleashX();
	artilist[ART_MELANIE_S_SNYFFYSOUND].otyp = randartleashX();
	artilist[ART_DALETO].otyp = randartelementhornX();
	artilist[ART_SPILBOMATE].otyp = randartelementhornX();
	artilist[ART_MAMA_LAUDA].otyp = randartelementhornX();

	artilist[ART_ELLI_S_PSEUDOBAND_OF_POS].otyp = randartmeleeweaponX();

	artilist[ART_IGTOS_CORP__INC_].attk.adtyp = randartiattacktype();
	artilist[ART_IGTOS_CORP__INC_].attk.damn = rnd(8);
	artilist[ART_IGTOS_CORP__INC_].attk.damd = rnd(8);

	artilist[ART_POSTSCHEME_M].attk.adtyp = randartiattacktype();
	artilist[ART_POSTSCHEME_M].attk.damn = rnd(11);
	artilist[ART_POSTSCHEME_M].attk.damd = rnd(15);

	artilist[ART_SOME_OF_FORM].attk.damd = rnd(20);
	artilist[ART_RONDONOMBO].attk.damd = rnd(31);

	init_appearance_randarts();

}

/* "appearance randarts" are those supposed to have a specific randomized appearance, usually armor pieces, by Amy
 * these will need to be reset if amnesia or appearance shuffling causes the appearances of such items to be re-randomized,
 * otherwise none of them will have the proper random appearance for the rest of the game as soon as one such shuffling
 * incident happens! */
void
init_appearance_randarts()
{

	artilist[ART_HIGHEST_FEELING].otyp = find_appearance_armor(APP_FETISH_HEELS);
	artilist[ART_VORPAL_HEELS].otyp = find_appearance_armor(APP_FETISH_HEELS);
	artilist[ART_LORSKEL_S_INTEGRITY].otyp = find_appearance_armor(APP_LOLITA_BOOTS);

	artilist[ART_TANGO_HEELS].otyp = find_appearance_armor(APP_SEXY_HEELS);
	artilist[ART_BRAVO_HELMET].otyp = find_appearance_armor(APP_MUSICAL_HELMET);
	artilist[ART_PHANTOM_OF_THE_OPERA].otyp = find_appearance_armor(APP_OPERA_CLOAK);
	artilist[ART_HIGH_DESIRE_OF_FATALITY].otyp = find_appearance_armor(APP_EXPLOSIVE_BOOTS);
	artilist[ART_STABILIZER_DETONATION].otyp = find_appearance_armor(APP_EXPLOSIVE_BOOTS);
	artilist[ART_CHOICE_OF_MATTER].otyp = find_appearance_armor(APP_IRREGULAR_BOOTS);
	artilist[ART_MELISSA_S_BEAUTY].otyp = find_appearance_armor(APP_WEDGE_BOOTS);
	artilist[ART_CORINA_S_SNOWY_TREAD].otyp = find_appearance_armor(APP_WINTER_STILETTOS);
	artilist[ART_NUMBER___].otyp = find_appearance_armor(APP_ALUMINIUM_HELMET);
	artilist[ART_HAUNTNIGHT].otyp = find_appearance_armor(APP_GHOSTLY_CLOAK);
	artilist[ART_LORSKEL_S_SPECIAL_PROTECTI].otyp = find_appearance_armor(APP_POLNISH_GLOVES);
	artilist[ART_VULTUREHANDLER].otyp = find_appearance_armor(APP_FALCONRY_GLOVES);
	artilist[ART_MOUNTAIN_FISTS].otyp = find_appearance_armor(APP_FENCING_GLOVES);

	artilist[ART_OFFZEEH_BRUN].otyp = find_appearance_armor(APP_ENARMORING_BOOTS);
	artilist[ART_PORYSTONE].otyp = find_appearance_armor(APP_GEOMETRY_HEELS);
	artilist[ART_MARC_S_SOMEWHAT_EQUIP].otyp = find_appearance_armor(APP_RUSTPRONE_BOOTS);
	artilist[ART_WINGELWINGELWINGEL].otyp = find_appearance_armor(APP_GIRL_BOOTS);
	artilist[ART_ADHS_DIAGNOSIS].otyp = find_appearance_armor(APP_BOY_BOOTS);
	artilist[ART_DON_T_RUN_IN_FEAR].otyp = find_appearance_armor(APP_SUPER_BOOTS);
	artilist[ART_VERY_WARM_TYPE].otyp = find_appearance_armor(APP_WARM_WERDING_BOOTS);
	artilist[ART_ALL_WEATHER_HEELS].otyp = find_appearance_armor(APP_PRINTED_WEDGES);
	artilist[ART_KNOW_THE_RULES].otyp = find_appearance_armor(APP_FLUFFY_BOOTS);
	artilist[ART_ELEFSOH].otyp = find_appearance_armor(APP_GENERIC_HIGH_HEELS);
	artilist[ART_SIGRUN_S_WEDDING_SHOES].otyp = find_appearance_armor(APP_PYRAMIDAL_HEELS);
	artilist[ART_CHLOE_S_EXAGGERATION].otyp = find_appearance_armor(APP_BALL_HEELS);
	artilist[ART_LEGENDARY_JESSICA].otyp = find_appearance_armor(APP_FLATFORM_SANDALS);
	artilist[ART_ROUGHGRAVEL_MASTER].otyp = find_appearance_armor(APP_CROSS_COUNTRY_BOOTS);
	artilist[ART_KUUGRUU__KUUGRUU_].otyp = find_appearance_armor(APP_INDUSTRIAL_BOOTS);
	artilist[ART_TRAIN_HARD_].otyp = find_appearance_armor(APP_CLIMBING_BOOTS);
	artilist[ART_FUNGUS_ERADICATION].otyp = find_appearance_armor(APP_COPPER_STILETTOS);
	artilist[ART_POI_SEN_SUX].otyp = find_appearance_armor(APP_FAILUNCAP_SHOES);
	artilist[ART_DO_NOT_FEAR_DEATH].otyp = find_appearance_armor(APP_SPOOKY_BOOTS);
	artilist[ART_BACKPLAYSHILD].otyp = find_appearance_armor(APP_GENTLE_SNEAKERS);
	artilist[ART_COLDCLINK].otyp = find_appearance_armor(APP_PORCELAIN_SANDALS);
	artilist[ART_WANNA_BE_THE_BEST].otyp = find_appearance_armor(APP_RAINBOW_BOOTS);
	artilist[ART_RIDE_CONTROL].otyp = find_appearance_armor(APP_RIDING_BOOTS);
	artilist[ART_TURBOSHRINE].otyp = find_appearance_armor(APP_GENTLE_BOOTS);
	artilist[ART_TOAD_S_CONTROL_BUTTON].otyp = find_appearance_armor(APP_BUCKLED_BOOTS);
	artilist[ART_SPRUNGUNG_GAME].otyp = find_appearance_armor(APP_SPIDER_BOOTS);
	artilist[ART_WOOT_WOOT].otyp = find_appearance_armor(APP_BATTLE_BOOTS);
	artilist[ART_TANK_SOLE_PAIR].otyp = find_appearance_armor(APP_PLATFORM_BOOTS);
	artilist[ART_RINGFIGHTER_S_GUARD].otyp = find_appearance_armor(APP_COMBAT_BOOTS);
	artilist[ART_STRONGEST_STOMP].otyp = find_appearance_armor(APP_JUNGLE_BOOTS);
	artilist[ART_NOSE_FINDER].otyp = find_appearance_armor(APP_BRAND_NEW_GLOVES);
	artilist[ART_POWERORB_BOOSTING].otyp = find_appearance_armor(APP_SILK_FINGERLINGS);
	artilist[ART_FAILMASTER_S_BOREDOM].otyp = find_appearance_armor(APP_FAILUNCAP_GLOVES);
	artilist[ART_FILLGERS_OF_ARCANE].otyp = find_appearance_armor(APP_OCCULTISM_GLOVES);
	artilist[ART_NOTHAL_SMILEY].otyp = find_appearance_armor(APP_TECHNICAL_HELMET);
	artilist[ART_EKOLOT_L].otyp = find_appearance_armor(APP_FREQUENT_HELMET);
	artilist[ART_LIGHTSPYGEL].otyp = find_appearance_armor(APP_MIRRORED_GLOVES);
	artilist[ART_GAMBLEGAMBLEGAMBLEGAMBLE_D].otyp = find_appearance_armor(APP_GAMBLING_GLOVES);
	artilist[ART_JUSTKIT_PART].otyp = find_appearance_armor(APP_SELF_TYPE_HELMET);
	artilist[ART_LADDERSORRY_TEARS].otyp = find_appearance_armor(APP_WEEPING_HELMET);
	artilist[ART_GAME_IS_NOW_FULL_OF_BUGS].otyp = find_appearance_armor(APP_BLUY_HELMET);
	artilist[ART_ENWAHSTER].otyp = find_appearance_armor(APP_FAILUNCAP_HELMET);
	artilist[ART_DEEPERBREATH].otyp = find_appearance_armor(APP_NARROW_HELMET);
	artilist[ART_SEENBC].otyp = find_appearance_armor(APP_KNOWLEDGEABLE_HELMET);
	artilist[ART_MORE_RESISTANT_TO_DRAIN_LI].otyp = find_appearance_armor(APP_RNG_HELMET);
	artilist[ART_GHOSTER_VISOR].otyp = find_appearance_armor(APP_VISORED_HELMET);
	artilist[ART_SAMIRA_S_EXPRESSION].otyp = find_appearance_armor(APP_MASKED_HELMET);
	artilist[ART_CONTROGLARE].otyp = find_appearance_armor(APP_ORANGE_VISORED_HELMET);
	artilist[ART_SONG_REMEMBERANCE].otyp = find_appearance_armor(APP_RADIO_HELMET);
	artilist[ART_NATALIA_S_PROTECTOR_POWER].otyp = find_appearance_armor(APP_RIFLING_POWER_CLOAK);
	artilist[ART_KLAUUNG].otyp = find_appearance_armor(APP_FAILUNCAP_CLOAK);
	artilist[ART_X__TOKEN].otyp = find_appearance_armor(APP_ENCHANTMENT_CLOAK);
	artilist[ART_HANNAH_S_INNOCENCE].otyp = find_appearance_armor(APP_CUDDLE_BOOTS);
	artilist[ART_PANZER_MANTLE].otyp = find_appearance_armor(APP_KEVLAR_CLOAK);
	artilist[ART_HUNTING_TIME_HINT].otyp = find_appearance_armor(APP_HUNGRY_CLOAK);
	artilist[ART_LIFEHOLD_VALUE].otyp = find_appearance_armor(APP_SCIENCE_CLOAK);
	artilist[ART_SEE_THE_MONO_WORLD].otyp = find_appearance_armor(APP_COLORFADE_CLOAK);
	artilist[ART_SVEN_S_LAUGHING].otyp = find_appearance_armor(APP_SLOWING_GOWN);
	artilist[ART_PIERCELIGHT].otyp = find_appearance_armor(APP_HEARING_CLOAK);
	artilist[ART_WINDER_WANDER].otyp = find_appearance_armor(APP_ROADMAP_CLOAK);
	artilist[ART_CURIE_S_WHOLE_LIFE].otyp = find_appearance_armor(APP_CYANISM_CLOAK);
	artilist[ART_IS_THE_NOT_SO_VERY_MYSTERI].otyp = find_appearance_armor(APP_SHROUDED_CLOAK);
	artilist[ART_ADRIA_S_MIMICKING].otyp = find_appearance_armor(APP_SHROUDED_CLOAK);
	artilist[ART_INVISOGOWN].otyp = find_appearance_armor(APP_MYSTERIOUS_CLOAK);
	artilist[ART_GRAY_DOESN_T_CHANGE_ANYMOR].otyp = find_appearance_armor(APP_STRAITJACKET_CLOAK);
	artilist[ART_HARD_CHEST_GRIN].otyp = find_appearance_armor(APP_ANGELIC_CLOAK);
	artilist[ART_EARRING_STOLEN].otyp = find_appearance_armor(APP_CHANGING_CLOAK);
	artilist[ART_CHARGEUP_CELL].otyp = find_appearance_armor(APP_ENERGIZER_CLOAK);
	artilist[ART_BLOND_ANTICLICHE].otyp = find_appearance_armor(APP_ELECTROSTATIC_CLOAK);
	artilist[ART_ANTIBLACK_AURA].otyp = find_appearance_armor(APP_PINK_CLOAK);
	artilist[ART_DISS_PLACE].otyp = find_appearance_armor(APP_GRASS_CLOAK);
	artilist[ART_STEAD_FAST].otyp = find_appearance_armor(APP_GRAVITY_CLOAK);
	artilist[ART_MARC_S_MANAFILL].otyp = find_appearance_armor(APP_GEEK_CLOAK);
	artilist[ART_SOMEDAY_S_USENESS].otyp = find_appearance_armor(APP_WITHERED_CLOAK);
	artilist[ART_MERRY_S_HELP].otyp = find_appearance_armor(APP_IGNORANT_CLOAK);
	artilist[ART_ARABELLA_S_SAFETY_EQUIPMEN].otyp = find_appearance_armor(APP_FLEECY_COLORED_CLOAK);
	artilist[ART_EXTRASHOCK].otyp = find_appearance_armor(APP_FLASH_CLOAK);
	artilist[ART_SETH_S_FLYING_CAPE].otyp = find_appearance_armor(APP_BOXING_GOWN);
	artilist[ART_MANTLE_OF_CONFLICT].otyp = find_appearance_armor(APP_IRRADIATION_CLOAK);

	artilist[ART_READY_TO_GO].otyp = find_appearance_armor(APP_STRAP_ON_STILETTOS);
	artilist[ART_STORMING_FISTS].otyp = find_appearance_armor(APP_CRITICAL_GLOVES);
	artilist[ART_ZERO_SUGAR].otyp = find_appearance_armor(APP_NAMED_BOOTS);
	artilist[ART_JUEN_S_ROLLOVER].otyp = find_appearance_armor(APP_ROLLER_BOOTS);
	artilist[ART_ASTER_IX_BOOKLET].otyp = find_appearance_armor(APP_ROMAN_SANDALS);
	artilist[ART_MARIA_S_FLEECLE_FLOPS].otyp = find_appearance_armor(APP_FLIPFLOPS);
	artilist[ART_ANASTASIA_S_PLAYTIME].otyp = find_appearance_armor(APP_HEAP_OF_SHIT_BOOTS);
	artilist[ART_LE_MOUVEMENT_DE_LA_BOUCHE_].otyp = find_appearance_armor(APP_BISE_GLOVES);
	artilist[ART_NIA_S_NEAR_MISS].otyp = find_appearance_armor(APP_SUREFIRE_GLOVES);
	artilist[ART_NINA_S_NONCOOPERATION].otyp = find_appearance_armor(APP_CLUNKY_HEELS);
	artilist[ART_UP_UP_UP_AD_NAUSEAM].otyp = find_appearance_armor(APP_INVERSE_GLOVES);
	artilist[ART_COUNT_DOWN_FROM___].otyp = find_appearance_armor(APP_LESS_HELMET);
	artilist[ART_LEHOBAUM].otyp = find_appearance_armor(APP_THINKING_HELMET);
	artilist[ART_ALEJANDRA_S_EDUCATION].otyp = find_appearance_armor(APP_STRIP_BANDANA);
	artilist[ART_SHIT_].otyp = find_appearance_armor(APP_FILTERED_HELMET);
	artilist[ART_ORNA_S_DOUBLE].otyp = find_appearance_armor(APP_DIFFERENT_CLOAK);
	artilist[ART_DRIVECHAIR_OF_ETERNITY].otyp = find_appearance_armor(APP_UP_DOWN_CLOAK);
	artilist[ART_TOLLEGAL_WRIGHT].otyp = find_appearance_armor(APP_RUNIC_GLOVES);
	artilist[ART_ENA_WUSELEY].otyp = find_appearance_armor(APP_FUR_BOOTS);
	artilist[ART_GERMAN_CHANCELLOR_SAYS_].otyp = find_appearance_armor(APP_POLITICIAN_CLOAK);
	artilist[ART_TECH_OF_X].otyp = find_appearance_armor(APP_LATEX_GLOVES);
	artilist[ART_ROBBERY_GONE_RIGHT].otyp = find_appearance_armor(APP_POLNISH_GLOVES);
	artilist[ART_JOSEFINE_S_EVILNESS].otyp = find_appearance_armor(APP_VELCRO_BOOTS);
	artilist[ART_WHINY_MARY].otyp = find_appearance_armor(APP_CLUMSY_GLOVES);
	artilist[ART_WARP_SPEED].otyp = find_appearance_armor(APP_FIN_BOOTS);
	artilist[ART_LOIS_S_CHILL].otyp = find_appearance_armor(APP_WINTER_BOOTS);
	artilist[ART_ISHITA_S_OVERWHELMING].otyp = find_appearance_armor(APP_PETRIFIED_CLOAK);
	artilist[ART_PECTORAL_HEEL].otyp = find_appearance_armor(APP_FIN_BOOTS);
	artilist[ART_GRENEUVENIA_S_HUG].otyp = find_appearance_armor(APP_PROFILED_BOOTS);
	artilist[ART_SHELLY].otyp = find_appearance_armor(APP_VOID_CLOAK);
	artilist[ART_SPREAD_YOUR_LEGS_WIDE].otyp = find_appearance_armor(APP_GREY_SHADED_GLOVES);
	artilist[ART_GREEB].otyp = find_appearance_armor(APP_WEEB_CLOAK);
	artilist[ART_PRINCE_OF_PERSIA].otyp = find_appearance_armor(APP_PERSIAN_BOOTS);
	artilist[ART_SHE_S_NOT_FORGOTTEN].otyp = find_appearance_armor(APP_PARTICULARLY_TERRIBLE_BOOTS);
	artilist[ART_ANASTASIA_S_PLAYFULNESS].otyp = find_appearance_armor(APP_HUGGING_BOOTS);
	artilist[ART_INA_S_TEARS].otyp = find_appearance_armor(APP_HUGGING_BOOTS);
	artilist[ART_FRIEDERIKE_S_GANG_ACCEPTAN].otyp = find_appearance_armor(APP_HUGGING_BOOTS);
	artilist[ART_KATIE_MELUA_S_FEMALE_WEAPO].otyp = find_appearance_armor(APP_FLEECY_BOOTS);
	artilist[ART_LISSIE_S_SHEAGENTUR].otyp = find_appearance_armor(APP_FLEECY_BOOTS);
	artilist[ART_COCKUETRY].otyp = find_appearance_armor(APP_FINGERLESS_GLOVES);
	artilist[ART_PERCENTIOEOEPSPERCENTD_THI].otyp = find_appearance_armor(APP_MANTLE_OF_COAT);
	artilist[ART_PEEPING_GROOVE].otyp = find_appearance_armor(APP_FATAL_GLOVES);
	artilist[ART_TURN_INTO_THE_NORM].otyp = find_appearance_armor(APP_LEATHER_GLOVES);
	artilist[ART_RARE_ASIAN_LADY].otyp = find_appearance_armor(APP_BEAUTIFUL_HEELS);
	artilist[ART_JANA_S_FAIRNESS_CUP].otyp = find_appearance_armor(APP_HOMICIDAL_CLOAK);
	artilist[ART_OUT_OF_TIME].otyp = find_appearance_armor(APP_CASTLEVANIA_BOOTS);
	artilist[ART_DISINT_BEAM].otyp = find_appearance_armor(APP_LEAD_HELMET);
	artilist[ART_COMMANDER_S_RECIPIENT].otyp = find_appearance_armor(APP_RUMBLE_BOOTS);
	artilist[ART_TEAM_BRIDE].otyp = find_appearance_armor(APP_PURE_CLOAK);
	artilist[ART_KATHERINE_S_BEACHWEAR].otyp = find_appearance_armor(APP_TANKINI);
	artilist[ART_PALEOLITHIC_ELBOW_CONTRACT].otyp = find_appearance_armor(APP_GREEK_CLOAK);
	artilist[ART_FEATHER_LIGHT].otyp = find_appearance_armor(APP_FLIER_CLOAK);
	artilist[ART_NUCLEAR_BOMB].otyp = find_appearance_armor(APP_CELTIC_HELMET);
	artilist[ART_BABY_JOYN_ME_IN_THERE].otyp = find_appearance_armor(APP_NETRADIATION_HELMET);
	artilist[ART_DOUBLE_ARROW_NOSE].otyp = find_appearance_armor(APP_JARRING_CLOAK);
	artilist[ART_MESSEN_PLES].otyp = find_appearance_armor(APP_DEEP_CLOAK);
	artilist[ART_DOGGERSEE].otyp = find_appearance_armor(APP_DOGBONE_HELMET);
	artilist[ART_HABIBA_S_MATRONAGE].otyp = find_appearance_armor(APP_HARDCORE_CLOTH);
	artilist[ART_BEEEEEEEANPOLE].otyp = find_appearance_armor(APP_ENGLISH_GLOVES);
	artilist[ART_LEGMA].otyp = find_appearance_armor(APP_KOREAN_SANDALS);
	artilist[ART_BRITTA_S_MURDER_STORY].otyp = find_appearance_armor(APP_SLING_PUMPS);
	artilist[ART_TERRY_PRATCHETT_S_INGENUIT].otyp = find_appearance_armor(APP_OCTARINE_ROBE);
	artilist[ART_HARDUP].otyp = find_appearance_armor(APP_METAL_FOCUS_ROBE);
	artilist[ART_ANTOCONT].otyp = find_appearance_armor(APP_SUPER_HEAVY_ROBE);
	artilist[ART_SMALLIST].otyp = find_appearance_armor(APP_GROMY_ROBE);
	artilist[ART_MYSTIOSITY].otyp = find_appearance_armor(APP_MAGICPROT_ROBE);
	artilist[ART_TANKSTA_S_SUIT].otyp = find_appearance_armor(APP_ARMORED_ROBE);
	artilist[ART_SATAN_S_REVERENCE].otyp = find_appearance_armor(APP_VANILLIC_ROBE);
	artilist[ART_MOTA_ROLA].otyp = find_appearance_armor(APP_FOCUSED_ROBE);
	artilist[ART_WOOHOO_AMATEURHOUR_].otyp = find_appearance_armor(APP_SUPERFOCUSED_ROBE);
	artilist[ART_IDENTIFYING].otyp = find_appearance_armor(APP_EASY_ID_ROBE);
	artilist[ART_DERANDERGRAAA].otyp = find_appearance_armor(APP_FACELESS_ROBE);
	artilist[ART_ARABELLA_S_SEXY_GIRL_BUTT].otyp = find_appearance_armor(APP_CHINESE_CLOAK);
	artilist[ART_LONG_LASTING_JOY].otyp = find_appearance_armor(APP_POLYFORM_CLOAK);
	artilist[ART_LIGHT_ABSORPTION].otyp = find_appearance_armor(APP_ABSORBING_CLOAK);
	artilist[ART_CATHERINE_S_SEXUALITY].otyp = find_appearance_armor(APP_BIRTHCLOTH);
	artilist[ART_POKEWALKER].otyp = find_appearance_armor(APP_POKE_MONGO_CLOAK);
	artilist[ART_WINDS_OF_CHANGE].otyp = find_appearance_armor(APP_LEVUNTATION_CLOAK);
	artilist[ART_LIGHTSPEED_TRAVEL].otyp = find_appearance_armor(APP_QUICKTRAVEL_CLOAK);
	artilist[ART_T_O_M_E].otyp = find_appearance_armor(APP_ANGBAND_CLOAK);
	artilist[ART_FEMMY_FATALE].otyp = find_appearance_armor(APP_ANOREXIA_CLOAK);
	artilist[ART_ARTIFICIAL_FAKE_DIFFICULTY].otyp = find_appearance_armor(APP_DNETHACK_CLOAK);
	artilist[ART_JUNETHACK______WINNER].otyp = find_appearance_armor(APP_TEAM_SPLAT_CLOAK);
	artilist[ART_YOG_SOTHOTH_HELP_ME].otyp = find_appearance_armor(APP_ELDRITCH_CLOAK);
	artilist[ART_TOMORROW_WENDY_S_CHOICENA].otyp = find_appearance_armor(APP_DEADLY_CLOAK);
	artilist[ART_LUISA_S_IRRESISTIBLE_CHARM].otyp = find_appearance_armor(APP_EROTIC_BOOTS);
	artilist[ART_JANA_S_DECEPTIVE_MASK].otyp = find_appearance_armor(APP_SECRET_HELMET);
	artilist[ART_NOW_IT_BECOMES_DIFFERENT].otyp = find_appearance_armor(APP_DIFFICULT_CLOAK);
	artilist[ART_NATASCHA_S_STROKING_UNITS].otyp = find_appearance_armor(APP_VELVET_GLOVES);
	artilist[ART_SPEAK_TO_OJ].otyp = find_appearance_armor(APP_SPUTA_BOOTS);
	artilist[ART_SUNA_S_CONTROVERSY_MATTER].otyp = find_appearance_armor(APP_STROKING_BOOTS);
	artilist[ART_INGRID_S_SECRETARY_OFFICE].otyp = find_appearance_armor(APP_BONE_HEELS);
	artilist[ART_FOLLOWBSSSSS].otyp = find_appearance_armor(APP_SENSOR_GLOVES);
	artilist[ART_CURVATURE_OF_THE_SET].otyp = find_appearance_armor(APP_POWERSAVE_ROBE);
	artilist[ART_DUE_DUE_DUE_DUE_BRMMMMMMM].otyp = find_appearance_armor(APP_FORMULA_ONE_HELMET);
	artilist[ART_TOILET_NOISES].otyp = find_appearance_armor(APP_EXCREMENT_CLOAK);
	artilist[ART_LINE_CAN_PLAY_BY_YOURSELF].otyp = find_appearance_armor(APP_RACER_GLOVES);
	artilist[ART_TOO_FAST__TOO_FURIOUS].otyp = find_appearance_armor(APP_TURBO_BOOTS);
	artilist[ART_NOUROFIBROMA].otyp = find_appearance_armor(APP_GUILD_CLOAK);
	artilist[ART_MADELINE_S_STUPID_GIRL].otyp = find_appearance_armor(APP_SHITTY_GLOVES);
	artilist[ART_ELARA_S_AGILITY].otyp = find_appearance_armor(APP_DEXTROUS_GLOVES);
	artilist[ART_GET_THE_BUC_K_].otyp = find_appearance_armor(APP_BUCKLOAK);
	artilist[ART_ARVOGENIA_S_BIKER_HEELS].otyp = find_appearance_armor(APP_STONE_CARVED_HEELS);
	artilist[ART_EI_KEN_WOOK_WIF_DIS].otyp = find_appearance_armor(APP_STUPID_STILETTOS);
	artilist[ART_PRECURSOR_TO_THE___].otyp = find_appearance_armor(APP_HOMO_SHOES);
	artilist[ART_HEELMARJI].otyp = find_appearance_armor(APP_DEVIL_LETTUCE_SHOES);
	artilist[ART_SHE_S_STILL_AN_ANASTASIA].otyp = find_appearance_armor(APP_LOAFERS);
	artilist[ART_SING_AND_JULIETTA_S_JOINT_].otyp = find_appearance_armor(APP_ANTISUCK_HELMET);
	artilist[ART_DARKFLECT].otyp = find_appearance_armor(APP_CHESS_BOOTS);
	artilist[ART_ELIZAH_S_SINKER].otyp = find_appearance_armor(APP_OTTING_BOOTS);
	artilist[ART_HANH_S_UNEXPECTED_POWER].otyp = find_appearance_armor(APP_BALLERINAS);
	artilist[ART_MY_DEAR_SLAVE].otyp = find_appearance_armor(APP_PLATEAU_BOOTS);
	artilist[ART_JONACE_S_TALLNESS].otyp = find_appearance_armor(APP_PLATINUM_STILETTOS);
	artilist[ART_ABRASIVE_RUPIKA].otyp = find_appearance_armor(APP_HIGH_IRON_BOOTS);
	artilist[ART_NUDE_PUNAM].otyp = find_appearance_armor(APP_SLEXUAL_CLOAK);
	artilist[ART_EDNA_S_CALM].otyp = find_appearance_armor(APP_GENTLE_CLOAK);
	artilist[ART_DORIKA_S_COLORBLOCK].otyp = find_appearance_armor(APP_SUPER_COMFY_HEELS);
	artilist[ART_ZUNI_S_IRIDESCENCE].otyp = find_appearance_armor(APP_WISHFUL_CLOAK);
	artilist[ART_HOBART_THE_GOLDEN].otyp = find_appearance_armor(APP_DIGGER_GLOVES);
	artilist[ART_KILLCAP].otyp = find_appearance_armor(APP_SWEATY_SHOES);
	artilist[ART_KATHARINA_S_SIGH].otyp = find_appearance_armor(APP_WHITE_BUFFALO_BOOTS);
	artilist[ART_THICK_PLATFORM_CRAZE].otyp = find_appearance_armor(APP_WHITE_BUFFALO_BOOTS);
	artilist[ART_SASSY_JULIA].otyp = find_appearance_armor(APP_SISTER_SHOES);
	artilist[ART_POCAHONTAS_HOME].otyp = find_appearance_armor(APP_SISTER_SHOES);
	artilist[ART_SOFT_ON_THE_CLOUD].otyp = find_appearance_armor(APP_SISTER_SHOES);
	artilist[ART_WIDEFORCE_GRIP].otyp = find_appearance_armor(APP_HOOKED_GLOVES);
	artilist[ART_HEME_FLOW].otyp = find_appearance_armor(APP_BLADED_DISKS);
	artilist[ART_CRUSH_THE_OPPOSITION].otyp = find_appearance_armor(APP_ATLAS_GLOVES);
	artilist[ART_WORLD_S_WEIGHT].otyp = find_appearance_armor(APP_ATLAS_GLOVES);
	artilist[ART_JURE_DE_LO].otyp = find_appearance_armor(APP_SPEEDY_GLOVES);
	artilist[ART_CHEATER_S_PROSPERING].otyp = find_appearance_armor(APP_AIR_CLOAK);
	artilist[ART_EREA_S_HERITAGE].otyp = find_appearance_armor(APP_VINDALE_CLOAK);
	artilist[ART_ALIEN_MINDWAVE].otyp = find_appearance_armor(APP_TT_HELMET);
	artilist[ART_WHO_CAN_DRIVE_BEST_].otyp = find_appearance_armor(APP_BIKER_HELMET);
	artilist[ART_REVELATION____VERSE__].otyp = find_appearance_armor(APP_A_HEELS);
	artilist[ART_GLENCHECK_EATING].otyp = find_appearance_armor(APP_ALLIGATOR_PUMPS);
	artilist[ART_KLOCKING_NOISE].otyp = find_appearance_armor(APP_HAMMER_SHOES);
	artilist[ART_SABRINA_S_FREEDOM].otyp = find_appearance_armor(APP_PLATFORM_FLEECIES);
	artilist[ART_EVIL_HAIRTEAR].otyp = find_appearance_armor(APP_PLATFORM_FLEECIES);
	artilist[ART_SANDRA_S_MEGAPOWER].otyp = find_appearance_armor(APP_RETRACTABLE_BLOCK_HEELS);
	artilist[ART_WELL__MIGHT_AS_WELL_WEAR_T].otyp = find_appearance_armor(APP_INSTAFEMINISM_SHOES);

	artilist[ART_SOFIA_S_CLOAK_OF_THE_MOONL].otyp = find_appearance_armor(APP_VAMPIRIC_CLOAK);
	artilist[ART_LILIANE_S_GLAMOUR_VEIL].otyp = find_appearance_armor(APP_GODLESS_CLOAK);
	artilist[ART_CLARA_S_WINDCLOAK].otyp = find_appearance_armor(APP_CHILLING_CLOAK);
	artilist[ART_VERENA_S_CLOAK_OF_BLOOMING].otyp = find_appearance_armor(APP_FORGETFUL_CLOAK);
	artilist[ART_LYDIA_S_VEIL_OF_SECRETS].otyp = find_appearance_armor(APP_SHELL_CLOAK);
	artilist[ART_VIKTOR_S_TRAVELERSCAPE].otyp = find_appearance_armor(APP_CONTAMINATED_COAT);
	artilist[ART_EMIL_S_MANTLE_OF_RESOLVE].otyp = find_appearance_armor(APP_AVENGER_CLOAK);
	artilist[ART_INGRID_S_WEATHERED_SHROUD].otyp = find_appearance_armor(APP_NURSE_CLOAK);
	artilist[ART_TOBIAS__IRONWEAVE_DRAPE].otyp = find_appearance_armor(APP_DNETHACK_CLOAK);
	artilist[ART_HELENA_S_MANTLE_OF_WARMTH].otyp = find_appearance_armor(APP_SOFT_CLOAK);
	artilist[ART_ROLAND_S_TEMPEST_CLOAK].otyp = find_appearance_armor(APP_LONG_RANGE_CLOAK);
	artilist[ART_MATTHIAS__CLOAK_OF_TEN_SHA].otyp = find_appearance_armor(APP_FALSE_COPES);
	artilist[ART_SILVIA_S_DREAMBAND].otyp = find_appearance_armor(APP_INTERNET_HELMET);
	artilist[ART_FREDERIK_S_COMBAT_HELMET].otyp = find_appearance_armor(APP_ANTI_GOVERNMENT_HELMET);
	artilist[ART_GREGOR_S_SENTINEL_HELM].otyp = find_appearance_armor(APP_COMPLETE_HELMET);
	artilist[ART_HENRIETTA_S_CRYSTAL_HOOD].otyp = find_appearance_armor(APP_WATER_PIPE_HELMET);
	artilist[ART_DANTE_S_ASHEN_VISOR].otyp = find_appearance_armor(APP_SCUBA_HELMET);
	artilist[ART_GISELA_S_TRICK].otyp = find_appearance_armor(APP_BUG_TRACKING_HELMET);
	artilist[ART_RENEE_S_FEATHERED_HOOD].otyp = find_appearance_armor(APP_INKCOAT_HELMET);
	artilist[ART_ANTON_S_CROWN_OF_ECHOES].otyp = find_appearance_armor(APP_DREAM_HELMET);
	artilist[ART_FRIEDRICH_S_BATTLE_VISOR].otyp = find_appearance_armor(APP_TWISTED_VISOR_HELMET);
	artilist[ART_KASPAR_S_HELM_OF_THE_HORNE].otyp = find_appearance_armor(APP_SERRATED_HELMET);
	artilist[ART_CLARA_S_WHISPERHELM].otyp = find_appearance_armor(APP_PETSENSE_HELMET);
	artilist[ART_AMARA_S_MINDGUARD_HELM].otyp = find_appearance_armor(APP_BULL_HELMET);
	artilist[ART_CORVIN_S_GRIP_OF_PERSISTEN].otyp = find_appearance_armor(APP_GRAFFITI_GLOVES);
	artilist[ART_BEATRIX_S_SHADOWGRASP].otyp = find_appearance_armor(APP_VAMPIRIC_GLOVES);
	artilist[ART_OTTO_S_STEELWEAVE_GLOVES].otyp = find_appearance_armor(APP_COMFORTABLE_GLOVES);
	artilist[ART_CLARA_S_GLOVES_OF_THE_TIDE].otyp = find_appearance_armor(APP_SLIPPERY_GLOVES);
	artilist[ART_LEON_S_GAUNTLETS_OF_EMBERG].otyp = find_appearance_armor(APP_RIDING_GLOVES);
	artilist[ART_NADIA_S_GLOVES_OF_SHIFTING].otyp = find_appearance_armor(APP_BOXING_GLOVES);
	artilist[ART_ERASMUS__SCRIPTED_GAUNTLET].otyp = find_appearance_armor(APP_SPANISH_GLOVES);
	artilist[ART_BRIGITTE_S_SAFETY_MITTENS].otyp = find_appearance_armor(APP_DEMOLITION_GLOVES);
	artilist[ART_NALI_THE_BNALI].otyp = find_appearance_armor(APP_FLOWER_GLOVES);
	artilist[ART_MATTHIAS_S_GAUNTLETS_OF_FA].otyp = find_appearance_armor(APP_GAMEBLE_GLOVES);
	artilist[ART_SABRINA_S_UTILITY_GLOVES].otyp = find_appearance_armor(APP_RE_GREASING_GLOVES);
	artilist[ART_NADIA_S_FROSTBIND_GLOVES].otyp = find_appearance_armor(APP_TRANSLUCENT_GLOVES);
	artilist[ART_HELENE_S_EMBERTOUCH_GLOVES].otyp = find_appearance_armor(APP_NIMBLE_GLOVES);
	artilist[ART_LARS_S_IRONSTRIDE_BOOTS].otyp = find_appearance_armor(APP_HOT_BOOTS);
	artilist[ART_ERIK_S_MARCHING_BOOTS].otyp = find_appearance_armor(APP_SNOW_BOOTS);
	artilist[ART_ROWAN_S_SILENT_PATH_BOOTS].otyp = find_appearance_armor(APP_RADIANT_HEELS);
	artilist[ART_DIETER_S_BOOTS_OF_THE_DEEP].otyp = find_appearance_armor(APP_IMAGINARY_HEELS);
	artilist[ART_EVA_S_STORMWALKERS].otyp = find_appearance_armor(APP_REFLECTIVE_SLIPPERS);
	artilist[ART_DARIUS_S_STORMWALKERS].otyp = find_appearance_armor(APP_PRINTED_SANDALS);
	artilist[ART_INGRID_S_IRONHOOF_BOOTS].otyp = find_appearance_armor(APP_BAYONET_HEELS);
	artilist[ART_ALRIC_S_MARCHING_BOOTS].otyp = find_appearance_armor(APP_FOREIGN_BODY_SHOES);
	artilist[ART_LIORA_S_BOOTS_OF_MIRAGE_ST].otyp = find_appearance_armor(APP_LEATHER_FLEECE_BOOTS);
	artilist[ART_OTMAR_S_PHANTOM_STEPS].otyp = find_appearance_armor(APP_FLUFFY_SANDALS);
	artilist[ART_MAREN_S_GALE_BOOTS].otyp = find_appearance_armor(APP_REPAIR_WORTHY_BOOTS);
	artilist[ART_ROBE_OF_ELARION__THE_DREAM].otyp = find_appearance_armor(APP_CAMO_ROBE);
	artilist[ART_AVELINE_S_ROBE_OF_THE_FIRS].otyp = find_appearance_armor(APP_ARENA_ROBE);

	artilist[ART_IRIS_S_HIDDEN_ALLERGY].otyp = find_appearance_armor(APP_SILVER_STILETTOS);
	artilist[ART_IRIS_S_SECRET_VULNERABILIT].otyp = find_appearance_armor(APP_ECHO_HELMET);
	artilist[ART_IRIS_S_UNREVEALED_LOVE].otyp = find_appearance_armor(APP_DEMONIC_CLOAK);
	artilist[ART_IRIS_S_FAVORED_MATERIAL].otyp = find_appearance_armor(APP_SPIKY_GLOVES);

	artilist[ART_IRMA_S_CHOICE].otyp = find_appearance_armor(APP_COPPER_STILETTOS);
	artilist[ART_EVERLASTING_HEELS].otyp = find_appearance_armor(APP_DIAMOND_STILETTOS);
	artilist[ART_HEIKE_S_BIGOTRY].otyp = find_appearance_armor(APP_HEELED_HUGGING_BOOTS);
	artilist[ART_ADORNING_BUNDLE].otyp = find_appearance_armor(APP_COSMETIC_HELMET);
	artilist[ART_GO_ON_A_SURVEY_RECREATION].otyp = find_appearance_armor(APP_WARNING_COAT);
	artilist[ART_GIVE_US_TODAY_OUR_DAILY_GA].otyp = find_appearance_armor(APP_BAMBOO_CLOAK);
	artilist[ART_JANA_S_ROULETTE_OF_LIFE].otyp = find_appearance_armor(APP_FOUNDRY_CLOAK);
	artilist[ART_MAGIC_JUGGULATE].otyp = find_appearance_armor(APP_SPELLSUCKING_CLOAK);
	artilist[ART_HIGH_KING_OF_SKIRIM].otyp = find_appearance_armor(APP_STORM_COAT);
	artilist[ART_ALLCOLOR_PRISM].otyp = find_appearance_armor(APP_FLEECELING_CLOAK);
	artilist[ART_MARY_INSCRIPTION].otyp = find_appearance_armor(APP_PRINCESS_GLOVES);
	artilist[ART_FATHIEN_ELDER_S_SECRET_POW].otyp = find_appearance_armor(APP_UNCANNY_GLOVES);
	artilist[ART_SI_OH_WEE].otyp = find_appearance_armor(APP_SLAYING_GLOVES);
	artilist[ART_JOHANETTA_S_ROUGH_GENTLENE].otyp = find_appearance_armor(APP_BLUE_SNEAKERS);
	artilist[ART_JANA_S_VAGINAL_FUN].otyp = find_appearance_armor(APP_BLUE_SNEAKERS);
	artilist[ART_VERY_NICE_PERSON].otyp = find_appearance_armor(APP_FEMMY_BOOTS);
	artilist[ART_JULIA_S_REAL_LOVE].otyp = find_appearance_armor(APP_RED_SNEAKERS);
	artilist[ART_ELIANE_S_COMBAT_SNEAKERS].otyp = find_appearance_armor(APP_YELLOW_SNEAKERS);
	artilist[ART_MAILIE_S_CHALLENGE].otyp = find_appearance_armor(APP_PINK_SNEAKERS);
	artilist[ART_MERLOT_FUTURE].otyp = find_appearance_armor(APP_SKI_HEELS);
	artilist[ART_MADELEINE_S_GIRL_FOOTSTEPS].otyp = find_appearance_armor(APP_CALF_LEATHER_SANDALS);
	artilist[ART_MADELEINE_S_SUPER_CUTENESS].otyp = find_appearance_armor(APP_CALF_LEATHER_SANDALS);
	artilist[ART_RUTH_S_MORTAL_ENEMY].otyp = find_appearance_armor(APP_VELCRO_SANDALS);
	artilist[ART_LARISSA_S_ANGER].otyp = find_appearance_armor(APP_BUFFALO_BOOTS);
	artilist[ART_SANDRA_S_CUTE_SPIKE].otyp = find_appearance_armor(APP_BUFFALO_BOOTS);
	artilist[ART_PRETTY_ROOMMAID].otyp = find_appearance_armor(APP_HEROINE_MOCASSINS);
	artilist[ART_ALISEH_S_RED_COLOR].otyp = find_appearance_armor(APP_LOLITA_BOOTS);
	artilist[ART_KATIE_MELUA_S_FLEECINESS].otyp = find_appearance_armor(APP_WEAPON_LIGHT_BOOTS);
	artilist[ART_SHARP_EDGED_AND_DANGEROUS].otyp = find_appearance_armor(APP_WEAPON_LIGHT_BOOTS);
	artilist[ART_JESSICA_S_NUTSMASHERS].otyp = find_appearance_armor(APP_WEAPON_LIGHT_BOOTS);
	artilist[ART_ELONA_S_SNAIL_TRAIL].otyp = find_appearance_armor(APP_RUBYNUS_HELMET);
	artilist[ART_LORENZI_S_CLEANING_RESIDUE].otyp = find_appearance_armor(APP_EVERLASTING_BOOTS);

	artilist[ART_ARABELLA_S_WEAPON_STORAGE].otyp = find_appearance_armor(APP_CURSED_CALLED_CLOAK);
	artilist[ART_KYS_YOURSELF].otyp = find_appearance_armor(APP_FOURCHAN_CLOAK);
	artilist[ART_INA_S_SORROW].otyp = find_appearance_armor(APP_INALISH_CLOAK);
	artilist[ART_WHY_NOT_DO_THE_REAL_THING].otyp = find_appearance_armor(APP_GRUNTER_HELMET);
	artilist[ART_CLAUDIA_S_SEXY_SCENT].otyp = find_appearance_armor(APP_CLOUDY_HELMET);
	artilist[ART_VACUUM_CLEANER_DEATH].otyp = find_appearance_armor(APP_BREATH_CONTROL_HELMET);
	artilist[ART_NYPHERISBANE].otyp = find_appearance_armor(APP_GAS_MASK);
	artilist[ART_CHRISTMAS_MEDAL].otyp = find_appearance_armor(APP_SAGES_HELMET);
	artilist[ART_LONGEST_RAY].otyp = find_appearance_armor(APP_RAYDUCTNAY_GLOVES);
	artilist[ART_ENDORPHIC_SCRATCHING].otyp = find_appearance_armor(APP_ORGASM_PUMPS);
	artilist[ART_SONJA_S_TORN_SOUL].otyp = find_appearance_armor(APP_WORN_OUT_SNEAKERS);
	artilist[ART_RUEA_S_FAILED_CONVERSION].otyp = find_appearance_armor(APP_NOBLE_SANDALS);
	artilist[ART_HAWAIIAN_KAMEHAMEHA].otyp = find_appearance_armor(APP_DOCTOR_CLAW_BOOTS);
	artilist[ART_LARISSA_S_GENTLE_SLEEP].otyp = find_appearance_armor(APP_FEELGOOD_HEELS);
	artilist[ART_STEFANJE_S_PROBLEM].otyp = find_appearance_armor(APP_PLOF_HEELS);
	artilist[ART_MALENA_S_LADYNESS].otyp = find_appearance_armor(APP_PRINCESS_PUMPS);
	artilist[ART_ELEVECULT].otyp = find_appearance_armor(APP_BALLET_HEELS);
	artilist[ART_SHIT_KICKERS].otyp = find_appearance_armor(APP_STEEL_TOED_BOOTS);
	artilist[ART_SARAH_S_GRANNY_WEAR].otyp = find_appearance_armor(APP_MARJI_SHOES);
	artilist[ART_CLICHE_WEAR].otyp = find_appearance_armor(APP_MARY_JANES);
	artilist[ART_YVONNE_S_MODEL_AMBITION].otyp = find_appearance_armor(APP_VELVET_PUMPS);
	artilist[ART_BRIGHT_AURORA].otyp = find_appearance_armor(APP_NOT_SLOWING_DOWN_BOOTS);

	artilist[ART_BOWSER_S_FUN_ARENA].otyp = find_appearance_armor(APP_VOLCANIC_CLOAK);
	artilist[ART_BILLS_PAID].otyp = find_appearance_armor(APP_FUEL_CLOAK);
	artilist[ART_FINDING_THYSELF].otyp = find_appearance_armor(APP_CLOISTER_CLOAK);
	artilist[ART_GUNNEM_DOWN].otyp = find_appearance_armor(APP_QUANTITY_CLOAK);
	artilist[ART_GOODFOOD].otyp = find_appearance_armor(APP_QUANTITY_CLOAK);
	artilist[ART_SALADIN_S_DESERT_FOX].otyp = find_appearance_armor(APP_SHEMAGH);
	artilist[ART_JAMILA_S_BELIEF].otyp = find_appearance_armor(APP_SHEMAGH);
	artilist[ART_SLIPPING_SUCKING].otyp = find_appearance_armor(APP_SERRATED_HELMET);
	artilist[ART_INERT_GREAVES].otyp = find_appearance_armor(APP_THICK_BOOTS);
	artilist[ART_DESERT_MEDITATION].otyp = find_appearance_armor(APP_SAND_ALS);
	artilist[ART_GORGEOUS_VEIL_MODEL].otyp = find_appearance_armor(APP_SHADOWY_HEELS);
	artilist[ART_SUBLEVEL_FLOODING].otyp = find_appearance_armor(APP_WEIGHT_ATTACHMENT_BOOTS);
	artilist[ART_USE_THE_NORMALNESS_TURNS].otyp = find_appearance_armor(APP_FUNGAL_SANDALS);
	artilist[ART_UNFELLABLE_TREE].otyp = find_appearance_armor(APP_STANDING_FOOTWEAR);

	artilist[ART_CARMARK].otyp = find_appearance_armor(APP_BUSINESS_SHOES);
	artilist[ART_ANITA_S_RASHLUST].otyp = find_appearance_armor(APP_FILIGREE_STILETTOS);
	artilist[ART_JONADAB_S_EVERYDAY_WEAR].otyp = find_appearance_armor(APP_UGLY_BOOTS);
	artilist[ART_AMATEURSPORTS].otyp = find_appearance_armor(APP_UNISEX_PUMPS);
	artilist[ART_RONJA_S_FEMALE_PUSHING].otyp = find_appearance_armor(APP_CUDDLE_CLOTH_BOOTS);
	artilist[ART_RONJA_S_Z_PUSH].otyp = find_appearance_armor(APP_CUDDLE_CLOTH_BOOTS);
	artilist[ART_SNAILHUNT].otyp = find_appearance_armor(APP_GARDEN_SLIPPERS);
	artilist[ART_ANTJE_S_POWERSTRIDE].otyp = find_appearance_armor(APP_DYKE_BOOTS);
	artilist[ART_NADINE_S_CUTENESS].otyp = find_appearance_armor(APP_ANKLE_STRAP_SANDALS);
	artilist[ART_MARJI_JANA].otyp = find_appearance_armor(APP_ANKLE_BOOTS);

	artilist[ART_AMPERSAND_HAREM].otyp = find_appearance_armor(APP_DEMONOLOGIST_BOOTS);
	artilist[ART_DIP_DIVE].otyp = find_appearance_armor(APP_MUD_BOOTS);
	artilist[ART_MANDY_S_RAIDWEAR].otyp = find_appearance_armor(APP_FAILED_SHOES);
	artilist[ART_PHANTO_S_RETARDEDNESS].otyp = find_appearance_armor(APP_OPERA_PUMPS);
	artilist[ART_CLAUDIA_S_SELF_WILL].otyp = find_appearance_armor(APP_WOODEN_CLOGS);
	artilist[ART_FASTER_THAN_ALL_OTHERS_INT].otyp = find_appearance_armor(APP_REGULAR_SNEAKERS);
	artilist[ART_RUTH_S_UNDEAD_INLAY].otyp = find_appearance_armor(APP_ELITE_SNEAKERS);
	artilist[ART_ANASTASIA_S_SURPRISE].otyp = find_appearance_armor(APP_ELITE_SNEAKERS);
	artilist[ART_KRAWASAKI_STEERER].otyp = find_appearance_armor(APP_BIKER_BOOTS);
	artilist[ART_UPWARD_HEELS].otyp = find_appearance_armor(APP_ZERO_DROP_SHOES);
	artilist[ART_LUDGERA_S_SECRET_COURSE].otyp = find_appearance_armor(APP_HIKING_BOOTS);
	artilist[ART_THERE_ARE_SEVERAL_OF_THEM].otyp = find_appearance_armor(APP_POPE_HAT);
	artilist[ART_FOOTBALL_MASK].otyp = find_appearance_armor(APP_CORONA_MASK);
	artilist[ART_FFP___MASK].otyp = find_appearance_armor(APP_CORONA_MASK);
	artilist[ART_ACU_BECOME_HAVE].otyp = find_appearance_armor(APP_ANACHRO_HELMET);
	artilist[ART_PRIESTEST_BLESS].otyp = find_appearance_armor(APP_ORNAMENTAL_COPE);
	artilist[ART_SATAN_S_SUGGESTION].otyp = find_appearance_armor(APP_WETSUIT);
	artilist[ART_EGASSO_S_GIBBERISH].otyp = find_appearance_armor(APP_MULTILINGUITIS_GLOVES);
	artilist[ART_SANDALS_OF_JESUS_CHRIST].otyp = find_appearance_armor(APP_THROWAWAY_SANDALS);
	artilist[ART_ARTHUR_S_HIGH_HEELED_PLATF].otyp = find_appearance_armor(APP_SHARP_EDGED_SANDALS);
	artilist[ART_LISA_S_ULTIMATE_DESTRUCTIO].otyp = find_appearance_armor(APP_SHARP_EDGED_SANDALS);
	artilist[ART_GREEN_THUMB].otyp = find_appearance_armor(APP_NONDESCRIPT_GLOVES);
	artilist[ART_GEAVY_GREAVES].otyp = find_appearance_armor(APP_LEAD_BOOTS);
	artilist[ART_PERMINANT_INCREASE].otyp = find_appearance_armor(APP_MACHINERY_BOOTS);
	artilist[ART_WHINY_TEACHER_INSIDE_WOMAN].otyp = find_appearance_armor(APP_CHRISTMAS_CHILD_MODE_BOOTS);
	artilist[ART_NOW_YOU_LOOK_LIKE_A_BEGGAR].otyp = find_appearance_armor(APP_SANDALS_WITH_SOCKS);
	artilist[ART_ANJA_S_WIDE_FIELD].otyp = find_appearance_armor(APP_WEDGE_SNEAKERS);
	artilist[ART_U_BE_CURRY].otyp = find_appearance_armor(APP_BAREFOOT_SHOES);
	artilist[ART_H__S_GANGSTER_KICKS].otyp = find_appearance_armor(APP_EXCEPTIONAL_SNEAKERS);
	artilist[ART_TOO_OLD_MODEL].otyp = find_appearance_armor(APP_BLOCKCHOC_BOOTS);
	artilist[ART_ELENA_S_COMPETITION].otyp = find_appearance_armor(APP_BLOCK_HEELED_BOOTS);
	artilist[ART_ALMUT_S_NOCARE].otyp = find_appearance_armor(APP_BLOCK_HEELED_BOOTS);
	artilist[ART_VERENA_S_THROUGH_BROGUEDNE].otyp = find_appearance_armor(APP_BLOCK_HEELED_BOOTS);
	artilist[ART_DAMPENER].otyp = find_appearance_armor(APP_PLATFORM_SNEAKERS);
	artilist[ART_MAY_BRITT_S_ADULTHOOD].otyp = find_appearance_armor(APP_ICEBLOCK_HEELS);
	artilist[ART_LYDIA_S_SEXYROOM].otyp = find_appearance_armor(APP_PARAGRAPH_SHOES);
	artilist[ART_SHARPSPIKE].otyp = find_appearance_armor(APP_PARAGRAPH_SANDALS);
	artilist[ART_WEDDING_CHALLENGE].otyp = find_appearance_armor(APP_BRIDAL_SHOES);
	artilist[ART_ANACONDA_HEELS].otyp = find_appearance_armor(APP_PISTOL_BOOTS);
	artilist[ART_JANA_S_DEVIOUSNESS].otyp = find_appearance_armor(APP_NG_SHOES);
	artilist[ART_PLAYING_ANASTASIA].otyp = find_appearance_armor(APP_CHELSEA_BOOTS);
	artilist[ART_JASIEEN_S_FEAR].otyp = find_appearance_armor(APP_WEDGE_ESPADRILLES);
	artilist[ART_SHE_REALLY_LIKES_IT].otyp = find_appearance_armor(APP_TREADED_HEELS);
	artilist[ART_NADJA_S_LONG_WALK].otyp = find_appearance_armor(APP_TREADED_HEELS);
	artilist[ART_SOARUP].otyp = find_appearance_armor(APP_HIGHER_HELMET);
	artilist[ART_GODLY_POSTMAN].otyp = find_appearance_armor(APP_WINGED_SANDALS);
	artilist[ART_SUCH_A_LOVELY_SHARK].otyp = find_appearance_armor(APP_REMORA_HEELS);
	artilist[ART_SPFLOTCH__HAHAHAHAHA_].otyp = find_appearance_armor(APP_HEELED_CHELSEA_BOOTS);
	artilist[ART_CLAUDIA_S_BEAUTY].otyp = find_appearance_armor(APP_SUPERHARD_SANDALS);
	artilist[ART_MAX_THE_SECRET_AGENT].otyp = find_appearance_armor(APP_TELESCOPE);
	artilist[ART_KATI_S_ANTAGONISM].otyp = find_appearance_armor(APP_TELESCOPE);
	artilist[ART_JANET_S_DETACHMENT].otyp = find_appearance_armor(APP_BUCKLE_SLIPPERS);
	artilist[ART_NOW_YOUR_ABLE_TO_POLY].otyp = find_appearance_armor(APP_OSFA_CLOAK);
	artilist[ART_PINEAPPLE_TYCOON_S_FINISH].otyp = find_appearance_armor(APP_TARPAULIN_CLOAK);
	artilist[ART_MYSTERIA].otyp = find_appearance_armor(APP_MISSYS);
	artilist[ART_SAFARI_ROCKZ].otyp = find_appearance_armor(APP_MISSYS);
	artilist[ART_SMILE_Z].otyp = find_appearance_armor(APP_MISSYS);
	artilist[ART_SECRET_RAINBOW].otyp = find_appearance_armor(APP_MISSYS);
	artilist[ART_YELLY].otyp = find_appearance_armor(APP_MISSYS);
	artilist[ART_DEATHHEAD].otyp = find_appearance_armor(APP_MISSYS);
	artilist[ART_MASK_OFF].otyp = find_appearance_armor(APP_MISSYS);
	artilist[ART_SPARKLING_GOLD].otyp = find_appearance_armor(APP_MISSYS);
	artilist[ART_PURPLE_SANDSTORM].otyp = find_appearance_armor(APP_MISSYS);
	artilist[ART_SQUARE_ZONE].otyp = find_appearance_armor(APP_MISSYS);
	artilist[ART_CUTE_JEANS].otyp = find_appearance_armor(APP_MISSYS);
	artilist[ART_LOVELY_CORNFLOWER].otyp = find_appearance_armor(APP_MISSYS);
	artilist[ART_GHETTO_ROCKZ].otyp = find_appearance_armor(APP_MISSYS);
	artilist[ART_LAST_UNICORN].otyp = find_appearance_armor(APP_MISSYS);
	artilist[ART_JUNGLE_LOVE].otyp = find_appearance_armor(APP_MISSYS);
	artilist[ART_FRESH_PINK].otyp = find_appearance_armor(APP_MISSYS);
	artilist[ART_BLUE_BLOSSOM].otyp = find_appearance_armor(APP_MISSYS);
	artilist[ART_SIXX_PAXX].otyp = find_appearance_armor(APP_MISSYS);
	artilist[ART_NEXT_LEVEL].otyp = find_appearance_armor(APP_MISSYS);
	artilist[ART_PATCHWORK].otyp = find_appearance_armor(APP_MISSYS);
	artilist[ART_MAGIC_BUTTERFLY].otyp = find_appearance_armor(APP_MISSYS);
	artilist[ART_TOXIC_PINK].otyp = find_appearance_armor(APP_MISSYS);
	artilist[ART_SPACE_SHUTTLE].otyp = find_appearance_armor(APP_MISSYS);
	artilist[ART_ART_ROCKZ].otyp = find_appearance_armor(APP_MISSYS);
	artilist[ART_COVER_UP].otyp = find_appearance_armor(APP_MISSYS);
	artilist[ART_SPIRIT_ROCKZ].otyp = find_appearance_armor(APP_MISSYS);
	artilist[ART_PURPLE_JUNGLE].otyp = find_appearance_armor(APP_MISSYS);
	artilist[ART_EAZY_GOING].otyp = find_appearance_armor(APP_MISSYS);
	artilist[ART_SIMPLY_WHITE].otyp = find_appearance_armor(APP_MISSYS);
	artilist[ART_SIMPLY_BLACK].otyp = find_appearance_armor(APP_MISSYS);
	artilist[ART_WOOD_FEELING].otyp = find_appearance_armor(APP_MISSYS);
	artilist[ART_COLLEGE_ROCKZ].otyp = find_appearance_armor(APP_MISSYS);
	artilist[ART_WELCOME_ON_BOARD].otyp = find_appearance_armor(APP_MISSYS);
	artilist[ART_WONDERFUL_LOTUS].otyp = find_appearance_armor(APP_MISSYS);
	artilist[ART_UNDERWATER_LOVE].otyp = find_appearance_armor(APP_MISSYS);
	artilist[ART_SWEET_CHERRY].otyp = find_appearance_armor(APP_MISSYS);
	artilist[ART_TIRE_ROCKZ].otyp = find_appearance_armor(APP_MISSYS);
	artilist[ART_HAPPY_CLOUD].otyp = find_appearance_armor(APP_MISSYS);
	artilist[ART_DELFI_ROCKZ].otyp = find_appearance_armor(APP_MISSYS);
	artilist[ART_ALL_TIME_FAVZ].otyp = find_appearance_armor(APP_MISSYS);
	artilist[ART_ROCKZ_ARMY].otyp = find_appearance_armor(APP_MISSYS);
	artilist[ART_SKETCH_IT].otyp = find_appearance_armor(APP_MISSYS);
	artilist[ART_POKERFACE].otyp = find_appearance_armor(APP_MISSYS);
	artilist[ART_WHITE_KARMA].otyp = find_appearance_armor(APP_MISSYS);
	artilist[ART_STREET_ROCKZ].otyp = find_appearance_armor(APP_MISSYS);
	artilist[ART_BLACK_MANDALA].otyp = find_appearance_armor(APP_MISSYS);
	artilist[ART_MY_LOVE].otyp = find_appearance_armor(APP_MISSYS);
	artilist[ART_YES_I_ROCKZ].otyp = find_appearance_armor(APP_MISSYS);
	artilist[ART_BUNNY_ROCKZ].otyp = find_appearance_armor(APP_MISSYS);
	artilist[ART_CAT_ROCKZ].otyp = find_appearance_armor(APP_MISSYS);
	artilist[ART_SCAN_ME].otyp = find_appearance_armor(APP_MISSYS);
	artilist[ART_BACTERIA].otyp = find_appearance_armor(APP_MISSYS);
	artilist[ART_JULIA_S_SLIPPERS].otyp = find_appearance_armor(APP_HOUSE_SLIPPERS);

	{
		int tryct = 0;
multiplymeagain:
		tryct++;
		int multiplyme = randartspellbook();
		while (objects[multiplyme].oc_skill != P_OCCULT_SPELL && tryct < 10000) goto multiplymeagain;
		artilist[ART_MULTIPLY_ME].otyp = multiplyme;
	}

}

/* zero out the artifact existence list */
void
init_artifacts()
{
	(void) memset((void *) artiexist, 0, sizeof artiexist);
	(void) memset((void *) artidisco, 0, sizeof artidisco);
	hack_artifacts();

	if (Race_if(PM_DE_ENERGISER) && !u.deenergisedone) {

		int quartinum = ART_ORB_OF_DETECTION;
		while (quartinum <= ART_PENUMBRAL_LASSO) {
			de_energise_artifact(quartinum);
			quartinum++;
		}

		de_energise_artifact(ART_MOTHERFUCKER_TROPHY);
		de_energise_artifact(ART_ARKENSTONE_OF_THRAIN);
		de_energise_artifact(ART_NIGHTHORN);
		de_energise_artifact(ART_EYE_OF_THE_BEHOLDER);
		de_energise_artifact(ART_HAND_OF_VECNA);
		de_energise_artifact(ART_HELM_OF_KNOWLEDGE);
		de_energise_artifact(ART_BOOTS_OF_THE_MACHINE);
		de_energise_artifact(ART_KAL);
		de_energise_artifact(ART_BIZARRO_ORGASMATRON);
		de_energise_artifact(ART_KATIA_S_SOFT_COTTON);
		de_energise_artifact(ART_STAHNGNIR_S_BASHHUNK);
		de_energise_artifact(ART_PROCOMFORT_SUPER);
		u.deenergisedone = TRUE;
	}

}

/* Post u_init() initialization */
void
init_artifacts1()
{
    /* KMH -- Should be expert in quest artifact */
    if (urole.questarti && !isamerican && !Role_if(PM_ANACHRONOUNBINDER) &&
	    (objects[artilist[urole.questarti].otyp].oc_class == WEAPON_CLASS ||
	     objects[artilist[urole.questarti].otyp].oc_class == TOOL_CLASS)) {
	int skill = objects[artilist[urole.questarti].otyp].oc_skill;

	if (!isamerican && !Race_if(PM_BASTARD) && !(Race_if(PM_GREURO) && (skill == P_BOW || skill == P_CROSSBOW))) {

		if (skill > P_NONE && P_SKILL(skill) < P_UNSKILLED)
		    P_SKILL(skill) = P_UNSKILLED;
		if (skill > P_NONE && P_MAX_SKILL(skill) < P_EXPERT) {
		    if (wizard) pline("Warning: %s should be at least expert.  Fixing...",
			    artilist[urole.questarti].name);
		    P_MAX_SKILL(skill) = P_EXPERT;
		}
	}
    }
}

void
save_artifacts(fd)
int fd;
{
	bwrite(fd, (void *) artiexist, sizeof artiexist);
	bwrite(fd, (void *) artidisco, sizeof artidisco);
	bwrite(fd, (void *) artilist, sizeof artilist);

	int articursor = (ART_FIREWALL - 1); /* gotta save them, goddammit! --Amy */
	while (articursor <= NROFARTIFACTS) {
		bwrite(fd, (void *) &artilist[articursor], sizeof(struct artifact));
		articursor++;
	}


}

void
restore_artifacts(fd)
int fd;
{
	const char *tname; /* bugfix by Chris_ANG, ported to SLEX by Amy */

	mread(fd, (void *) artiexist, sizeof artiexist);
	mread(fd, (void *) artidisco, sizeof artidisco);
	mread(fd, (void *) artilist, sizeof artilist);

	int articursor = (ART_FIREWALL - 1);
	while (articursor <= NROFARTIFACTS) {
		tname = artilist_pre[articursor].name;
		mread(fd, (void *) &artilist[articursor], sizeof(struct artifact));
		artilist[articursor].name = tname;
		articursor++;
	}

	/*hack_artifacts();*/	/* redo non-saved special cases */
}

const char *
artiname(artinum)
int artinum;
{
	if (artinum <= 0 || artinum > NROFARTIFACTS) return("");
	return(artilist[artinum].name);
}

/*
   Make an artifact.  If a specific alignment is specified, then an object of
   the appropriate alignment is created from scratch, or 0 is returned if
   none is available.  (If at least one aligned artifact has already been
   given, then unaligned ones also become eligible for this.)
   If no alignment is given, then 'otmp' is converted
   into an artifact of matching type, or returned as-is if that's not possible.
   For the 2nd case, caller should use ``obj = mk_artifact(obj, A_NONE);''
   for the 1st, ``obj = mk_artifact((struct obj *)0, some_alignment);''.
 */
struct obj *
mk_artifact(otmp, alignment, existingagain)
struct obj *otmp;	/* existing object; ignored if alignment specified */
aligntyp alignment;	/* target alignment, or A_NONE */
boolean existingagain;	/* if TRUE, existing ones can be generated again */
{
	const struct artifact *a;
	int n, m;
	boolean by_align = (alignment != A_NONE);
	/*short*/int o_typ = (by_align || !otmp) ? 0 : otmp->otyp;
	boolean unique = !by_align && otmp && objects[o_typ].oc_unique;
	/*short*/int eligible[NROFARTIFACTS];


#if 0
	/* KMH, role patch -- Try first or second gift */
	m = urole.gift1arti;
	if (by_align && m && !artiexist[m]) {
		a = (struct artifact *)&artilist[m];
		goto make_artif;
	}
	m = urole.gift2arti;
	if (by_align && m && !artiexist[m]) {
		a = (struct artifact *)&artilist[m];
		goto make_artif;
	}
#endif

	/* gather eligible artifacts */
	for (n = 0, a = artilist+1, m = 1; a->otyp; a++, m++)
	    if ((!by_align ? a->otyp == o_typ :
		    (a->alignment == alignment ||
			(a->alignment == A_NONE && u.ugifts > 0))) &&
		(!(a->spfx & SPFX_NOGEN) || unique) && !(a->otyp == ROCK && artiexist[m]) && !(a->otyp == WAN_DESLEXIFICATION && !issoviet) && (!artiexist[m] && !(a->spfx & SPFX_GIFTAGAIN) || (existingagain && !(a->spfx & SPFX_ONLYONE) ) )) {
		/*
		 * [ALI] The determination of whether an artifact is
		 * hostile to the player is a little more complex in
		 * Slash'EM than Vanilla since there are artifacts
		 * which are hostile to humans (eg., Deathsword) which
		 * aren't aligned to any race.
		 * Nevertheless, the rule remains the same: Gods don't
		 * grant artifacts which would be hostile to the player
		 * _in their normal form_.
		 * Amy addition: wand of deslexification cannot be gifted to non-soviet, since that thing is supposed to
		 * not exist outside of soviet mode.
		 */
		boolean hostile = FALSE;
		if (by_align) {
		    if (a->race != NON_PM && race_hostile(&mons[a->race]))
			hostile = TRUE;		/* enemies' equipment */
		    else if (a->spfx & SPFX_DBONUS) {
			struct artifact tmp;

			tmp = *a;
			tmp.spfx &= SPFX_DBONUS;
			if (Upolyd)
			    set_mon_data(&youmonst, &upermonst, 0);
			if (spec_applies(&tmp, &youmonst))
			    hostile = TRUE;	/* can blast unpolyd player */
			if (Upolyd)
			    set_mon_data(&youmonst, &mons[u.umonnum], 0);
		    }
		}
		if (hostile && rn2(10)) /* don't just make it not spawn at all, that's boring --Amy */
		    continue;
		/* Amy evil patch change: remove guaranteed sacrifice gifts because we want variety. */
		if (by_align && !rn2(issoviet ? 2 : 5) && Role_if(a->role) && !artiexist[m])
		/* Now, you're still more likely than usual to get artifacts that are aligned with your role, but they are
		 * by no means guaranteed. Instead, you're supposed to use whatever you get now. --Amy */
		    goto make_artif;	/* 'a' points to the desired one */
		else if(by_align && Role_if(PM_PIRATE)) continue; /* pirates are not gifted artifacts */
		else
		    eligible[n++] = m;
	    }

	if (n) {		/* found at least one candidate */
	    m = eligible[rn2(n)];	/* [0..n-1] */
	    a = &artilist[m];

	    /* make an appropriate object if necessary, then christen it */
make_artif: if (by_align) otmp = mksobj((int)a->otyp, TRUE, FALSE, FALSE);

	    if ( (existingagain || (a->spfx & SPFX_GIFTAGAIN)) && !(a->spfx & SPFX_ONLYONE)) otmp = onameX(otmp, a->name);
	    else otmp = oname(otmp, a->name);

	    otmp->oartifact = m;

		/* usually mark artifact as existing... but not always :D --Amy */
	    if (rn2(100)) artiexist[m] = TRUE;
	} else {
	    /* nothing appropriate could be found; return the original object */
	    if (by_align) otmp = 0;	/* (there was no original object) */
	}
	return otmp;
}

/* Make an evil artifact and automatically equip it for the player --Amy
 * This can also always spawn another copy of an existing one (not a bug)
 * there are a few failsafes, e.g. it cannot be an amulet of strangulation (too deadly) and the item cannot weigh more
 * than 2x your weight cap because if you were to get instantly overloaded by the item, it might result in your death
 * without anything that you could do about it, which isn't fun at all */
void
bad_artifact()
{
	const struct artifact *a;
	int n, m;
	int eligible[NROFARTIFACTS];
	register struct obj *otmp;

	/* gather eligible artifacts */
	for (n = 0, a = artilist+1, m = 1; a->otyp; a++, m++)
	    if (!(a->spfx & SPFX_NOGEN) && (a->spfx & SPFX_EVIL) && (objects[a->otyp].oc_weight < (weight_cap() * 2) ) && !(a->otyp == AMULET_OF_STRANGULATION) && !(a->otyp == WAN_DESLEXIFICATION && !issoviet) && !(a->otyp == ROCK && artiexist[m]) && (!(artiexist[m] && (a->spfx & SPFX_ONLYONE)) ) ) {

		    eligible[n++] = m;
	    }

	if (n) {		/* found at least one candidate */
	    m = eligible[rn2(n)];	/* [0..n-1] */
	    a = &artilist[m];

	    /* make an appropriate object if necessary, then christen it */
	    otmp = mksobj((int)a->otyp, TRUE, FALSE, FALSE);

		if (!otmp) return;

		otmp = onameX(otmp, a->name);

		if (!otmp) return;

	    otmp->oartifact = m;
		if (otmp->otyp == LOADSTONE || otmp->otyp == STARLIGHTSTONE || otmp->otyp == LOADBOULDER) {
			otmp->quan = 1;
			otmp->owt = weight(otmp);
		}

	    if (rn2(100)) artiexist[m] = TRUE;
	} else {
		return; /* aww, there are no evil artifacts left... so don't make one. Bummer. */
	}

	if (otmp) {
		(void) pickup_object(otmp, otmp->quan, TRUE, TRUE);
	}

	/* try to equip it! */

	if (otmp) {

		u.cnd_badarticount++;

		if (otmp->oclass == WEAPON_CLASS || otmp->oclass == GEM_CLASS || otmp->oclass == BALL_CLASS || otmp->oclass == CHAIN_CLASS || otmp->oclass == VENOM_CLASS || is_weptool(otmp)) {
			if (uwep) setnotworn(uwep);
			if (bimanual(otmp)) {
				if (uswapwep) uswapwepgone();
				if (uarms) remove_worn_item(uarms, TRUE);
			}
			if (!uwep) setuwep(otmp, FALSE, TRUE);
			if (otmp) curse(otmp);
		}

		else if (is_blindfold_slot(otmp)) {
			if (ublindf) remove_worn_item(ublindf, TRUE);
			Blindf_on(otmp);
			if (otmp) curse(otmp);
		}

		else if (otmp->oclass == RING_CLASS) {
			boolean righthand = rn2(2);
			if (righthand) {
				if (uright) remove_worn_item(uright, TRUE);
				setworn(otmp, RIGHT_RING);
				Ring_on(otmp);
				if (otmp) curse(otmp);
			} else {
				if (uleft) remove_worn_item(uleft, TRUE);
				setworn(otmp, LEFT_RING);
				Ring_on(otmp);
				if (otmp) curse(otmp);
			}
		}

		else if (otmp->oclass == AMULET_CLASS) {
			if (uamul) remove_worn_item(uamul, TRUE);
			setworn(otmp, W_AMUL);
			Amulet_on();
			if (otmp) curse(otmp);
		}

		else if (otmp->oclass == IMPLANT_CLASS) {
			if (uimplant) remove_worn_item(uimplant, TRUE);
			setworn(otmp, W_IMPLANT);
			Implant_on();
			if (otmp) curse(otmp);
		}

		else if (is_boots(otmp) && !(Race_if(PM_ELONA_SNAIL) && !ishighheeled(otmp))) {
			if (uarmf) remove_worn_item(uarmf, TRUE);
			setworn(otmp, W_ARMF);
			Boots_on();
			if (otmp) curse(otmp);
		}

		else if (is_gloves(otmp)) {
			if (uarmg) remove_worn_item(uarmg, TRUE);
			setworn(otmp, W_ARMG);
			Gloves_on();
			if (otmp) curse(otmp);
		}

		else if (is_helmet(otmp)) {
			if (uarmh) remove_worn_item(uarmh, TRUE);
			setworn(otmp, W_ARMH);
			Helmet_on();
			if (otmp) curse(otmp);
		}

		else if (is_cloak(otmp)) {
			if (uarmc) remove_worn_item(uarmc, TRUE);
			setworn(otmp, W_ARMC);
			Cloak_on();
			if (otmp) curse(otmp);
		}

		else if (is_shield(otmp)) {
			if (uarms) remove_worn_item(uarms, TRUE);
			setworn(otmp, W_ARMS);
			Shield_on();
			if (otmp) curse(otmp);
		}

		else if (is_shirt(otmp)) {
			if (uarmu) remove_worn_item(uarmu, TRUE);
			setworn(otmp, W_ARMU);
			Shirt_on();
			if (otmp) curse(otmp);
		}

		else if (is_suit(otmp)) {
			if (uskin) skinback(FALSE);
			if (uarm) remove_worn_item(uarm, TRUE);
			setworn(otmp, W_ARM);
			Armor_on();
			if (otmp) curse(otmp);
		}

		if ( (is_nastygraystone(otmp) || is_feminismstone(otmp)) ) {
			if (!rn2(3)) otmp->cursed = otmp->hvycurse = TRUE;
			if (!rn2(3)) otmp->cursed = otmp->stckcurse = TRUE;
		}

		if (ArtificialXtra) {
			if (!rn2(2)) {
				otmp->cursed = otmp->hvycurse = TRUE;
				if (!rn2(5)) otmp->prmcurse = TRUE;
			}
			if (!rn2(2)) {
				otmp->cursed = otmp->stckcurse = TRUE;
			}
		}

	}

}

/* The same bad artifact effect, but if there is a skill for the generated item, have a chance of learning it --Amy
 * Again, this can create a copy of an already existing one */
void
bad_artifact_xtra()
{
	const struct artifact *a;
	int n, m;
	int eligible[NROFARTIFACTS];
	register struct obj *otmp;

	/* gather eligible artifacts */
	for (n = 0, a = artilist+1, m = 1; a->otyp; a++, m++)
	    if (!(a->spfx & SPFX_NOGEN) && (a->spfx & SPFX_EVIL) && (objects[a->otyp].oc_weight < (weight_cap() * 2) ) && !(a->otyp == AMULET_OF_STRANGULATION) && !(a->otyp == WAN_DESLEXIFICATION && !issoviet) && !(a->otyp == ROCK && artiexist[m]) && (!(artiexist[m] && (a->spfx & SPFX_ONLYONE)) ) ) {

		    eligible[n++] = m;
	    }

	if (n) {		/* found at least one candidate */
	    m = eligible[rn2(n)];	/* [0..n-1] */
	    a = &artilist[m];

	    /* make an appropriate object if necessary, then christen it */
	    otmp = mksobj((int)a->otyp, TRUE, FALSE, FALSE);

		if (!otmp) return;

		otmp = onameX(otmp, a->name);

		if (!otmp) return;

	    otmp->oartifact = m;

		if (otmp->otyp == LOADSTONE || otmp->otyp == STARLIGHTSTONE || otmp->otyp == LOADBOULDER) {
			otmp->quan = 1;
			otmp->owt = weight(otmp);
		}

	    if (rn2(100)) artiexist[m] = TRUE;
	} else {
		return; /* aww, there are no evil artifacts left... so don't make one. Bummer. */
	}

	if (otmp) {
		int evfskill = get_obj_skill(otmp, TRUE);

		if (P_MAX_SKILL(evfskill) == P_ISRESTRICTED) {
		    unrestrict_weapon_skill(evfskill);
		} else if (P_MAX_SKILL(evfskill) == P_UNSKILLED) {
			unrestrict_weapon_skill(evfskill);
			P_MAX_SKILL(evfskill) = P_BASIC;
		} else if (rn2(2) && P_MAX_SKILL(evfskill) == P_BASIC) {
			P_MAX_SKILL(evfskill) = P_SKILLED;
		} else if (!rn2(4) && P_MAX_SKILL(evfskill) == P_SKILLED) {
			P_MAX_SKILL(evfskill) = P_EXPERT;
		} else if (!rn2(10) && P_MAX_SKILL(evfskill) == P_EXPERT) {
			P_MAX_SKILL(evfskill) = P_MASTER;
		} else if (!rn2(100) && P_MAX_SKILL(evfskill) == P_MASTER) {
			P_MAX_SKILL(evfskill) = P_GRAND_MASTER;
		} else if (!rn2(200) && P_MAX_SKILL(evfskill) == P_GRAND_MASTER) {
			P_MAX_SKILL(evfskill) = P_SUPREME_MASTER;
		}

		if (Race_if(PM_RUSMOT)) {
			if (P_MAX_SKILL(evfskill) == P_ISRESTRICTED) {
			    unrestrict_weapon_skill(evfskill);
			} else if (P_MAX_SKILL(evfskill) == P_UNSKILLED) {
				unrestrict_weapon_skill(evfskill);
				P_MAX_SKILL(evfskill) = P_BASIC;
			} else if (rn2(2) && P_MAX_SKILL(evfskill) == P_BASIC) {
				P_MAX_SKILL(evfskill) = P_SKILLED;
			} else if (!rn2(4) && P_MAX_SKILL(evfskill) == P_SKILLED) {
				P_MAX_SKILL(evfskill) = P_EXPERT;
			} else if (!rn2(10) && P_MAX_SKILL(evfskill) == P_EXPERT) {
				P_MAX_SKILL(evfskill) = P_MASTER;
			} else if (!rn2(100) && P_MAX_SKILL(evfskill) == P_MASTER) {
				P_MAX_SKILL(evfskill) = P_GRAND_MASTER;
			} else if (!rn2(200) && P_MAX_SKILL(evfskill) == P_GRAND_MASTER) {
				P_MAX_SKILL(evfskill) = P_SUPREME_MASTER;
			}
		}

		(void) pickup_object(otmp, otmp->quan, TRUE, TRUE);

	}

	/* try to equip it! */

	if (otmp) {

		u.cnd_badarticount++;

		if (otmp->oclass == WEAPON_CLASS || otmp->oclass == GEM_CLASS || otmp->oclass == BALL_CLASS || otmp->oclass == CHAIN_CLASS || otmp->oclass == VENOM_CLASS || is_weptool(otmp)) {
			if (uwep) setnotworn(uwep);
			if (bimanual(otmp)) {
				if (uswapwep) uswapwepgone();
				if (uarms) remove_worn_item(uarms, TRUE);
			}
			if (!uwep) setuwep(otmp, FALSE, TRUE);
			if (otmp) curse(otmp);
		}

		else if (is_blindfold_slot(otmp)) {
			if (ublindf) remove_worn_item(ublindf, TRUE);
			Blindf_on(otmp);
			if (otmp) curse(otmp);
		}

		else if (otmp->oclass == RING_CLASS) {
			boolean righthand = rn2(2);
			if (righthand) {
				if (uright) remove_worn_item(uright, TRUE);
				setworn(otmp, RIGHT_RING);
				Ring_on(otmp);
				if (otmp) curse(otmp);
			} else {
				if (uleft) remove_worn_item(uleft, TRUE);
				setworn(otmp, LEFT_RING);
				Ring_on(otmp);
				if (otmp) curse(otmp);
			}
		}

		else if (otmp->oclass == AMULET_CLASS) {
			if (uamul) remove_worn_item(uamul, TRUE);
			setworn(otmp, W_AMUL);
			Amulet_on();
			if (otmp) curse(otmp);
		}

		else if (otmp->oclass == IMPLANT_CLASS) {
			if (uimplant) remove_worn_item(uimplant, TRUE);
			setworn(otmp, W_IMPLANT);
			Implant_on();
			if (otmp) curse(otmp);
		}

		else if (is_boots(otmp) && !(Race_if(PM_ELONA_SNAIL) && !ishighheeled(otmp))) {
			if (uarmf) remove_worn_item(uarmf, TRUE);
			setworn(otmp, W_ARMF);
			Boots_on();
			if (otmp) curse(otmp);
		}

		else if (is_gloves(otmp)) {
			if (uarmg) remove_worn_item(uarmg, TRUE);
			setworn(otmp, W_ARMG);
			Gloves_on();
			if (otmp) curse(otmp);
		}

		else if (is_helmet(otmp)) {
			if (uarmh) remove_worn_item(uarmh, TRUE);
			setworn(otmp, W_ARMH);
			Helmet_on();
			if (otmp) curse(otmp);
		}

		else if (is_cloak(otmp)) {
			if (uarmc) remove_worn_item(uarmc, TRUE);
			setworn(otmp, W_ARMC);
			Cloak_on();
			if (otmp) curse(otmp);
		}

		else if (is_shield(otmp)) {
			if (uarms) remove_worn_item(uarms, TRUE);
			setworn(otmp, W_ARMS);
			Shield_on();
			if (otmp) curse(otmp);
		}

		else if (is_shirt(otmp)) {
			if (uarmu) remove_worn_item(uarmu, TRUE);
			setworn(otmp, W_ARMU);
			Shirt_on();
			if (otmp) curse(otmp);
		}

		else if (is_suit(otmp)) {
			if (uskin) skinback(FALSE);
			if (uarm) remove_worn_item(uarm, TRUE);
			setworn(otmp, W_ARM);
			Armor_on();
			if (otmp) curse(otmp);
		}

		if ( (is_nastygraystone(otmp) || is_feminismstone(otmp)) ) {
			if (!rn2(3)) otmp->cursed = otmp->hvycurse = TRUE;
			if (!rn2(3)) otmp->cursed = otmp->stckcurse = TRUE;
		}

		if (ArtificialXtra) {
			if (!rn2(2)) {
				otmp->cursed = otmp->hvycurse = TRUE;
				if (!rn2(5)) otmp->prmcurse = TRUE;
			}
			if (!rn2(2)) {
				otmp->cursed = otmp->stckcurse = TRUE;
			}
		}

	}

}

/*
 * Returns the full name (with articles and correct capitalization) of an
 * artifact named "name" if one exists, or NULL, it not.
 * The given name must be rather close to the real name for it to match.
 * The object type of the artifact is returned in otyp if the return value
 * is non-NULL.
 */
const char*
artifact_name(name, otyp)
const char *name;
int *otyp;
{
    register const struct artifact *a;
    register const char *aname;

    if(!strncmpi(name, "the ", 4)) name += 4;
    if(!strncmpi(name, "poisoned ", 9)) name += 9;

    for (a = artilist+1; a->otyp; a++) {
	aname = a->name;
	if(!strncmpi(aname, "the ", 4)) aname += 4;
	if(!strcmpi(name, aname)) {
	    *otyp = a->otyp;
	    return a->name;
	}
    }

    return (char *)0;
}

boolean
exist_artifact(otyp, name)
register int otyp;
register const char *name;
{
	register const struct artifact *a;
	register boolean *arex;

	if (otyp && *name)
	    for (a = artilist+1,arex = artiexist+1; a->otyp; a++,arex++)
		if ((int) a->otyp == otyp && !strcmp(a->name, name))
		    return *arex;
	return FALSE;
}

void
artifact_exists(otmp, name, mod)
register struct obj *otmp;
register const char *name;
register boolean mod;
{
	register const struct artifact *a;

	boolean artimatch = FALSE;

	if (otmp && *name)
	    for (a = artilist+1; a->otyp; a++) {

		artimatch = FALSE;
		if (a->otyp == otmp->otyp) artimatch = TRUE;
		if (a->otyp == WORM_TOOTH && otmp->otyp == CRYSKNIFE) artimatch = TRUE;
		if (a->otyp == CRYSKNIFE && otmp->otyp == WORM_TOOTH) artimatch = TRUE;

		if (artimatch && !strcmp(a->name, name)) {
		    register int m = a - artilist;
		    otmp->oartifact = (/*char*/int)(mod ? m : 0);

		    if (otmp && otmp->oartifact == ART_NOOBNOOBNOOB && Role_if(PM_NOOB_MODE_BARB)) {
			FemaleTrapCharlotte |= FROMOUTSIDE;
			if (!FemtrapActiveRuth) {
				pline("The feminism power compels you because you're such a noob...");
				pline("Watch out, the Bang Gang is considering you a target. They're coming for you, and they have some tricks and traps ready.");
			}
		    }

		    if (otmp && otmp->oartifact == ART_SUK_IT____) {
			NoDropsEffect |= FROMOUTSIDE;
			pline("You can hear a faint cackle that seems to come from Lady Galadriel. She says: 'haha suk it feanor :-)'");
		    }

		    if (otmp && otmp->oartifact == ART_VADER_S_CHARGE) otmp->age += rnz(5000);
		    if (otmp && otmp->oartifact == ART_TAVION_S_CHARGE) otmp->age += rnz(5000);
		    if (otmp && otmp->oartifact == ART_DURATEX) otmp->age += 4000;
		    if (otmp && otmp->oartifact == ART_EASTERGA) otmp->age += 10000;
		    if (otmp && otmp->oartifact == ART_BURNER_DREAM) otmp->age += 2000;
		    if (otmp && otmp->oartifact == ART_SUPERGRAB) otmp->age += rnz(10000);
		    if (otmp && otmp->oartifact == ART_GIMLI_S_SECRET_TOOL) otmp->age += rnz(15000);
		    if (otmp && otmp->oartifact == ART_OWENER) otmp->age = 0;
		    if (otmp && otmp->oartifact == ART_OUT_OILED) otmp->age = 0;
		    if (otmp && otmp->oartifact == ART_PSEUDO_MAGIC_LAMP) {
			otmp->age *= 10;
			otmp->age += rnz(10000);
		    }
		    if (otmp && otmp->oartifact == ART_MYSTERIOUS_SPIKES) {
			otmp->quan = 1;
			otmp->owt = weight(otmp);
			}
		    if (otmp && otmp->oartifact == ART_BUS_ERROR) {
			otmp->quan = 1;
			otmp->owt = weight(otmp);
			}
		    if (otmp && otmp->oartifact == ART_DOGGOTRAINER) {
			otmp->quan += 99;
			otmp->owt = weight(otmp);
			}
		    if (otmp && otmp->oartifact == ART_HOL_ON_MAN) {
			otmp->quan = 1;
			otmp->owt = weight(otmp);
			}
		    if (otmp && otmp->oartifact == ART_RIDGET_PHASTO) {
			otmp->quan = 1;
			otmp->owt = weight(otmp);
			}
		    if (otmp && otmp->oartifact == ART_RAGGO_S_ROCK) {
			otmp->quan = 1;
			otmp->owt = weight(otmp);
			}
		    if (otmp && otmp->oartifact == ART_SIEGFRIED_S_DEATHBOLT) {
			otmp->quan = 1;
			otmp->owt = weight(otmp);
			}
		    if (otmp && otmp->oartifact == ART_SIGMUND_S_SMALL_LOAD) {
			otmp->quan = 1;
			otmp->owt = weight(otmp);
			}
		    if (otmp && otmp->oartifact == ART_GNALLBUY) {
			otmp->quan += 4;
			otmp->owt = weight(otmp);
			}
		    if (otmp && otmp->oartifact == ART_LU_NU_SEV) {
			otmp->quan += 6;
			otmp->owt = weight(otmp);
			}
		    if (otmp && otmp->oartifact == ART_CHENGORM) {
			otmp->quan += 2;
			otmp->owt = weight(otmp);
			}
		    if (otmp && otmp->oartifact == ART_KURPGURP) {
			otmp->quan += 1;
			otmp->owt = weight(otmp);
			}
		    if (otmp && otmp->oartifact == ART_FILLPILL) {
			otmp->quan += 20;
			otmp->owt = weight(otmp);
			}
		    if (otmp && otmp->oartifact == ART_SYKES_S_BOTTOMLESS_SUPPLY) {
			otmp->quan += rnz(50);
			otmp->owt = weight(otmp);
			}
		    if (otmp && otmp->oartifact == ART_GLASSES_COLLECTION) {
			otmp->quan += rnd(50);
			otmp->owt = weight(otmp);
			}
		    if (otmp && otmp->oartifact == ART_LIGHTBLUE_ELVEN_COLOR) {
			otmp->quan += rnd(4);
			otmp->owt = weight(otmp);
			uncurse_completely(otmp, TRUE);
			bless(otmp);
			}
		    if (otmp && otmp->oartifact == ART_DELIA_S_TENDERCHUNK) {
			otmp->spe *= 10;
			u.tempsuperfemtrap_claudia += 25000;
			pline("Suddenly you feel a little confused, and also feel like stroking the sexy butt cheeks of a woman in wooden sandals.");
			}
		    if (otmp && otmp->oartifact == ART_LOW_HEAP) {
			otmp->quan += rn1(50, 50);
			otmp->owt = weight(otmp);
			}
		    if (otmp && otmp->oartifact == ART_ENDLESS_TREEFALL) {
			otmp->quan += rnz(100);
			otmp->owt = weight(otmp);
			}
		    if (otmp && otmp->oartifact == ART_FIREFIRM) {
			otmp->oerodeproof = TRUE;
			}
		    if (otmp && otmp->oartifact == ART_WORTH_CHECKING_OUT && otmp->spe == 0) {
			if (rn2(2)) otmp->spe = -rne(Race_if(PM_LISTENER) ? 3 : 2);
			else otmp->spe = rne(Race_if(PM_LISTENER) ? 3 : 2);
			}
		    if (otmp && otmp->oartifact == ART_INSTANALATER) {
			RecurringAmnesia += rnz(5000);
		    }
		    if (otmp && otmp->oartifact == ART___EJOHM_V_Y_EJOHM_V_Y_EJOH) {
			pline((FunnyHallu || Confusion) ?	"Oops! Alarm:" : "Oops! Here is alarm!");
			aggravate();
		    }
		    if (otmp && otmp->oartifact == ART_SUDDEN_MEMORY_FAILURE) {
			MemoryLoss += rnz(10000);
			AntiswitchBug += rnz(10000);
		    }
		    if (otmp && otmp->oartifact == ART_FRACTURED_CODEX) {

			if (Aggravate_monster) {
				u.aggravation = 1;
				reset_rndmonst(NON_PM);
			}

			int fracturing = 10;
			while (fracturing > 0) {
				fracturing--;
				(void) makemon((struct permonst *)0, 0, 0, NO_MM_FLAGS);
				(void) makemon(&mons[PM_ITEM_MASTER], 0, 0, NO_MM_FLAGS);
				makerandomtrap(TRUE);
			}

			u.aggravation = 0;
		    }
		    if (otmp && otmp->oartifact == ART_SOLOMON_S_KEY_OF_WISDOM) {
			int pm;
		      register struct monst *solodemon;
			pm = rn2(2) ? dprince(rn2((int)A_LAWFUL+2) - 1) : dlord(rn2((int)A_LAWFUL+2) - 1);
			if (pm >= PM_ORCUS && pm <= PM_DEMOGORGON) u.conclusiocount++;
			if (pm && (pm != NON_PM)) {
				solodemon = makemon(&mons[pm], 0, 0, MM_ADJACENTOK|NO_MINVENT);
				if (solodemon) {
					solodemon->mhp = (solodemon->mhpmax / 10);
					if (solodemon->mhp < 1) solodemon->mhp = 1;
					solodemon->mcansee = 0;
					solodemon->mblinded = 100;
					solodemon->mstun = 1;
					solodemon->mconf = 1;
				}
			}

		    }
		    if (otmp && otmp->oartifact == ART_TOME_OF______TONGUES) {
			u.tempantimagic33 += 10000;
			FilteringBug += rnz(10000);
			pline("It seems that the air is filled with an anti-magical aura.");
		    }
		    if (otmp && otmp->oartifact == ART_ENTROPY_S_LEDGER) {
			register struct monst *nexusmon, *nextmon;
			int entropymons = 0;

			for(nexusmon = fmon; nexusmon; nexusmon = nextmon) {
			    nextmon = nexusmon->nmon; /* trap might kill mon */
			    if (DEADMONSTER(nexusmon)) continue;

			    if (!rn2(5)) entropymons++;

			    if (!rn2(10)) {
				monkilled(nexusmon, "", AD_PHYS);
			    }
			}

			while (entropymons > 0) {
				entropymons--;
				(void) makemon((struct permonst *)0, 0, 0, MM_ADJACENTOK|MM_MAYSLEEP);
			}

		    }

		    if (otmp && otmp->oartifact == ART_CELESTIAL_CODEX) {
			incr_itimeout(&HReflecting, 1);
			int randsolarbeams = 25;
			You("notice a constant ringing sound!");
			register int mapendx, mapendy;
			int dirx, diry;
			while (randsolarbeams > 0) {
				randsolarbeams--;

				mapendx = rnd(COLNO-1);
				mapendy = rn2(ROWNO);
				dirx = rn2(3) - 1;
				diry = rn2(3) - 1;
				if(dirx != 0 || diry != 0)
					buzz(18, 6, mapendx, mapendy, dirx, diry); /* solar beam */
			}
		    }

		    if (otmp && otmp->oartifact == ART_SCRIPTURE_OF_THE_SILENT_CH) {
			u.tempantimagic10 += 5000;
			You_feel("the presence of a weak antimagic aura.");
		    }

		    if (otmp && otmp->oartifact == ART_SEFER_RAZIEL) {
			register struct monst *nexusmon, *nextmon;

			for(nexusmon = fmon; nexusmon; nexusmon = nextmon) {
			    nextmon = nexusmon->nmon; /* trap might kill mon */
			    if (DEADMONSTER(nexusmon)) continue;

			    if (!is_demon(nexusmon->data) && !is_undead(nexusmon->data)) continue;

			    nexusmon->mflee = TRUE;
			}
			summon_minion(A_LAWFUL, TRUE);
			pline("A servant of law appears!");
		    }
		    if (otmp && otmp->oartifact == ART_NEVERNONMOVE_BOSSFIGHT) {
			u.tempnevernmbf += rnz(25000);
			u.nmbfturns = moves;
			u.nmbfturnactive = moves;
			u.nmbfx = u.ux;
			u.nmbfy = u.uy;
			pline("Welcome to the Never-Non-Move Bossfight! You'll have to fight boss monsters more often now, and if you always move at least once every 2 turns, your AC will slowly go up. But if you ever stand still for two turns straight, the AC bonus will be reset to zero and has to be built up again.");
		    }

		    if (otmp && otmp->oartifact == ART_NUKA_ROLL) {
			int nukaroll = rnd(110); /* keyword: "marlena" */

			u.tempnukaefftype = nukaroll;
			u.tempnukaeffect += rnz(5000);

			pline_The("bottle of Nuka Cola is named %s today!", feminismtrapname(nukaroll));

			lesshungry(500);
		    }

		    if (otmp && otmp->oartifact == ART_KARLIAH_S_NUKA_BREAK) {
			int nukaroll = rnd(110); /* keyword: "marlena" */

			u.tempnukaefftype = nukaroll;
			u.tempnukaeffect += 50000;

			pline_The("bottle of Nuka Cola is named %s today!", feminismtrapname(nukaroll));

			lesshungry(500);
		    }

		    if (otmp && otmp->oartifact == ART_ABRADED_FULLY) {
			otmp->oeroded = otmp->oeroded2 = 3;
		    }

		    if (otmp && otmp->oartifact == ART_MARLOWE_S_CAMEL) {
			if (P_MAX_SKILL(P_RIDING) == P_ISRESTRICTED) {
				unrestrict_weapon_skill(P_RIDING);
				P_MAX_SKILL(P_RIDING) = P_BASIC;
				pline("You can now learn the riding skill!");
			}
		    }

		    if (otmp && otmp->oartifact == ART_HEIGHTBOOST) {
			if (P_MAX_SKILL(P_RIDING) == P_ISRESTRICTED) {
				unrestrict_weapon_skill(P_RIDING);
				P_MAX_SKILL(P_RIDING) = P_BASIC;
				pline("You can now learn the riding skill!");
			}
		    }

		    if (otmp && otmp->oartifact == ART_EVERYTHING_A_PRINCESS_NEED) {
			if (P_MAX_SKILL(P_RIDING) == P_ISRESTRICTED) {
				unrestrict_weapon_skill(P_RIDING);
				P_MAX_SKILL(P_RIDING) = P_BASIC;
				pline("You can now learn the riding skill!");
			}
			if (P_MAX_SKILL(P_GENERAL_COMBAT) == P_ISRESTRICTED) {
				unrestrict_weapon_skill(P_GENERAL_COMBAT);
				P_MAX_SKILL(P_GENERAL_COMBAT) = P_BASIC;
				pline("You can now learn the general combat skill!");
			}
			if (P_MAX_SKILL(P_BODY_ARMOR) == P_ISRESTRICTED) {
				unrestrict_weapon_skill(P_BODY_ARMOR);
				P_MAX_SKILL(P_BODY_ARMOR) = P_BASIC;
				pline("You can now learn the body armor skill!");
			}
			if (P_MAX_SKILL(P_MISSILE_WEAPONS) == P_ISRESTRICTED) {
				unrestrict_weapon_skill(P_MISSILE_WEAPONS);
				P_MAX_SKILL(P_MISSILE_WEAPONS) = P_BASIC;
				pline("You can now learn the missile weapons skill!");
			}
		    }

		    if (otmp && otmp->oartifact == ART_MARCO_S_SURPRISE) {
			if (P_MAX_SKILL(P_RIDING) == P_ISRESTRICTED) {
				unrestrict_weapon_skill(P_RIDING);
				P_MAX_SKILL(P_RIDING) = P_BASIC;
				pline("You can now learn the riding skill!");
			}
		    }

		    if (otmp && otmp->oartifact == ART_STONESMASH) {
			otmp->enchantment = WEAPEGO_SLAY_XORN;
		    }

		    if (otmp && otmp->oartifact == ART_PEER_CLEAR) {
			otmp->spe += 10;
		    }
		    if (otmp && otmp->oartifact == ART_MEDIEVAL_MELENNIN_FARE) {
			otmp->spe += rn1(3,3);
		    }
		    if (otmp && otmp->oartifact == ART_GREAT_GROUND_ATTACK) {
			otmp->spe += 20;
		    }
		    if (otmp && otmp->oartifact == ART_SARUMAN_S_ALWAYS_VISION) {
			otmp->spe += rnz(25);
		    }

		    if (otmp && otmp->oartifact == ART____DEETREKS) {
			int deetrekamount = 50;
			while (deetrekamount > 0) {
				int attempts = 50000;
				deetrekamount--;

				coord cc;

				cc.x = rn1(COLNO-3,2);
				cc.y = rn2(ROWNO);

				while (attempts > 0 && !ACCESSIBLE(levl[cc.x][cc.y].typ)) {
					attempts--;
					cc.x = rn1(COLNO-3,2);
					cc.y = rn2(ROWNO);
				}

				if (isok(cc.x, cc.y)) {
					(void) mksobj_at(HAIRCLIP, cc.x, cc.y, TRUE, FALSE, FALSE);
				}
			}
		    }

		    if (otmp && otmp->oartifact == ART_THREE_OF_CHARM) {
			int deetrekamount = 2;
			while (deetrekamount > 0) {
				int attempts = 50000;
				deetrekamount--;

				coord cc;

				cc.x = rn1(COLNO-3,2);
				cc.y = rn2(ROWNO);

				while (attempts > 0 && !ACCESSIBLE(levl[cc.x][cc.y].typ)) {
					attempts--;
					cc.x = rn1(COLNO-3,2);
					cc.y = rn2(ROWNO);
				}

				if (isok(cc.x, cc.y)) {
					(void) mksobj_at(otmp->otyp, cc.x, cc.y, TRUE, FALSE, FALSE);
				}
			}
		    }

		    if (otmp && otmp->oartifact == ART_SUCH_A_CUTE_ASIAN_GIRL_) {
			if (!FemtrapActiveRuth) pline("Oh no, the master of nasty traps is laying out her snares to get you!");
			FemaleTrapArabella += rnz(50000);
		    }

		    if (otmp && otmp->oartifact == ART_SABINE_S_UNBUNDLING) {
			if (!FemtrapActiveRuth) pline("You're afraid that the girls will kick you in the back of your %s!", body_part(HEAD));
			FemaleTrapSabine |= FROMOUTSIDE;
		    }

		    if (otmp && otmp->oartifact == ART_W_W_W_W_W_W_W_W_W_W_W_) {
			pline("W-w-w-w-w-w-w-w-w-w-w!");
			register struct monst *wwmtmp;
			for (wwmtmp = fmon; wwmtmp; wwmtmp = wwmtmp->nmon) {
				if (DEADMONSTER(wwmtmp)) continue;
				if (wwmtmp->mhp > 1) {
					wwmtmp->mhp /= 10;
					if (wwmtmp->mhp < 1) wwmtmp->mhp = 1;
				}
			}
		    }

		    if (otmp && otmp->oartifact == ART_IRINA_S_GLASS_SUPPLY) {
			if (!FemtrapActiveRuth) pline("You'll have to fight a whole lot of women's shoes.");
			FemaleTrapIrina += rnz(20000);
			otmp->quan += 24;
			otmp->owt = weight(otmp);
		    }
		    if (otmp && otmp->oartifact == ART_HAVANA_BODEGA) {
			otmp->quan += 4;
			otmp->owt = weight(otmp);
		    }
		    if (otmp && otmp->oartifact == ART_URANIUM_GLASS) {
			uncurse_completely(otmp, TRUE);
			bless(otmp);
		    }
		    if (otmp && otmp->oartifact == ART_DARKER_THAN_OPAQUE) {
			curse(otmp);
			otmp->hvycurse = TRUE;
		    }
		    if (otmp && otmp->oartifact == ART_WATERHOLE_NO__) {
			if (isok(u.ux, u.uy)) {
				(void) mksobj_at(POT_WATER, u.ux, u.uy, TRUE, FALSE, FALSE);
				You("stumble upon a bottle of water!");
			}
		    }
		    if (otmp && otmp->oartifact == ART_WATERGETTING) {
			int attempts = 50000;
			
			coord cc;

			cc.x = rn1(COLNO-3,2);
			cc.y = rn2(ROWNO);

			while (attempts > 0 && !ACCESSIBLE(levl[cc.x][cc.y].typ)) {
				attempts--;
				cc.x = rn1(COLNO-3,2);
				cc.y = rn2(ROWNO);
			}

			if (isok(cc.x, cc.y)) {
				(void) mksobj_at(SCR_FLOOD, cc.x, cc.y, TRUE, FALSE, FALSE);
			}
		    }

		    if (otmp && otmp->oartifact == ART_ARMANDO_S_DRIVING_FORCE) {
			if (P_MAX_SKILL(P_FIREARM) == P_ISRESTRICTED) {

				register struct obj *godotartifact;
				godotartifact = mksobj(artilist[ART_GODOT_S_SUIT_SHOES].otyp, TRUE, FALSE, FALSE);
				if (godotartifact) {
					godotartifact = onameX(godotartifact, artiname(ART_GODOT_S_SUIT_SHOES));
					(void) pickup_object(godotartifact, godotartifact->quan, TRUE, TRUE);
					if (uarmf) remove_worn_item(uarmf, TRUE);
					setworn(godotartifact, W_ARMF);
					Boots_on();
					if (godotartifact) curse(godotartifact);
				}

				unrestrict_weapon_skill(P_FIREARM);
				P_MAX_SKILL(P_FIREARM) = P_BASIC;
				pline("You can now learn the firearms skill!");
			}
			if (P_MAX_SKILL(P_GUN_CONTROL) == P_ISRESTRICTED) {

				register struct obj *godotartifact;
				godotartifact = mksobj(artilist[ART_GODOT_S_INFRARED_MASK].otyp, TRUE, FALSE, FALSE);
				if (godotartifact) {
					godotartifact = onameX(godotartifact, artiname(ART_GODOT_S_INFRARED_MASK));
					(void) pickup_object(godotartifact, godotartifact->quan, TRUE, TRUE);
					if (uarmh) remove_worn_item(uarmh, TRUE);
					setworn(godotartifact, W_ARMH);
					Helmet_on();
					if (godotartifact) curse(godotartifact);
				}

				unrestrict_weapon_skill(P_GUN_CONTROL);
				P_MAX_SKILL(P_GUN_CONTROL) = P_BASIC;
				pline("You can now learn the gun control skill!");
			}
			if (P_MAX_SKILL(P_DJEM_SO) == P_ISRESTRICTED) {

				register struct obj *godotartifact;
				godotartifact = mksobj(artilist[ART_GODOT_S_COFFEE_SUPPLY].otyp, TRUE, FALSE, FALSE);
				if (godotartifact) {
					godotartifact = onameX(godotartifact, artiname(ART_GODOT_S_COFFEE_SUPPLY));
					(void) pickup_object(godotartifact, godotartifact->quan, TRUE, TRUE);
					if (uarmc) remove_worn_item(uarmc, TRUE);
					setworn(godotartifact, W_ARMC);
					Cloak_on();
					if (godotartifact) curse(godotartifact);
				}

				unrestrict_weapon_skill(P_DJEM_SO);
				P_MAX_SKILL(P_DJEM_SO) = P_BASIC;
				pline("You can now learn the form V (Djem So) skill!");
			}
			if (P_MAX_SKILL(P_HAMMER) == P_ISRESTRICTED) {

				register struct obj *godotartifact;
				godotartifact = mksobj(artilist[ART_GODOT_S_DESK_SLAM].otyp, TRUE, FALSE, FALSE);
				if (godotartifact) {
					godotartifact = onameX(godotartifact, artiname(ART_GODOT_S_DESK_SLAM));
					(void) pickup_object(godotartifact, godotartifact->quan, TRUE, TRUE);
					if (uarmg) remove_worn_item(uarmg, TRUE);
					setworn(godotartifact, W_ARMG);
					Gloves_on();
					if (godotartifact) curse(godotartifact);
				}

				unrestrict_weapon_skill(P_HAMMER);
				P_MAX_SKILL(P_HAMMER) = P_BASIC;
				pline("You can now learn the hammer skill!");
			}

		    }

		    if (otmp && otmp->oartifact == ART_MY_CRUDE_DISTORTION) {
			u.antitelespelltimeout += rnz(1000);
			pline("An anti-teleportation field has been activated!");
		    }

		    if (otmp && otmp->oartifact == ART_CHANGE_CHANGE_CHANGE_CHANG) {
			incr_itimeout(&HWildWeatherEffect, rnz(25000));
			pline_The("weather starts changing randomly!");
		    }

		    if (otmp && otmp->oartifact == ART_WORLD_WILL_BE_REDONE_BY_A_) {
			makemon(&mons[PM_FEMALE_SYMBOL], 0, 0, MM_ADJACENTOK);
		    }

		    if (otmp && otmp->oartifact == ART_DEMO_HAS_BOGUS_NUMBER_OF_D) {
			u.tempnoctrlp += rnz(5000);
		    }

		    if (otmp && otmp->oartifact == ART_NINER) {
			otmp->spe += 9;
		    }
		    if (otmp && otmp->oartifact == ART_POMPOUS_INGENIATE_ART) {
			otmp->spe *= 2;
		    }
		    if (otmp && otmp->oartifact == ART_DSCHUEUEUEUEUEUE___) {
			if ((u.weapon_slots < 1) && u.skills_advanced) {
				You_feel("a permament loss of skill knowledge!");
				lose_last_spent_skill(); /* no refund */
			} else if (u.weapon_slots > 0) {
				u.weapon_slots--;
				You_feel("a permament loss of skill knowledge!");
			}

		    }
		    if (otmp && otmp->oartifact == ART_FEELDRAWERLOAD) {
			if (otmp->spe > 0) otmp->spe *= 3;
			otmp->spe += rnd(5);
		    }

		    if (otmp && otmp->oartifact == ART_DALETO) {
			otmp->oerodeproof = TRUE;
			uncurse_completely(otmp, TRUE);
			otmp->blessed = TRUE;
		    }

		    if (otmp && otmp->oartifact == ART_TOTAL_GAMBLE) {
			int gambleskill = randomgoodskill();
			if (P_ADVANCE(gambleskill) < 19) {
				P_MAX_SKILL(gambleskill) = P_ISRESTRICTED;
				You("are now restricted in %s!", wpskillname(gambleskill));
			} else if (P_ADVANCE(gambleskill) < 159) {
				P_MAX_SKILL(gambleskill) = P_BASIC;
				Your("%s skill is now capped at Basic!", wpskillname(gambleskill));
			} else if (P_ADVANCE(gambleskill) < 539) {
				P_MAX_SKILL(gambleskill) = P_SKILLED;
				Your("%s skill is now capped at Skilled!", wpskillname(gambleskill));
			} else if (P_ADVANCE(gambleskill) < 1279) {
				P_MAX_SKILL(gambleskill) = P_EXPERT;
				Your("%s skill is now capped at Expert!", wpskillname(gambleskill));
			} else if (P_ADVANCE(gambleskill) < 2499) {
				P_MAX_SKILL(gambleskill) = P_MASTER;
				Your("%s skill is now capped at Master!", wpskillname(gambleskill));
			} else if (P_ADVANCE(gambleskill) < 4319) {
				P_MAX_SKILL(gambleskill) = P_GRAND_MASTER;
				Your("%s skill is now capped at Grand Master!", wpskillname(gambleskill));
			} else {
				P_MAX_SKILL(gambleskill) = P_SUPREME_MASTER;
				Your("%s skill is now capped at Supreme Master!", wpskillname(gambleskill));
			}	

			skill_sanity_check(gambleskill);
		    }

		    if (otmp && otmp->oartifact == ART_VERTICALITY_CHANGE) {
				int tryct, tryct2, i;
				int upordownskill;

				upordownskill = randomgoodskill();
				boolean will_go_up = rn2(2);

				if (will_go_up) {
					if (P_MAX_SKILL(upordownskill) == P_SUPREME_MASTER) {
						pline("Somehow, nothing happens.");
					} else if (P_MAX_SKILL(upordownskill) == P_GRAND_MASTER) {
						P_MAX_SKILL(upordownskill) = P_SUPREME_MASTER;
						pline("Your knowledge of the %s skill increases.", wpskillname(upordownskill));
					} else if (P_MAX_SKILL(upordownskill) == P_MASTER) {
						P_MAX_SKILL(upordownskill) = P_GRAND_MASTER;
						pline("Your knowledge of the %s skill increases.", wpskillname(upordownskill));
					} else if (P_MAX_SKILL(upordownskill) == P_EXPERT) {
						P_MAX_SKILL(upordownskill) = P_MASTER;
						pline("Your knowledge of the %s skill increases.", wpskillname(upordownskill));
					} else if (P_MAX_SKILL(upordownskill) == P_SKILLED) {
						P_MAX_SKILL(upordownskill) = P_EXPERT;
						pline("Your knowledge of the %s skill increases.", wpskillname(upordownskill));
					} else if (P_MAX_SKILL(upordownskill) == P_BASIC) {
						P_MAX_SKILL(upordownskill) = P_SKILLED;
						pline("Your knowledge of the %s skill increases.", wpskillname(upordownskill));
					} else if (P_MAX_SKILL(upordownskill) == P_ISRESTRICTED) {
						unrestrict_weapon_skill(upordownskill);
						pline("You can now learn the %s skill.", wpskillname(upordownskill));
					}
				} else {

					if (P_MAX_SKILL(upordownskill) == P_ISRESTRICTED) {
						P_ADVANCE(upordownskill) = 0;
						You("lost some hidden skill training.");
					} else if (P_MAX_SKILL(upordownskill) == P_BASIC) {
						P_MAX_SKILL(upordownskill) = P_ISRESTRICTED;
						pline("You lose all knowledge of the %s skill!", wpskillname(upordownskill));
						P_ADVANCE(upordownskill) = 0;
					} else if (P_MAX_SKILL(upordownskill) == P_SKILLED) {
						P_MAX_SKILL(upordownskill) = P_BASIC;
						pline("You lose some knowledge of the %s skill!", wpskillname(upordownskill));
					} else if (P_MAX_SKILL(upordownskill) == P_EXPERT) {
						P_MAX_SKILL(upordownskill) = P_SKILLED;
						pline("You lose some knowledge of the %s skill!", wpskillname(upordownskill));
					} else if (P_MAX_SKILL(upordownskill) == P_MASTER) {
						P_MAX_SKILL(upordownskill) = P_EXPERT;
						pline("You lose some knowledge of the %s skill!", wpskillname(upordownskill));
					} else if (P_MAX_SKILL(upordownskill) == P_GRAND_MASTER) {
						P_MAX_SKILL(upordownskill) = P_MASTER;
						pline("You lose some knowledge of the %s skill!", wpskillname(upordownskill));
					} else if (P_MAX_SKILL(upordownskill) == P_SUPREME_MASTER) {
						P_MAX_SKILL(upordownskill) = P_GRAND_MASTER;
						pline("You lose some knowledge of the %s skill!", wpskillname(upordownskill));
					}

					skill_sanity_check(upordownskill);

				}

		    }

		    if (otmp && otmp->oartifact == ART_DICEBOWL) {
				int tryct, tryct2, i;
				int randomizeskill;

				randomizeskill = randomgoodskill();

				/* if the skill's cap is lower than expert, then its new cap can't be higher than skilled
				 * if it's at least expert, the new cap can't be lower than expert */

				if (P_MAX_SKILL(randomizeskill) < P_EXPERT) {
					if (rn2(2)) {
						if (P_MAX_SKILL(randomizeskill) >= P_BASIC) {
							P_MAX_SKILL(randomizeskill) = P_ISRESTRICTED;
							P_ADVANCE(randomizeskill) = 0;
						}
						P_MAX_SKILL(randomizeskill) = P_ISRESTRICTED;
						pline("Your %s skill is now restricted!", wpskillname(randomizeskill));
					} else if (rn2(3)) {
						if (P_MAX_SKILL(randomizeskill) == P_ISRESTRICTED) {
							unrestrict_weapon_skill(randomizeskill);
							P_MAX_SKILL(randomizeskill) = P_BASIC;
						}
						P_MAX_SKILL(randomizeskill) = P_BASIC;
						pline("Your %s skill is now capped at basic!", wpskillname(randomizeskill));
					} else {
						if (P_MAX_SKILL(randomizeskill) == P_ISRESTRICTED) {
							unrestrict_weapon_skill(randomizeskill);
							P_MAX_SKILL(randomizeskill) = P_SKILLED;
						}
						P_MAX_SKILL(randomizeskill) = P_SKILLED;
						pline("Your %s skill is now capped at skilled!", wpskillname(randomizeskill));
					}
				} else {
					if (!rn2(100)) {
						P_MAX_SKILL(randomizeskill) = P_SUPREME_MASTER;
						pline("Your %s skill is now capped at supreme master!", wpskillname(randomizeskill));
					} else if (!rn2(10)) {
						P_MAX_SKILL(randomizeskill) = P_GRAND_MASTER;
						pline("Your %s skill is now capped at grand master!", wpskillname(randomizeskill));
					} else if (!rn2(2)) {
						P_MAX_SKILL(randomizeskill) = P_MASTER;
						pline("Your %s skill is now capped at master!", wpskillname(randomizeskill));
					} else {
						P_MAX_SKILL(randomizeskill) = P_EXPERT;
						pline("Your %s skill is now capped at expert!", wpskillname(randomizeskill));
					}
				}

				skill_sanity_check(randomizeskill);

		    }

		    if (otmp && otmp->oartifact == ART_SWAPPENWAP) {
				int tempswapvalue;
				int tempswapvalue2;
				int tryct, tryct2, i;
				int swapskill1, swapskill2;

				swapskill1 = randomgoodskill();
skillswapredo:
				swapskill2 = randomgoodskill();
				if (swapskill1 == swapskill2) goto skillswapredo;

				if (P_MAX_SKILL(swapskill1) == P_MAX_SKILL(swapskill2)) {
					tempswapvalue = P_ADVANCE(swapskill1);
					tempswapvalue2 = P_ADVANCE(swapskill2);
					P_ADVANCE(swapskill1) = tempswapvalue2;
					P_ADVANCE(swapskill2) = tempswapvalue;

					pline("Your training for the %s and %s skills was swapped.", wpskillname(swapskill1), wpskillname(swapskill2));

					skill_sanity_check(swapskill1);
					skill_sanity_check(swapskill2);
				} else {
					tempswapvalue = P_MAX_SKILL(swapskill1);
					tempswapvalue2 = P_MAX_SKILL(swapskill2);
					P_MAX_SKILL(swapskill1) = tempswapvalue2;
					P_MAX_SKILL(swapskill2) = tempswapvalue;

					if (P_SKILL(swapskill1) == P_ISRESTRICTED && P_MAX_SKILL(swapskill1) >= P_BASIC) {
						P_SKILL(swapskill1) = P_UNSKILLED;
						P_ADVANCE(swapskill1) = 0;
					}
					if (P_SKILL(swapskill2) == P_ISRESTRICTED && P_MAX_SKILL(swapskill2) >= P_BASIC) {
						P_SKILL(swapskill2) = P_UNSKILLED;
						P_ADVANCE(swapskill2) = 0;
					}

					pline("Your caps for the %s and %s skills were swapped.", wpskillname(swapskill1), wpskillname(swapskill2));

					skill_sanity_check(swapskill1);
					skill_sanity_check(swapskill2);
				}
		    }

		    if (otmp && otmp->oartifact == ART_PERPLEX_PERSPECTIVE) {
				int tempswapvalue;
				int tempswapvalue2;
				int tryct, tryct2, i;
				int swapskill1, swapskill2;

				swapskill1 = P_SLING;
skillswapredoX:
				swapskill2 = randomgoodskill();
				if (swapskill1 == swapskill2) goto skillswapredoX;

				if (P_MAX_SKILL(swapskill1) == P_MAX_SKILL(swapskill2)) {
					tempswapvalue = P_ADVANCE(swapskill1);
					tempswapvalue2 = P_ADVANCE(swapskill2);
					P_ADVANCE(swapskill1) = tempswapvalue2;
					P_ADVANCE(swapskill2) = tempswapvalue;

					pline("Your training for the %s and %s skills was swapped.", wpskillname(swapskill1), wpskillname(swapskill2));

					skill_sanity_check(swapskill1);
					skill_sanity_check(swapskill2);
				} else {
					tempswapvalue = P_MAX_SKILL(swapskill1);
					tempswapvalue2 = P_MAX_SKILL(swapskill2);
					P_MAX_SKILL(swapskill1) = tempswapvalue2;
					P_MAX_SKILL(swapskill2) = tempswapvalue;

					if (P_SKILL(swapskill1) == P_ISRESTRICTED && P_MAX_SKILL(swapskill1) >= P_BASIC) {
						P_SKILL(swapskill1) = P_UNSKILLED;
						P_ADVANCE(swapskill1) = 0;
					}
					if (P_SKILL(swapskill2) == P_ISRESTRICTED && P_MAX_SKILL(swapskill2) >= P_BASIC) {
						P_SKILL(swapskill2) = P_UNSKILLED;
						P_ADVANCE(swapskill2) = 0;
					}

					pline("Your caps for the %s and %s skills were swapped.", wpskillname(swapskill1), wpskillname(swapskill2));

					skill_sanity_check(swapskill1);
					skill_sanity_check(swapskill2);
				}

				if (P_MAX_SKILL(P_SLING) == P_ISRESTRICTED) {
					unrestrict_weapon_skill(P_SLING);
				} else if (P_MAX_SKILL(P_SLING) == P_UNSKILLED) {
					unrestrict_weapon_skill(P_SLING);
					P_MAX_SKILL(P_SLING) = P_BASIC;
				} else if (P_MAX_SKILL(P_SLING) == P_BASIC) {
					P_MAX_SKILL(P_SLING) = P_SKILLED;
				} else if (P_MAX_SKILL(P_SLING) == P_SKILLED) {
					P_MAX_SKILL(P_SLING) = P_EXPERT;
				} else if (P_MAX_SKILL(P_SLING) == P_EXPERT) {
					P_MAX_SKILL(P_SLING) = P_MASTER;
				} else if (P_MAX_SKILL(P_SLING) == P_MASTER) {
					P_MAX_SKILL(P_SLING) = P_GRAND_MASTER;
				} else if (P_MAX_SKILL(P_SLING) == P_GRAND_MASTER) {
					P_MAX_SKILL(P_SLING) = P_SUPREME_MASTER;
				}
		    }

		    if (otmp && otmp->oartifact == ART_PREMATURE_RADIO_TRANSMISSI) {
			u.enclaveactive = TRUE; /* no message (intentional) --Amy */
		    }

		    if (otmp && otmp->oartifact == ART_ENCLAVE_COFFER) {
			u.enclaveactive = TRUE; /* no message (intentional) --Amy */

			if (Aggravate_monster) {
				u.aggravation = 1;
				reset_rndmonst(NON_PM);
			}

			coord cc, dd;
			int cx,cy, randsp, i;

			cx = rn2(COLNO);
			cy = rn2(ROWNO);

			randsp = rn1(20,20);

			for (i = 0; i < randsp; i++) {
				(void) makemon(specialtensmon(442), cx, cy, MM_ADJACENTOK); /* MS_ENCLAVE */
			}

			randsp = rn1(3,3);

			for (i = 0; i < randsp; i++) {
				(void) makemon(specialtensmon(406), cx, cy, MM_ADJACENTOK); /* MS_BOT */
			}

			u.aggravation = 0;

			int maincontainerclass = WEAPON_CLASS;
			int maincontaineramount = rn1(10, 10);

			register struct obj *ocont;

			while (maincontaineramount > 0) {
				maincontaineramount--;
				ocont = mkobj(maincontainerclass, FALSE, FALSE);
				if (ocont) {
					ocont->owt = weight(ocont);
					(void) add_to_container(otmp, ocont, TRUE);
				}
			}

			maincontainerclass = IMPLANT_CLASS;
			maincontaineramount = rnd(3);

			while (maincontaineramount > 0) {
				maincontaineramount--;
				ocont = mkobj(maincontainerclass, FALSE, FALSE);
				if (ocont) {
					ocont->owt = weight(ocont);
					(void) add_to_container(otmp, ocont, TRUE);
				}
			}

			maincontainerclass = WAND_CLASS;
			maincontaineramount = rnd(5);

			while (maincontaineramount > 0) {
				maincontaineramount--;
				ocont = mkobj(maincontainerclass, FALSE, FALSE);
				if (ocont) {
					ocont->owt = weight(ocont);
					(void) add_to_container(otmp, ocont, TRUE);
				}
			}

		    }

		    if (otmp && otmp->oartifact == ART_WONNENE_STARS_ABOVE_US) {
			makemon(&mons[PM_STARLIT_SKY], 0, 0, MM_ADJACENTOK);
			if (u.ulevel > 4) makemon(&mons[PM_DARK_STARLIT_SKY], 0, 0, MM_ADJACENTOK);
			if (u.ulevel > 9) makemon(&mons[PM_BLACK_STARLIT_SKY], 0, 0, MM_ADJACENTOK);
			if (u.ulevel > 14) makemon(&mons[PM_RED_STARLIT_SKY], 0, 0, MM_ADJACENTOK);
			if (u.ulevel > 19) makemon(&mons[PM_BROWN_STARLIT_SKY], 0, 0, MM_ADJACENTOK);
			if (u.ulevel > 24) makemon(&mons[PM_GREEN_STARLIT_SKY], 0, 0, MM_ADJACENTOK);
		    }

		    if (otmp && otmp->oartifact == ART_TRIP__TRIP_) {

			if (Aggravate_monster) {
				u.aggravation = 1;
				reset_rndmonst(NON_PM);
			}

			pline("Whoops, it's getting trippy! This might result in a lag spike, please be patient.");
			struct monst *tripmonster;
			d_level flev;
			int tripspawns = 100;
			while (tripspawns > 0) {
				tripspawns--;

				if (tripspawns == 50) pline("Halfway done, please stay patient...");

				tripmonster = makemon(specialtensmon(461), 0, 0, MM_ADJACENTOK|MM_ANGRY); /* MS_TRIP */
				if (tripmonster && !mon_has_amulet(tripmonster) && !(In_endgame(&u.uz)) ) {
					flev = random_banishment_level();
					migrate_to_level(tripmonster, ledger_no(&flev), MIGR_RANDOM, (coord *)0);
				}
				tripmonster = makemon(specialtensmon(471), 0, 0, MM_ADJACENTOK|MM_ANGRY); /* MS_OMEN */
				if (tripmonster && !mon_has_amulet(tripmonster) && !(In_endgame(&u.uz)) ) {
					flev = random_banishment_level();
					migrate_to_level(tripmonster, ledger_no(&flev), MIGR_RANDOM, (coord *)0);
				}
			}

			u.aggravation = 0;
			pline("Alright, have a nice trip.");
		    }

		    if (otmp && otmp->oartifact == ART_WHEN_THE_CITY_SWEEPS) {
			u.monstermultiplier = 190;
			u.currentweather = WEATHER_SANDSTORM;
			pline("There's a storm sweeping into the dungeon...");
			tell_main_weather();
		    }

		    if (otmp && otmp->oartifact == ART_MARLSUIT_OF_THE_DANGEROUS_) {
			HMagicFindBonus |= FROMOUTSIDE;
			KillerRoomEffect |= FROMOUTSIDE;
			You("feel that the dangerous right securer whose name may not be spoken is now facing a lawsuit for using protected brand names.");
		    }

		    if (otmp && otmp->oartifact == ART_GAME_IS_NOW_FULL_OF_BUGS) {
			u.tempnastystonefreq += rnz(25000);
		    }

		    if (otmp && otmp->oartifact == ART_COUNT_DOWN_FROM___) {
			otmp->spe += 10;
		    }

		    if (otmp && otmp->oartifact == ART_SCARS_ETCHED_BY_FLAME) {
			otmp->oeroded = 2;
			u.tempburntbooks += 20000;
		    }

		    if (otmp && otmp->oartifact == ART_YOU_LOOK_LIKE_YOU_HAVE_SEE) {

			if (Aggravate_monster) {
				u.aggravation = 1;
				reset_rndmonst(NON_PM);
			}

			coord dd;
			coord cc;
			int cx,cy;
			int i;
			int randsp = rn1(10,10);
			cx = rn2(COLNO);
			cy = rn2(ROWNO);

			for (i = 0; i < randsp; i++) {

				if (!enexto(&dd, u.ux, u.uy, (struct permonst *)0) ) continue;

				(void) makemon(specialtensmon(322), cx, cy, MM_ADJACENTOK); /* M5_SPACEWARS */
			}

			u.aggravation = 0;
		    }
		    if (otmp && otmp->oartifact == ART_AMY__WHAT_THE_HELL_IS_A_BE) {

			if (Aggravate_monster) {
				u.aggravation = 1;
				reset_rndmonst(NON_PM);
			}

			coord dd;
			coord cc;
			int cx,cy;
			int i;
			int randsp = rnz(10);
			cx = rn2(COLNO);
			cy = rn2(ROWNO);

			for (i = 0; i < randsp; i++) {

				if (!enexto(&dd, u.ux, u.uy, (struct permonst *)0) ) continue;

				(void) makemon(beehivemon(), cx, cy, MM_ADJACENTOK); /* M5_SPACEWARS */
			}

			u.aggravation = 0;
		    }

		    if (otmp && otmp->oartifact == ART_EST_FUENF_NACH_PLATTFORMIN) {

			register struct monst *specialangel;
			specialangel = makemon(&mons[PM_BEAUTIFUL_GIRL], 0, 0, MM_NOSPECIALS);

			if (specialangel) {
				register struct obj *platformfleeceboots;

				platformfleeceboots = mksobj(find_appearance_armor(APP_WHITE_BUFFALO_BOOTS), FALSE, FALSE, FALSE);

				if (platformfleeceboots) {
					platformfleeceboots->spe += otmp->spe;
					platformfleeceboots->enchantment = COLD_RES;
					platformfleeceboots = mk_artifact(platformfleeceboots, (aligntyp)A_NONE, TRUE);

					if (platformfleeceboots) (void) mpickobj(specialangel, platformfleeceboots, TRUE);
				}
			}

		    }

		    if (otmp && otmp->oartifact == ART_I_WEAR_WHAT_I_WANT__BASTA_) {
			bad_equipment_heel();
		    }

		    if (otmp && otmp->oartifact == ART_CANCELLATOION) {
			(void) cancel_monst(&youmonst, (struct obj *)0, FALSE, TRUE, FALSE);
		    }

		    if (otmp && otmp->oartifact == ART_AND_THEN_THE_TESTER_CAME) {
			addplayerdebt(u.ulevel * 60, FALSE);
			You("have to pay %d zorkmids to the bank.", u.moneydebt + u.superdebt);
		    }

		    if (otmp && otmp->oartifact == ART_AMY__YOU_DON_T_NEED_TO_ADD) {
			randomnastytrapeffect(rnz(5000), 1000);
		    }

		    if (otmp && otmp->oartifact == ART_AMUSINGER_BANKSKY) {
			otmp->finalcancel = FALSE;

			if (otmp && otmp->oartifact == ART_AMUSINGER_BANKSKY) {
				otmp->oartifact = 0;
				otmp->onamelth = 0;
				otmp->otyp = GOLD_PIECE;
				otmp->oclass = COIN_CLASS;
			}
			u.tempmonitemtrapsp += rnz(10000);
		    }
		    if (otmp && otmp->oartifact == ART_MORTON_S_ICECAVE_PRICKLE && !Is_waterlevel(&u.uz)) {
			int ulx, uly;
			for (ulx = 1; ulx < (COLNO); ulx++)
		        for (uly = 0; uly < (ROWNO); uly++) {
				if (levl[ulx][uly].typ == POOL || levl[ulx][uly].typ == WATER || levl[ulx][uly].typ == MOAT) {
					levl[ulx][uly].typ = CRYSTALWATER;
					blockorunblock_point(ulx,uly);
				}
			}
			You_feel("like being in an ice cave!");
		    }
		    if (otmp && otmp->oartifact == ART_KRT_DESERT_TUB) {
			if (!FemtrapActiveRuth) pline("You are commanded to seek out heaps of dog shit and step into it with your high heels. Something tells you that there are bad consequences if you don't obey this instruction.");
			FemaleTrapLarissa += 20000;
			if (!FemtrapActiveRuth) pline("You gotta dance! You've suddenly become super sexy and attractive, and neither sleep nor paralysis can stop you in your tracks. And you can kick your enemies to stomp their toes flat. But if you ever stand still for too long, a bunch of bloodthirsty female painted toenails is going to hurt your beautiful skin, so make sure you keep moving!");
			FemaleTrapNatalje += 20000;
			You_feel("faster!");
		    }
		    if (otmp && otmp->oartifact == ART_HIGH_ABOVE_THE_CLOUDS) {
			int ulx, uly;
			for (ulx = 1; ulx < (COLNO); ulx++)
		        for (uly = 0; uly < (ROWNO); uly++) {
				if (levl[ulx][uly].typ == MOORLAND || levl[ulx][uly].typ == URINELAKE || levl[ulx][uly].typ == SHIFTINGSAND || levl[ulx][uly].typ == LAVAPOOL || levl[ulx][uly].typ == STYXRIVER) {
					levl[ulx][uly].typ = CLOUD;
					blockorunblock_point(ulx,uly);
				}
			}

		    }
		    if (otmp && otmp->oartifact == ART_NORTHHOME) {
			u.tempgoodsuppreffects += 20000;
		    }
		    if (otmp && otmp->oartifact == ART_ER_EN_DE) {
			u.temprandospawnfreq += 20000;
		    }
		    if (otmp && otmp->oartifact == ART_INVTOOFULL) {
			InventorySizeBug += rnz(10000);
			u.temptimebasefail75 += rnz(10000);

			You_feel("that your inventory is way too full, so we're going to make sure to relieve you of that problem.");
		    }
		    if (otmp && otmp->oartifact == ART_SPIRAL_MANUSCRIPT) {

			int x, y;
			int houzanhaamount = 50;
			register struct rm *lev;
			while (houzanhaamount) {
				houzanhaamount--;
				if (houzanhaamount < 0) houzanhaamount = 0;
				x = rn1(COLNO-3,2);
				y = rn2(ROWNO);
				lev = &levl[x][y];
				if (isok(x,y) && lev->typ != STAIRS && lev->typ != LADDER && !(lev->typ == ALTAR && (Is_astralevel(&u.uz) || Is_sanctum(&u.uz)) ) && !(lev->wall_info & W_NONDIGGABLE) && lev->typ != STAIRS && lev->typ != LADDER) {
					lev->typ = CORR;
				}
			}
			if (!(InterfaceScrewed || u.uprops[INTERFACE_SCREW].extrinsic || have_interfacescrewstone())) doredraw();

			hunkajunkriver();
			randhunkrivers();
			if (!(InterfaceScrewed || u.uprops[INTERFACE_SCREW].extrinsic || have_interfacescrewstone())) doredraw();
			TrapwarpingBug += rnz(10000);

		    }

		    if (otmp && otmp->oartifact == ART_CODEX_PANDEMONIUM) {
			u.temprandgoodbadeffects += rnz(10000);
		    }

		    if (otmp && otmp->oartifact == ART_CODEX_OF_THE_ENDLESS_LABYR) {
			hunkajunkriver();
			randhunkrivers();
			if (!(InterfaceScrewed || u.uprops[INTERFACE_SCREW].extrinsic || have_interfacescrewstone())) doredraw();

			int madepoolQ = 0;

			do_clear_areaX(u.ux, u.uy, 5 + rnd(5), do_lockfloodP, (void *)&madepoolQ);

		    }

		    if (otmp && otmp->oartifact == ART_WEEPING_CODEX) {
			int madepoolQ = 0;

			do_clear_areaX(u.ux, u.uy, rno(10), do_megafloodingO, (void *)&madepoolQ);
			if (madepoolQ)
				pline("Oh %s, there's %s flooding on this sub level!", rn2(2) ? "damn" : "great", rn2(2) ? "a" : "another");
			}
		    if (otmp && otmp->oartifact == ART_CHRONICLE_OF_THE_LAST_DAWN) {
			MaximumDamageBug += 5000;
		    }
		    if (otmp && otmp->oartifact == ART_BLOOMING_SCRIPTURE) {
			bloomragnarokweak();
		    }
		    if (otmp && otmp->oartifact == ART_FLICKERING_PALIMPSEST) {
			int itemmasters = rnz(20);
			while (itemmasters > 0) {
				itemmasters--;
				(void) makemon(&mons[PM_ITEM_MASTER], 0, 0, NO_MM_FLAGS);
			}
		    }
		    if (otmp && otmp->oartifact == ART_CLOCKWORK_GRIMOIRE) {
			FluctuatingSpeed += rnz(2500);
		    }
		    if (otmp && otmp->oartifact == ART_NULL_SCRIPT) {
			struct obj *otmpO, *otmpP;

			for (otmpO = fobj; otmpO; otmpO = otmpP) {
				otmpP = otmpO->nobj; /* otmpO could be deleted */
				if (otmpO && (otmpO->where == OBJ_FLOOR) ) {
					if (!evades_destruction(otmpO) && !(otmpO->oartifact == ART_NULL_SCRIPT) ) {
						delobj(otmpO); /* erases container contents too, this is by design --Amy */
					}
				}
			}

		    }
		    if (otmp && otmp->oartifact == ART_UNWRITTEN_GOSPEL) {
			u.tempsenserlistener += rnz(5000);
		    }
		    if (otmp && otmp->oartifact == ART_BOOK_OF_THOTH) {
			struct trap *t;
			YellowSpells += rnz(10000);
			do_mapping();
		      for (t = ftrap; t != 0; t = t->ntrap) {
			  if (!t->hiddentrap) t->tseen = 1;
			  if (!t->hiddentrap) map_trap(t, TRUE);
		      }
			object_detect((struct obj *)0, 0, TRUE);

			int ulx, uly;
			for (ulx = 1; ulx < (COLNO); ulx++)
		        for (uly = 0; uly < (ROWNO); uly++) {
				if (levl[ulx][uly].typ == SDOOR) cvt_sdoor_to_door(&levl[ulx][uly]);
			}
		    }
		    if (otmp && otmp->oartifact == ART_LIBER_UMBRAE) {
			int ulx, uly;
			for (ulx = 1; ulx < (COLNO); ulx++)
		        for (uly = 0; uly < (ROWNO); uly++) {
				levl[ulx][uly].lit = 0;
			}
			level.flags.shortsighted = TRUE;
		    }

		    if (otmp && otmp->oartifact == ART_MORGANA_S_MIRROR_SCRIPT) {
			makemon(&mons[urole.malenum], 0, 0, MM_ADJACENTOK);
			makemon(&mons[urole.undeadmalenum], 0, 0, MM_ADJACENTOK);
		    }

		    if (otmp && otmp->oartifact == ART_BOOK_OF_BABA_YAGA) {
			int i, j;

			if (Aggravate_monster) {
				u.aggravation = 1;
				reset_rndmonst(NON_PM);
			}

		      for (i = 0; i <= COLNO; i++) for(j = 0; j <= ROWNO; j++) {

				if (isok(i, j) && ACCESSIBLE(levl[i][j].typ) ) {
					if (!rn2(10)) {
						(void) maketrap(i, j, rndtrap(), 100, TRUE);
					}
					if (!rn2(10)) {
						(void) makemon((struct permonst *)0, i, j, MM_ADJACENTOK|MM_MAYSLEEP|MM_ANGRY);
					}
				}

			}

			u.aggravation = 0;
		    }
		    if (otmp && otmp->oartifact == ART_GRIMOIRE_OF_CIRCE) {
			register struct monst *nexusmon, *nextmon;

			for(nexusmon = fmon; nexusmon; nexusmon = nextmon) {
				nextmon = nexusmon->nmon; /* trap might kill mon */
				if (DEADMONSTER(nexusmon)) continue;
				if (!humanoid(nexusmon->data)) continue;
				if (nexusmon->data->geno & G_UNIQ) continue;

				mon_spec_poly(nexusmon, (struct permonst *)0, 0L, 0, canseemon(nexusmon), FALSE, FALSE);
			}

		    }
		    if (otmp && otmp->oartifact == ART_NECRONOMICON_OF_ABDUL_ALHA) {
			u.tempeldritchspawn += 50000;
			SimeoutBug += rnz(25000);
			u.usanity += 1000;
			flags.botl = TRUE;
			You_feel("an eldritch presence...");
		    }
		    if (otmp && otmp->oartifact == ART_BLACK_CHRONICLE) {
			register struct monst *nexusmon, *nextmon;

			for(nexusmon = fmon; nexusmon; nexusmon = nextmon) {
				nextmon = nexusmon->nmon; /* trap might kill mon */
				if (DEADMONSTER(nexusmon)) continue;
				if (nexusmon->mpeaceful) continue;
				nexusmon->mfrenzied = TRUE;
				if (nexusmon->m_lev < 50) nexusmon->m_lev++;
				if (nexusmon->m_lev < 50) nexusmon->m_lev++;
				nexusmon->mhp += 16;
				nexusmon->mhpmax += 16;
			}
			int ulx, uly;
			for (ulx = 1; ulx < (COLNO); ulx++)
		        for (uly = 0; uly < (ROWNO); uly++) {
				levl[ulx][uly].lit = 0;
			}
			level.flags.shortsighted = TRUE;

		    }
		    if (otmp && otmp->oartifact == ART_MERLIN_S_TESTAMENT) {

			u.aggravation = 1;
			u.heavyaggravation = 1;

			(void) makemon(specialtensmon(284), 0, 0, MM_XFRENZIED); /* AD_SPEL */

			u.aggravation = 0;
			u.heavyaggravation = 0;

			switch (rnd(3)) {
				case 1:
					incr_itimeout(&HInvis, 5000);
					You_feel("invisible!");
					break;
				case 2:
					incr_itimeout(&HFast, 5000);
					You_feel("faster!");
					break;
				case 3:
					incr_itimeout(&HFlying, 5000);
					You("suddenly grow a pair of wings!");
					break;

			}

		    }
		    if (otmp && otmp->oartifact == ART_MORPHOGENETIC_FIELD) {
			recursioneffect();
		    }
		    if (otmp && otmp->oartifact == ART_DIEAUDIEAUDIEAUDIEAUDIEAUD) {
			StatDecay += rnz(50000);
		    }
		    if (otmp && otmp->oartifact == ART_IN_HALT_CPEHMAN_HALTI_EST_) {
			u.evilvartemporary += 50000;
			pline("Have fun with the evil variant, sucker.");
			otmp->spe += rnz(20);
			uncurse_completely(otmp, TRUE);
			bless(otmp);
		    }
		    if (otmp && otmp->oartifact == ART_HOLIER_THAN_THOU) {
			uncurse_completely(otmp, TRUE);
			bless(otmp);
		    }
		    if (otmp && otmp->oartifact == ART_TY___GLUPAYA_LEDYANAYA_GLY) {
			u.soviettemporary += 50000;
			pline("KHAR KHAR TY NUB TEPER' TY OBLAZHALSYA KHEKHEKHE!");
		    }
		    if (otmp && otmp->oartifact == ART_WHY__THEREFORE_) {
			LongingEffect += rnz(5000);
		    }
		    if (otmp && otmp->oartifact == ART_TOTALLY_THE_EROGENOUS_KATI) {
			if (otmp->spe < 1) otmp->spe = 1;
			u.tempsuperfemtrap_katia += (20000 + (otmp->spe * 5000));
			if (!FemtrapActiveRuth) pline("Some little girl really wants to take a crap while you are nearby.");
			otmp->spe *= 2;
			otmp->spe += 5;
		    }
		    if (otmp && otmp->oartifact == ART_SECRET_ADVICE_S_BADFILL) {
			bad_equipment(0); bad_equipment(0); bad_equipment(0); bad_equipment(0); bad_equipment(0); bad_equipment(0); bad_equipment(0);

			if (P_MAX_SKILL(P_OCCULT_SPELL) == P_ISRESTRICTED) {
				unrestrict_weapon_skill(P_OCCULT_SPELL);
				P_MAX_SKILL(P_OCCULT_SPELL) = P_EXPERT;
				pline("You can now learn the occult spells skill!");
			} else if (P_MAX_SKILL(P_OCCULT_SPELL) <= P_SKILLED) {
				P_MAX_SKILL(P_OCCULT_SPELL) = P_EXPERT;
				pline("You can now become expert in occult spells!");
			} else if (P_MAX_SKILL(P_OCCULT_SPELL) == P_EXPERT) {
				P_MAX_SKILL(P_OCCULT_SPELL) = P_MASTER;
				pline("You can now become master in occult spells!");
			} else if (P_MAX_SKILL(P_OCCULT_SPELL) == P_MASTER) {
				P_MAX_SKILL(P_OCCULT_SPELL) = P_GRAND_MASTER;
				pline("You can now become grand master in occult spells!");
			} else if (P_MAX_SKILL(P_OCCULT_SPELL) == P_GRAND_MASTER) {
				P_MAX_SKILL(P_OCCULT_SPELL) = P_SUPREME_MASTER;
				pline("You can now become supreme master in occult spells!");
			} else pline("Sadly your knowledge of the occult spells skill is already maxed.");

		    }

		    if (otmp && otmp->oartifact == ART_ADWAODITH_S_HERECOME) {
			if (P_MAX_SKILL(P_WEDGE_HEELS) == P_ISRESTRICTED) {
				unrestrict_weapon_skill(P_WEDGE_HEELS);
				P_MAX_SKILL(P_WEDGE_HEELS) = P_EXPERT;
				pline("You can now learn the type 4: wedge heels skill!");
			} else if (P_MAX_SKILL(P_WEDGE_HEELS) == P_BASIC) {
				P_MAX_SKILL(P_WEDGE_HEELS) = P_EXPERT;
				pline("You can now become expert in type 4: wedge heels!");
			} else if (P_MAX_SKILL(P_WEDGE_HEELS) == P_SKILLED) {
				P_MAX_SKILL(P_WEDGE_HEELS) = P_MASTER;
				pline("You can now become master in type 4: wedge heels!");
			} else if (P_MAX_SKILL(P_WEDGE_HEELS) == P_EXPERT) {
				P_MAX_SKILL(P_WEDGE_HEELS) = P_GRAND_MASTER;
				pline("You can now become grand master in type 4: wedge heels!");
			} else if (P_MAX_SKILL(P_WEDGE_HEELS) == P_MASTER) {
				P_MAX_SKILL(P_WEDGE_HEELS) = P_SUPREME_MASTER;
				pline("You can now become supreme master in type 4: wedge heels!");
			} else if (P_MAX_SKILL(P_WEDGE_HEELS) == P_GRAND_MASTER) {
				P_MAX_SKILL(P_WEDGE_HEELS) = P_SUPREME_MASTER;
				pline("You can now become supreme master in type 4: wedge heels!");
			} else pline("Sadly your knowledge of the type 4: wedge heels skill is already maxed.");
		    }

		    if (otmp && otmp->oartifact == ART_ENRAAAAAAAAGE) {
		      register struct monst *mtmp2;
			struct edog* edog;

			for (mtmp2 = fmon; mtmp2; mtmp2 = mtmp2->nmon) {
				if (rn2(3) && distu(mtmp2->mx,mtmp2->my) < 25) {
					if (mtmp2->mtame) {
						edog = (mtmp2->isminion) ? 0 : EDOG(mtmp2);
						if (mtmp2->mtame <= rnd(21) || (edog && edog->abuse >= rn2(6) )) {

							int untamingchance = 10;

							if (!(PlayerCannotUseSkills)) {
								switch (P_SKILL(P_PETKEEPING)) {
									default: untamingchance = 10; break;
									case P_BASIC: untamingchance = 9; break;
									case P_SKILLED: untamingchance = 8; break;
									case P_EXPERT: untamingchance = 7; break;
									case P_MASTER: untamingchance = 6; break;
									case P_GRAND_MASTER: untamingchance = 5; break;
									case P_SUPREME_MASTER: untamingchance = 4; break;
								}
							}

							if (untamingchance > rnd(10) && !(Role_if(PM_DRAGONMASTER) && uarms && Is_dragon_shield(uarms) && mtmp2->data->mlet == S_DRAGON) && !((rnd(30 - ACURR(A_CHA))) < 4) ) {

								mtmp2->mtame = mtmp2->mpeaceful = 0;
								if (mtmp2->mleashed) { m_unleash(mtmp2,FALSE,0); }
							}
						}
					} else if (mtmp2->mpeaceful && !is_infrastructure_monster(mtmp2)) {
						mtmp2->mpeaceful = 0;
					} else {
						if (!is_infrastructure_monster(mtmp2)) {
							if (!rn2(5)) mtmp2->mfrenzied = 1;
							mtmp2->mhp = mtmp2->mhpmax;
						}
					}
				}
			}
			pline("It seems a little more dangerous here now...");

		    }
		    if (otmp && otmp->oartifact == ART_SALTING_THE_WATER) {
			level.flags.lethe = 1;
			You_feel("the presence of the Lethe Gorge...");
		    }
		    if (otmp && otmp->oartifact == ART_BAD_LSD_TRIP__HAHAHAHAH) {
			make_hallucinated(HHallucination + 1000, FALSE, 0L);
			set_itimeout(&HeavyHallu, HHallucination);
			You_feel("like on a bad trip!");
		    }
		    if (otmp && otmp->oartifact == ART_SHOEPOCALYPSE) {
			shoeragnarok();
		    }
		    if (otmp && otmp->oartifact == ART_TURN_ON_THE_ICE) {
			int i, j, bd = 100;
			for (i = -bd; i <= bd; i++) for(j = -bd; j <= bd; j++) {
				if (!isok(u.ux + i, u.uy + j)) continue;
				if (levl[u.ux + i][u.uy + j].typ == ROOM || levl[u.ux + i][u.uy + j].typ == CORR) {
					levl[u.ux + i][u.uy + j].typ = ICE;
					blockorunblock_point(u.ux + i,u.uy + j);
					if (!(levl[u.ux + i][u.uy + j].wall_info & W_EASYGROWTH)) levl[u.ux + i][u.uy + j].wall_info |= W_HARDGROWTH;
					del_engr_at(u.ux + i, u.uy + j);
	
					newsym(u.ux + i,u.uy + j);
				}

			}
			pline("The entire area becomes very icy...");

		    }
		    if (otmp && otmp->oartifact == ART_WHAT_FOR_A_T_SPRECHER) {
			int tryct = 0;
			int x, y;

			for (tryct = 0; tryct < 2000; tryct++) {
				x = rn1(COLNO-3,2);
				y = rn2(ROWNO);

				if (isok(x, y) && !(t_at(x, y)) ) {
					(void) maketrap(x, y, LOUDSPEAKER, 0, FALSE);
					break;
				}
			}

		    }
		    if (otmp && otmp->oartifact == ART_MORE_COMMERCIAL_GOES_REALL) {
			int newloudspeakers = rnz(15);
			int tryct = 0;
			int x, y;

			while (newloudspeakers > 0) {
				newloudspeakers--;
				for (tryct = 0; tryct < 2000; tryct++) {
					x = rn1(COLNO-3,2);
					y = rn2(ROWNO);

					if (isok(x, y) && !(t_at(x, y)) ) {
						(void) maketrap(x, y, LOUDSPEAKER, 0, FALSE);
						break;
					}
				}
			}

		    }
		    if (otmp && otmp->oartifact == ART_HUB_ONE_S_FOOLING) {
			bad_equipment_implant();
		    }
		    if (otmp && otmp->oartifact == ART_WE_WOULD_LOVE_TO_WEAR_HIGH) {
			bad_equipment_heel();
		    }

		    if (otmp && otmp->oartifact == ART_FINDST_MER) {
			u.veryobtainclass1 = SPBOOK_CLASS;
			if (!u.veryobtainclass1boost) u.veryobtainclass1boost = rnd(100);
		    }

		    if (otmp && otmp->oartifact == ART_FEMINIST_CENT_RAL) {

			int x, y;
			int numfemtraps = rnz(20);
			while (numfemtraps > 0) {

				numfemtraps--;

				x = rn1(COLNO-3,2);
				y = rn2(ROWNO);

				if (isok(x, y) && !(t_at(x, y)) ) {
					(void) maketrap(x, y, randomfeminismtraptype(), 0, FALSE);
				}
			}

		    }
		    if (otmp && otmp->oartifact == ART_MARIARI_S_CRAZY_PLAYSTYLE) {

			int x, y;
			int numfemtraps = 10;
			while (numfemtraps > 0) {

				numfemtraps--;

				x = rn1(COLNO-3,2);
				y = rn2(ROWNO);

				if (isok(x, y) && !(t_at(x, y)) ) {
					(void) maketrap(x, y, QUASAR_TRAP, 0, FALSE);
				}
			}
		    }
		    if (otmp && otmp->oartifact == ART_MALOR_S_VIEWHIDE) {
			u.invisotrap = CHECKERBOARD_TRAP;
		    }
		    if (otmp && otmp->oartifact == ART_A_SOUND_THAT_SOUNDS_LIKE_R) {
			int boulderamount = 10;
			while (boulderamount) {
				boulderamount--;
				(void) makemon(&mons[PM_BOULDER_MASTER], 0, 0, NO_MM_FLAGS);
			}
		    }
		    if (otmp && otmp->oartifact == ART_MALOR_S_REMOVAL_FAILURE) {
			u.frequenttrap = BISHOP_TRAP;
		    }
		    if (otmp && otmp->oartifact == ART_GOTSYM) {
			if (!uinsymbiosis) {
				getrandomsymbiote(FALSE, FALSE);
			}
		    }
		    if (otmp && otmp->oartifact == ART_FONTOMAT) {
			fountainstorm();
		    }
		    if (otmp && otmp->oartifact == ART_FLASHEN_OFTEN) {
			otmp->spe += 10;
		    }
		    if (otmp && otmp->oartifact == ART_LINLEY_S_WARP) {
			otmp->spe += 3;
		    }
		    if (otmp && otmp->oartifact == ART_ULTRADLAENG) {
			otmp->spe += 100;
		    }
		    if (otmp && otmp->oartifact == ART_BLINK_ALL_AROUND) {
			otmp->spe += rnd(20);
		    }
		    if (otmp && otmp->oartifact == ART_ENERGY_FLUCTUATION) {
			otmp->spe += rnd(50);
		    }
		    if (otmp && otmp->oartifact == ART_HMM__THERE_S_A_WEIRD_LIGHT) {
			otmp->spe *= 5;
			if (otmp->spe < 10) otmp->spe = 10;
		    }
		    if (otmp && otmp->oartifact == ART_PHOENIX_S_SPECIAL_MOVE) {
			otmp->spe += rnz(10);
		    }
		    if (otmp && otmp->oartifact == ART_TOBI_S_FAVORITE) {
			otmp->spe += rnz(20);
		    }
		    if (otmp && otmp->oartifact == ART_HP_UP) {
			otmp->spe += 5;
		    }
		    if (otmp && otmp->oartifact == ART_SPARKLESPARKLESPARKLE) {
			otmp->spe *= 2;
		    }
		    if (otmp && otmp->oartifact == ART_GRODY_TIME) {
			curse(otmp);
			otmp->hvycurse = TRUE;
		    }
		    if (otmp && otmp->oartifact == ART_SISYPHUS__BURDEN) {
			curse(otmp);
		    }
		    if (otmp && otmp->oartifact == ART_SET_TO_HIMEM) {
			otmp->spe += rnz(10);
			otmp->known = TRUE;
		    }
		    if (otmp && otmp->oartifact == ART_WHOOPWHOOP) {
			otmp->bknown = TRUE;
		    }
		    if (otmp && otmp->oartifact == ART_ILLOGICAL_GLOW) {
			curse(otmp);
			otmp->bknown = TRUE;
		    }

		    if (otmp && otmp->oartifact == ART_FELL_THE_AG) {
			if (!(HAggravate_monster & INTRINSIC) && !(HAggravate_monster & TIMEOUT)) {
				if(!(HStealth & FROMOUTSIDE)) {
					HStealth |= FROMOUTSIDE;
					You_feel("stealthy.");
				}
			}
			if (HAggravate_monster & INTRINSIC) {
				HAggravate_monster &= ~INTRINSIC;
				You_feel("more acceptable!");
			}
			if (HAggravate_monster & TIMEOUT) {
				HAggravate_monster &= ~TIMEOUT;
				You_feel("more acceptable!");
			}
		    }

		    if (otmp && otmp->oartifact == ART_TRAPPERAFIC) {
				int tryct = 0;
				int x, y;
				boolean canbeinawall = FALSE;

				int trapcount = 25;

				while (trapcount > 0) {

					trapcount--;

					canbeinawall = FALSE;
					if (!rn2(Passes_walls ? 5 : 25)) canbeinawall = TRUE;
					register struct trap *ttmp;
					for (tryct = 0; tryct < 2000; tryct++) {
						x = rn1(COLNO-3,2);
						y = rn2(ROWNO);

						if (isok(x, y) && ((levl[x][y].typ > DBWALL) || canbeinawall) && !(t_at(x, y)) ) {
							ttmp = maketrap(x, y, STATUE_TRAP, 0, TRUE);
							break;
						}
					}
				}
		    }
		    if (otmp && otmp->oartifact == ART_SATAN_S_CLICKLOCK) {
				int tryct = 0;
				int x, y;
				boolean canbeinawall = FALSE;

				int trapcount = 15;

				while (trapcount > 0) {

					trapcount--;

					canbeinawall = FALSE;
					if (!rn2(Passes_walls ? 5 : 25)) canbeinawall = TRUE;
					register struct trap *ttmp;
					for (tryct = 0; tryct < 2000; tryct++) {
						x = rn1(COLNO-3,2);
						y = rn2(ROWNO);

						if (isok(x, y) && ((levl[x][y].typ > DBWALL) || canbeinawall) && !(t_at(x, y)) ) {
							ttmp = maketrap(x, y, SATATUE_TRAP, 0, TRUE);
							break;
						}
					}
				}
		    }
		    if (otmp && otmp->oartifact == ART_WINTERN) {
			otmp->spe += 3;
		    }
		    if (otmp && otmp->oartifact == ART_EL_GERBOBLANE) {
			otmp->spe += 7;
		    }
		    if (otmp && otmp->oartifact == ART_LOCKED_TWENNY) {
			otmp->spe -= 20;
			otmp->oinvis = TRUE;
			otmp->oeroded = 2;
		    }
		    if (otmp && otmp->oartifact == ART_FIND_ME_NEVERTHELESS__YOU_) {
			otmp->oinvis = TRUE;
		    }
		    if (otmp && otmp->oartifact == ART_AND_A_EVEN_THE_P_) {
			otmp->oinvis = TRUE;
		    }
		    if (otmp && otmp->oartifact == ART_SEM_BOOST) {
			otmp->spe += 3;
		    }
		    if (otmp && otmp->oartifact == ART_MICHAEL_S_STARTER_SET) {
			otmp->spe += 10;
		    }
		    if (otmp && otmp->oartifact == ART_CHRISTIAN_S_ADVANCE) {
			otmp->spe *= 2;
		    }
		    if (otmp && otmp->oartifact == ART_CONMAN_S_MISTRUST) {
			otmp->spe -= 15;
			curse(otmp);
			otmp->hvycurse = TRUE;
		    }
		    if (otmp && otmp->oartifact == ART_THOMAS_S_BREAKTHROUGH) {
			otmp->spe *= 2;
			otmp->spe += 15;
		    }
		    if (otmp && otmp->oartifact == ART_HIT_LIKE_A_BOSS) {
			otmp->spe += 10;
		    }
		    if (otmp && otmp->oartifact == ART_SAVOS__SAGERY) {
			otmp->spe += 2;
		    }
		    if (otmp && otmp->oartifact == ART_PWNZORCHANT) {
			if (otmp->spe > 0) otmp->spe *= 2;
			otmp->spe += 3;
		    }
		    if (otmp && otmp->oartifact == ART_WELL__MIGHT_AS_WELL_WEAR_T) {
			FemaleTrapJette += 50000;
		    }
		    if (otmp && otmp->oartifact == ART_HER_BROOKLAUGHTER_VOICE) {
			if (!FemtrapActiveRuth) pline("The power of feminism compels you.");
			FemaleTrapJette += rnz(25000);
		    }
		    if (otmp && otmp->oartifact == ART_WHOA_DOUBLE___) {
			otmp->spe += rnd(10);
		    }

		    if (otmp && otmp->oartifact == ART_FIGHTEBOSSIT) {
			if (Aggravate_monster) {
				u.aggravation = 1;
				reset_rndmonst(NON_PM);
			}

			(void) makemon(specialtensmon(165), 0, 0, MM_ADJACENTOK); /* G_UNIQ */

			u.aggravation = 0;
		    }

		    if (otmp && otmp->oartifact == ART_LEGENDARY_BATTLE) {
			int tryct = 0;
			int x, y;
			for (tryct = 0; tryct < 2000; tryct++) {
				x = rn1(COLNO-3,2);
				y = rn2(ROWNO);

				if (isok(x, y) && (levl[x][y].typ > DBWALL) && !(t_at(x, y)) ) {
					(void) maketrap(x, y, BOSS_SPAWNER, 0, FALSE);
					if (wizard) pline("boss spawner at %d,%d", x, y);
					break;
				}
			}
		    }

		    if (otmp && otmp->oartifact == ART_PITCH_HAD_) {
			NastinessProblem += 1000; /* no message, this is intentional --Amy */
		    }

		    if (otmp && otmp->oartifact == ART_NOMEIN_DERGOBLA) {
				pline("A female voice is laughing incessantly...");
				getfeminismtrapintrinsic();
		    }

		    if (otmp && otmp->oartifact == ART_SAM_S_LUCKLESS_STREAK) {
			int downskill = randomgoodskill();

			if (P_MAX_SKILL(downskill) == P_BASIC) {
				P_MAX_SKILL(downskill) = P_ISRESTRICTED;
				P_ADVANCE(downskill) = 0;
				pline("You lose all knowledge of the %s skill!", wpskillname(downskill));
			} else if (P_MAX_SKILL(downskill) == P_SKILLED) {
				P_MAX_SKILL(downskill) = !rn2(3) ? P_BASIC : P_ISRESTRICTED;
				if (P_MAX_SKILL(downskill) == P_ISRESTRICTED) {
					P_ADVANCE(downskill) = 0;
					pline("You lose all knowledge of the %s skill!", wpskillname(downskill));
				} else {
					pline("You lose some knowledge of the %s skill!", wpskillname(downskill));
				}
			} else if (P_MAX_SKILL(downskill) == P_EXPERT) {
				P_MAX_SKILL(downskill) = !rn2(3) ? P_ISRESTRICTED : !rn2(2) ? P_BASIC : P_SKILLED;
				if (P_MAX_SKILL(downskill) == P_ISRESTRICTED) {
					P_ADVANCE(downskill) = 0;
					pline("You lose all knowledge of the %s skill!", wpskillname(downskill));
				} else {
					pline("You lose some knowledge of the %s skill!", wpskillname(downskill));
				}
			} else if (P_MAX_SKILL(downskill) == P_MASTER) {
				P_MAX_SKILL(downskill) = !rn2(3) ? P_EXPERT : !rn2(2) ? P_BASIC : P_SKILLED;
				pline("You lose some knowledge of the %s skill!", wpskillname(downskill));
			} else if (P_MAX_SKILL(downskill) == P_GRAND_MASTER) {
				P_MAX_SKILL(downskill) = !rn2(3) ? P_EXPERT : !rn2(2) ? P_MASTER : P_SKILLED;
				pline("You lose some knowledge of the %s skill!", wpskillname(downskill));
			} else if (P_MAX_SKILL(downskill) == P_SUPREME_MASTER) {
				P_MAX_SKILL(downskill) = !rn2(3) ? P_EXPERT : !rn2(2) ? P_MASTER : P_GRAND_MASTER;
				pline("You lose some knowledge of the %s skill!", wpskillname(downskill));
			}

			skill_sanity_check(downskill);

		    }

		    if (otmp && otmp->oartifact == ART_NO__THEY_MAY_NOT_DO_THIS_) {
			int downskill = randomgoodskill();
			int compensationskills = 0;
			if (P_MAX_SKILL(downskill) == P_BASIC) compensationskills = 1;
			if (P_MAX_SKILL(downskill) == P_SKILLED) compensationskills = 2;
			if (P_MAX_SKILL(downskill) == P_EXPERT) compensationskills = 3;
			if (P_MAX_SKILL(downskill) == P_MASTER) compensationskills = 4;
			if (P_MAX_SKILL(downskill) == P_GRAND_MASTER) compensationskills = 5;
			if (P_MAX_SKILL(downskill) == P_SUPREME_MASTER) compensationskills = 6;

			P_MAX_SKILL(downskill) = P_ISRESTRICTED;
			P_ADVANCE(downskill) = 0; /* even if it was already restricted, this is on purpose --Amy */
			pline("You lose all knowledge of the %s skill!", wpskillname(downskill));

			skill_sanity_check(downskill);

			if (compensationskills > 0) {
				u.weapon_slots += compensationskills;
			}
		    }

		    if (otmp && otmp->oartifact == ART_LUCK_WITH_THE_MONEY__PITCH) {
			int downskill = randomgoodskill();
			int compensationdollars = P_ADVANCE(downskill) * 10;

			P_ADVANCE(downskill) = 0;
			skill_sanity_check(downskill);

			You("have to relearn how to use the %s skill!", wpskillname(downskill));

			if (compensationdollars > 0) {
				u.ugold += compensationdollars;
				You("gain %d dollars as a compensation.", compensationdollars);
				flags.botl = TRUE;
			}

		    }

		    if (otmp && otmp->oartifact == ART_VANCE_S_TAX) {
			if (P_MAX_SKILL(P_RIDING) == P_ISRESTRICTED) {
				unrestrict_weapon_skill(P_RIDING);
				pline("You can now learn the riding skill!");
			} else if (P_MAX_SKILL(P_RIDING) == P_UNSKILLED) {
				unrestrict_weapon_skill(P_RIDING);
				pline("You can now learn the riding skill!");
				P_MAX_SKILL(P_RIDING) = P_BASIC;
			} else if (P_MAX_SKILL(P_RIDING) == P_SKILLED) {
				P_MAX_SKILL(P_RIDING) = P_BASIC;
				skill_sanity_check(P_RIDING);
				pline("You lose some knowledge of the riding skill!");
			} else if (P_MAX_SKILL(P_RIDING) == P_EXPERT) {
				P_MAX_SKILL(P_RIDING) = P_SKILLED;
				skill_sanity_check(P_RIDING);
				pline("You lose some knowledge of the riding skill!");
			} else if (P_MAX_SKILL(P_RIDING) == P_MASTER) {
				P_MAX_SKILL(P_RIDING) = P_EXPERT;
				skill_sanity_check(P_RIDING);
				pline("You lose some knowledge of the riding skill!");
			} else if (P_MAX_SKILL(P_RIDING) == P_GRAND_MASTER) {
				P_MAX_SKILL(P_RIDING) = P_MASTER;
				skill_sanity_check(P_RIDING);
				pline("You lose some knowledge of the riding skill!");
			} else if (P_MAX_SKILL(P_RIDING) == P_SUPREME_MASTER) {
				P_MAX_SKILL(P_RIDING) = P_GRAND_MASTER;
				skill_sanity_check(P_RIDING);
				pline("You lose some knowledge of the riding skill!");
			}

		    }

		    if (otmp && otmp->oartifact == ART_USELESS_THING_BECOMES_USEF) {
			pline("Yay, you suddenly learn some more about fighting!");

			if (P_MAX_SKILL(P_GENERAL_COMBAT) == P_ISRESTRICTED) {
				unrestrict_weapon_skill(P_GENERAL_COMBAT);
				pline("You can now learn the general combat skill!");
			} else if (P_MAX_SKILL(P_GENERAL_COMBAT) == P_UNSKILLED) {
				unrestrict_weapon_skill(P_GENERAL_COMBAT);
				pline("You can now learn the general combat skill!");
				P_MAX_SKILL(P_GENERAL_COMBAT) = P_BASIC;
			} else if (P_MAX_SKILL(P_GENERAL_COMBAT) == P_BASIC) {
				P_MAX_SKILL(P_GENERAL_COMBAT) = P_SKILLED;
				pline("You can now become skilled in general combat!");
			} else if (P_MAX_SKILL(P_GENERAL_COMBAT) == P_SKILLED) {
				P_MAX_SKILL(P_GENERAL_COMBAT) = P_MASTER;
				pline("You can now become master in general combat!");
			} else if (P_MAX_SKILL(P_GENERAL_COMBAT) == P_EXPERT) {
				P_MAX_SKILL(P_GENERAL_COMBAT) = P_SUPREME_MASTER;
				pline("You can now become supreme master in general combat");
			} else if (P_MAX_SKILL(P_GENERAL_COMBAT) == P_MASTER) {
				P_MAX_SKILL(P_GENERAL_COMBAT) = P_SUPREME_MASTER;
				pline("You can now become supreme master in general combat!");
			} else if (P_MAX_SKILL(P_GENERAL_COMBAT) == P_GRAND_MASTER) {
				P_MAX_SKILL(P_GENERAL_COMBAT) = P_SUPREME_MASTER;
				pline("You can now become supreme master in general combat!");
			} else pline("Sadly your knowledge of the general combat skill is already maxed.");

		    }

		    if (otmp && otmp->oartifact == ART_LUCKY_GENERATION) {
			pline("Luck smiles upon you...");

			if (P_MAX_SKILL(P_FLAIL) == P_ISRESTRICTED) {
				unrestrict_weapon_skill(P_FLAIL);
				pline("You can now learn the flail skill!");
			} else if (P_MAX_SKILL(P_FLAIL) == P_UNSKILLED) {
				unrestrict_weapon_skill(P_FLAIL);
				pline("You can now learn the flail skill!");
				P_MAX_SKILL(P_FLAIL) = P_BASIC;
			} else if (P_MAX_SKILL(P_FLAIL) == P_BASIC) {
				P_MAX_SKILL(P_FLAIL) = P_SKILLED;
				pline("You can now become skilled with flails!");
			} else if (P_MAX_SKILL(P_FLAIL) == P_SKILLED) {
				P_MAX_SKILL(P_FLAIL) = P_EXPERT;
				pline("You can now become expert with flails!");
			} else if (P_MAX_SKILL(P_FLAIL) == P_EXPERT) {
				P_MAX_SKILL(P_FLAIL) = P_MASTER;
				pline("You can now become master with flails!");
			} else if (P_MAX_SKILL(P_FLAIL) == P_MASTER) {
				P_MAX_SKILL(P_FLAIL) = P_GRAND_MASTER;
				pline("You can now become grand master with flails!");
			} else if (P_MAX_SKILL(P_FLAIL) == P_GRAND_MASTER) {
				P_MAX_SKILL(P_FLAIL) = P_SUPREME_MASTER;
				pline("You can now become supreme master with flails!");
			} else pline("Sadly your knowledge of the flail skill is already maxed.");

		    }

		    if (otmp && otmp->oartifact == ART_DA_AREA_SOLE) {
			You_feel("capable of wearing various types of footwear!");

			if (P_MAX_SKILL(P_HIGH_HEELS) == P_ISRESTRICTED) {
				unrestrict_weapon_skill(P_HIGH_HEELS);
				pline("You can now learn the high heels skill!");
			} else if (P_MAX_SKILL(P_HIGH_HEELS) == P_UNSKILLED) {
				unrestrict_weapon_skill(P_HIGH_HEELS);
				pline("You can now learn the high heels skill!");
				P_MAX_SKILL(P_HIGH_HEELS) = P_BASIC;
			} else if (P_MAX_SKILL(P_HIGH_HEELS) == P_BASIC) {
				P_MAX_SKILL(P_HIGH_HEELS) = P_SKILLED;
				pline("You can now become skilled with high heels!");
			} else if (P_MAX_SKILL(P_HIGH_HEELS) == P_SKILLED) {
				P_MAX_SKILL(P_HIGH_HEELS) = P_EXPERT;
				pline("You can now become expert with high heels!");
			} else if (P_MAX_SKILL(P_HIGH_HEELS) == P_EXPERT) {
				P_MAX_SKILL(P_HIGH_HEELS) = P_MASTER;
				pline("You can now become master with high heels!");
			} else if (P_MAX_SKILL(P_HIGH_HEELS) == P_MASTER) {
				P_MAX_SKILL(P_HIGH_HEELS) = P_GRAND_MASTER;
				pline("You can now become grand master with high heels!");
			} else if (P_MAX_SKILL(P_HIGH_HEELS) == P_GRAND_MASTER) {
				P_MAX_SKILL(P_HIGH_HEELS) = P_SUPREME_MASTER;
				pline("You can now become supreme master with high heels!");
			} else pline("Sadly your knowledge of the high heels skill is already maxed.");

			if (P_MAX_SKILL(P_SEXY_FLATS) == P_ISRESTRICTED) {
				unrestrict_weapon_skill(P_SEXY_FLATS);
				pline("You can now learn the sexy flats skill!");
			} else if (P_MAX_SKILL(P_SEXY_FLATS) == P_UNSKILLED) {
				unrestrict_weapon_skill(P_SEXY_FLATS);
				pline("You can now learn the sexy flats skill!");
				P_MAX_SKILL(P_SEXY_FLATS) = P_BASIC;
			} else if (P_MAX_SKILL(P_SEXY_FLATS) == P_BASIC) {
				P_MAX_SKILL(P_SEXY_FLATS) = P_SKILLED;
				pline("You can now become skilled with sexy flats!");
			} else if (P_MAX_SKILL(P_SEXY_FLATS) == P_SKILLED) {
				P_MAX_SKILL(P_SEXY_FLATS) = P_EXPERT;
				pline("You can now become expert with sexy flats!");
			} else if (P_MAX_SKILL(P_SEXY_FLATS) == P_EXPERT) {
				P_MAX_SKILL(P_SEXY_FLATS) = P_MASTER;
				pline("You can now become master with sexy flats!");
			} else if (P_MAX_SKILL(P_SEXY_FLATS) == P_MASTER) {
				P_MAX_SKILL(P_SEXY_FLATS) = P_GRAND_MASTER;
				pline("You can now become grand master with sexy flats!");
			} else if (P_MAX_SKILL(P_SEXY_FLATS) == P_GRAND_MASTER) {
				P_MAX_SKILL(P_SEXY_FLATS) = P_SUPREME_MASTER;
				pline("You can now become supreme master with sexy flats!");
			} else pline("Sadly your knowledge of the sexy flats skill is already maxed.");

		    }

		    if (otmp && otmp->oartifact == ART_POWLBOWL) {
			You_feel("like poking things with a pole...");

			if (P_MAX_SKILL(P_POLEARMS) == P_ISRESTRICTED) {
				unrestrict_weapon_skill(P_POLEARMS);
				pline("You can now learn the polearm skill!");
				P_MAX_SKILL(P_POLEARMS) = P_SKILLED;
			} else if (P_MAX_SKILL(P_POLEARMS) == P_UNSKILLED) {
				unrestrict_weapon_skill(P_POLEARMS);
				pline("You can now learn the polearm skill!");
				P_MAX_SKILL(P_POLEARMS) = P_SKILLED;
			} else if (P_MAX_SKILL(P_POLEARMS) == P_BASIC) {
				P_MAX_SKILL(P_POLEARMS) = P_SKILLED;
				pline("You can now become skilled with polearms!");
			} else if (P_MAX_SKILL(P_POLEARMS) == P_SKILLED) {
				P_MAX_SKILL(P_POLEARMS) = P_EXPERT;
				pline("You can now become expert with polearms!");
			} else if (P_MAX_SKILL(P_POLEARMS) == P_EXPERT) {
				P_MAX_SKILL(P_POLEARMS) = P_MASTER;
				pline("You can now become master with polearms!");
			} else if (P_MAX_SKILL(P_POLEARMS) == P_MASTER) {
				P_MAX_SKILL(P_POLEARMS) = P_GRAND_MASTER;
				pline("You can now become grand master with polearms!");
			} else if (P_MAX_SKILL(P_POLEARMS) == P_GRAND_MASTER) {
				P_MAX_SKILL(P_POLEARMS) = P_SUPREME_MASTER;
				pline("You can now become supreme master with polearms!");
			} else pline("Sadly your knowledge of the polearm skill is already maxed.");

		    }

		    if (otmp && otmp->oartifact == ART_P_U_E_U_U_U) {
			You("suddenly gain the ability to shoot more effectively!");

			if (P_MAX_SKILL(P_CROSSBOW) == P_ISRESTRICTED) {
				unrestrict_weapon_skill(P_CROSSBOW);
				pline("You can now learn the crossbow skill!");
			} else if (P_MAX_SKILL(P_CROSSBOW) == P_UNSKILLED) {
				unrestrict_weapon_skill(P_CROSSBOW);
				pline("You can now learn the crossbow skill!");
				P_MAX_SKILL(P_CROSSBOW) = P_BASIC;
			} else if (P_MAX_SKILL(P_CROSSBOW) == P_BASIC) {
				P_MAX_SKILL(P_CROSSBOW) = P_SKILLED;
				pline("You can now become skilled with crossbows!");
			} else if (P_MAX_SKILL(P_CROSSBOW) == P_SKILLED) {
				P_MAX_SKILL(P_CROSSBOW) = P_EXPERT;
				pline("You can now become expert with crossbows!");
			} else if (P_MAX_SKILL(P_CROSSBOW) == P_EXPERT) {
				P_MAX_SKILL(P_CROSSBOW) = P_MASTER;
				pline("You can now become master with crossbows!");
			} else if (P_MAX_SKILL(P_CROSSBOW) == P_MASTER) {
				P_MAX_SKILL(P_CROSSBOW) = P_GRAND_MASTER;
				pline("You can now become grand master with crossbows!");
			} else if (P_MAX_SKILL(P_CROSSBOW) == P_GRAND_MASTER) {
				P_MAX_SKILL(P_CROSSBOW) = P_SUPREME_MASTER;
				pline("You can now become supreme master with crossbows!");
			} else pline("Sadly your knowledge of the crossbow skill is already maxed.");

			if (P_MAX_SKILL(P_MISSILE_WEAPONS) == P_ISRESTRICTED) {
				unrestrict_weapon_skill(P_MISSILE_WEAPONS);
				pline("You can now learn the missile weapon skill!");
			} else if (P_MAX_SKILL(P_MISSILE_WEAPONS) == P_UNSKILLED) {
				unrestrict_weapon_skill(P_MISSILE_WEAPONS);
				pline("You can now learn the missile weapon skill!");
				P_MAX_SKILL(P_MISSILE_WEAPONS) = P_BASIC;
			} else if (P_MAX_SKILL(P_MISSILE_WEAPONS) == P_BASIC) {
				P_MAX_SKILL(P_MISSILE_WEAPONS) = P_SKILLED;
				pline("You can now become skilled with missile weapons!");
			} else if (P_MAX_SKILL(P_MISSILE_WEAPONS) == P_SKILLED) {
				P_MAX_SKILL(P_MISSILE_WEAPONS) = P_EXPERT;
				pline("You can now become expert with missile weapons!");
			} else if (P_MAX_SKILL(P_MISSILE_WEAPONS) == P_EXPERT) {
				P_MAX_SKILL(P_MISSILE_WEAPONS) = P_MASTER;
				pline("You can now become master with missile weapons!");
			} else if (P_MAX_SKILL(P_MISSILE_WEAPONS) == P_MASTER) {
				P_MAX_SKILL(P_MISSILE_WEAPONS) = P_GRAND_MASTER;
				pline("You can now become grand master with missile weapons!");
			} else if (P_MAX_SKILL(P_MISSILE_WEAPONS) == P_GRAND_MASTER) {
				P_MAX_SKILL(P_MISSILE_WEAPONS) = P_SUPREME_MASTER;
				pline("You can now become supreme master with missile weapons!");
			} else pline("Sadly your knowledge of the missile weapon skill is already maxed.");

		    }

		    if (otmp && otmp->oartifact == ART_SHOTTE_RAIGHT) {
			You_feel("more capable of firing a bow...");

			if (P_MAX_SKILL(P_BOW) == P_ISRESTRICTED) {
				unrestrict_weapon_skill(P_BOW);
				pline("You can now learn the bow skill!");
				P_MAX_SKILL(P_BOW) = P_SKILLED;
			} else if (P_MAX_SKILL(P_BOW) == P_UNSKILLED) {
				unrestrict_weapon_skill(P_BOW);
				pline("You can now learn the bow skill!");
				P_MAX_SKILL(P_BOW) = P_SKILLED;
			} else if (P_MAX_SKILL(P_BOW) == P_BASIC) {
				P_MAX_SKILL(P_BOW) = P_EXPERT;
				pline("You can now become expert with bows!");
			} else if (P_MAX_SKILL(P_BOW) == P_SKILLED) {
				P_MAX_SKILL(P_BOW) = P_MASTER;
				pline("You can now become master with bows!");
			} else if (P_MAX_SKILL(P_BOW) == P_EXPERT) {
				P_MAX_SKILL(P_BOW) = P_GRAND_MASTER;
				pline("You can now become grand master with bows!");
			} else if (P_MAX_SKILL(P_BOW) == P_MASTER) {
				P_MAX_SKILL(P_BOW) = P_SUPREME_MASTER;
				pline("You can now become supreme master with bows!");
			} else if (P_MAX_SKILL(P_BOW) == P_GRAND_MASTER) {
				P_MAX_SKILL(P_BOW) = P_SUPREME_MASTER;
				pline("You can now become supreme master with bows!");
			} else pline("Sadly your knowledge of the bow skill is already maxed.");

		    }

		    if (otmp && otmp->oartifact == ART_HEIDENEI) {
			pline("Something seems to improve your ability to use a sling...");
			pline("Check out the #enhance menu to see what's changed!");

			if (P_MAX_SKILL(P_SLING) == P_ISRESTRICTED) {
				unrestrict_weapon_skill(P_SLING);
				P_MAX_SKILL(P_SLING) = rn2(2) ? P_SKILLED : P_EXPERT;
			} else if (P_MAX_SKILL(P_SLING) == P_UNSKILLED) {
				unrestrict_weapon_skill(P_SLING);
				P_MAX_SKILL(P_SLING) = rn2(2) ? P_SKILLED : P_EXPERT;
			} else if (P_MAX_SKILL(P_SLING) == P_BASIC) {
				P_MAX_SKILL(P_SLING) = rn2(2) ? P_MASTER : P_EXPERT;
			} else if (P_MAX_SKILL(P_SLING) == P_SKILLED) {
				P_MAX_SKILL(P_SLING) = rn2(2) ? P_MASTER : P_GRAND_MASTER;
			} else if (P_MAX_SKILL(P_SLING) == P_EXPERT) {
				P_MAX_SKILL(P_SLING) = rn2(2) ? P_SUPREME_MASTER : P_GRAND_MASTER;
			} else if (P_MAX_SKILL(P_SLING) == P_MASTER) {
				P_MAX_SKILL(P_SLING) = P_SUPREME_MASTER;
			} else if (P_MAX_SKILL(P_SLING) == P_GRAND_MASTER) {
				P_MAX_SKILL(P_SLING) = P_SUPREME_MASTER;
			} else pline("Sadly your knowledge of the sling skill is already maxed.");

		    }

		    if (otmp && otmp->oartifact == ART_MAIN_CONTAINER) {
			int maincontainerclass = WEAPON_CLASS;
			int maincontaineramount = 10;

			register struct obj *ocont;

			if (!rn2(1000)) maincontainerclass = BALL_CLASS;
			else if (!rn2(2000)) maincontainerclass = CHAIN_CLASS;
			else if (!rn2(1000)) maincontainerclass = VENOM_CLASS;
			else if (!rn2(1000)) maincontainerclass = ROCK_CLASS;
			else if (!rn2(1000)) maincontainerclass = IMPLANT_CLASS;
			else switch (rnd(11)) {
				case 1: maincontainerclass = WEAPON_CLASS; break;
				case 2: maincontainerclass = ARMOR_CLASS; break;
				case 3: maincontainerclass = RING_CLASS; break;
				case 4: maincontainerclass = AMULET_CLASS; break;
				case 5: maincontainerclass = WAND_CLASS; break;
				case 6: maincontainerclass = SPBOOK_CLASS; break;
				case 7: maincontainerclass = SCROLL_CLASS; break;
				case 8: maincontainerclass = POTION_CLASS; break;
				case 9: maincontainerclass = TOOL_CLASS; break;
				case 10: maincontainerclass = FOOD_CLASS; break;
				case 11: maincontainerclass = GEM_CLASS; break;
			}

			while (maincontaineramount > 0) {
				maincontaineramount--;
				ocont = mkobj(maincontainerclass, FALSE, FALSE);
				if (ocont) {
					ocont->owt = weight(ocont);
					(void) add_to_container(otmp, ocont, TRUE);
				}
			}

		    }

		    if (otmp && otmp->oartifact == ART_BLACKSMITH_S_FORGE) {
			int maincontainerclass = WEAPON_CLASS;
			int maincontaineramount = 3;

			register struct obj *ocont;

			while (maincontaineramount > 0) {
				maincontaineramount--;
				ocont = mkobj(maincontainerclass, FALSE, FALSE);
				if (ocont) {
					ocont->owt = weight(ocont);
					(void) add_to_container(otmp, ocont, TRUE);
				}
			}

			maincontainerclass = ARMOR_CLASS;
			maincontaineramount = 3;

			while (maincontaineramount > 0) {
				maincontaineramount--;
				ocont = mkobj(maincontainerclass, FALSE, FALSE);
				if (ocont) {
					ocont->owt = weight(ocont);
					(void) add_to_container(otmp, ocont, TRUE);
				}
			}

		    }

		    if (otmp && otmp->oartifact == ART_MARC_S_WEAPON_MEMORY) {
			int maincontainerclass = WEAPON_CLASS;
			int maincontaineramount = 10;

			register struct obj *ocont;

			while (maincontaineramount > 0) {
				maincontaineramount--;
				ocont = mkobj(maincontainerclass, FALSE, FALSE);
				if (ocont) {
					ocont->owt = weight(ocont);
					(void) add_to_container(otmp, ocont, TRUE);
				}
			}

		    }

		    if (otmp && otmp->oartifact == ART_FORTH_TOOLBOX) {
			int maincontainerclass = TOOL_CLASS;
			int maincontaineramount = rn1(6,6);

			register struct obj *ocont;

			while (maincontaineramount > 0) {
				maincontaineramount--;
				ocont = mkobj(maincontainerclass, FALSE, FALSE);
				if (ocont) {
					ocont->owt = weight(ocont);
					(void) add_to_container(otmp, ocont, TRUE);
				}
			}

		    }

		    if (otmp && otmp->oartifact == ART_ARMERVAULT) {

			register struct obj *ocont;

			ocont = mksobj(randartsuit(), TRUE, FALSE, FALSE);
			if (ocont) {
				ocont->owt = weight(ocont);
				(void) add_to_container(otmp, ocont, TRUE);
			}
			ocont = mksobj(randartsuit(), TRUE, FALSE, FALSE);
			if (ocont) {
				ocont->owt = weight(ocont);
				(void) add_to_container(otmp, ocont, TRUE);
			}
			ocont = mksobj(randartshirt(), TRUE, FALSE, FALSE);
			if (ocont) {
				ocont->owt = weight(ocont);
				(void) add_to_container(otmp, ocont, TRUE);
			}
			ocont = mksobj(randartshirt(), TRUE, FALSE, FALSE);
			if (ocont) {
				ocont->owt = weight(ocont);
				(void) add_to_container(otmp, ocont, TRUE);
			}
			ocont = mksobj(randartcloak(), TRUE, FALSE, FALSE);
			if (ocont) {
				ocont->owt = weight(ocont);
				(void) add_to_container(otmp, ocont, TRUE);
			}
			ocont = mksobj(randartcloak(), TRUE, FALSE, FALSE);
			if (ocont) {
				ocont->owt = weight(ocont);
				(void) add_to_container(otmp, ocont, TRUE);
			}
			ocont = mksobj(randarthelm(), TRUE, FALSE, FALSE);
			if (ocont) {
				ocont->owt = weight(ocont);
				(void) add_to_container(otmp, ocont, TRUE);
			}
			ocont = mksobj(randarthelm(), TRUE, FALSE, FALSE);
			if (ocont) {
				ocont->owt = weight(ocont);
				(void) add_to_container(otmp, ocont, TRUE);
			}
			ocont = mksobj(randartgloves(), TRUE, FALSE, FALSE);
			if (ocont) {
				ocont->owt = weight(ocont);
				(void) add_to_container(otmp, ocont, TRUE);
			}
			ocont = mksobj(randartgloves(), TRUE, FALSE, FALSE);
			if (ocont) {
				ocont->owt = weight(ocont);
				(void) add_to_container(otmp, ocont, TRUE);
			}
			ocont = mksobj(randartshield(), TRUE, FALSE, FALSE);
			if (ocont) {
				ocont->owt = weight(ocont);
				(void) add_to_container(otmp, ocont, TRUE);
			}
			ocont = mksobj(randartshield(), TRUE, FALSE, FALSE);
			if (ocont) {
				ocont->owt = weight(ocont);
				(void) add_to_container(otmp, ocont, TRUE);
			}
			ocont = mksobj(randartboots(), TRUE, FALSE, FALSE);
			if (ocont) {
				ocont->owt = weight(ocont);
				(void) add_to_container(otmp, ocont, TRUE);
			}
			ocont = mksobj(randartboots(), TRUE, FALSE, FALSE);
			if (ocont) {
				ocont->owt = weight(ocont);
				(void) add_to_container(otmp, ocont, TRUE);
			}

		    }

		    if (otmp && otmp->oartifact == ART_WIELD_HEAVY) {
			int maincontainerclass = BALL_CLASS;
			int maincontaineramount = 2;

			register struct obj *ocont;

			while (maincontaineramount > 0) {
				maincontaineramount--;
				ocont = mkobj(maincontainerclass, FALSE, FALSE);
				if (ocont) {
					ocont->owt = weight(ocont);
					(void) add_to_container(otmp, ocont, TRUE);
				}
			}

			maincontainerclass = CHAIN_CLASS;
			maincontaineramount = 2;

			while (maincontaineramount > 0) {
				maincontaineramount--;
				ocont = mkobj(maincontainerclass, FALSE, FALSE);
				if (ocont) {
					ocont->owt = weight(ocont);
					(void) add_to_container(otmp, ocont, TRUE);
				}
			}

		    }

		    if (otmp && otmp->oartifact == ART_FAILPRIZE) {
			if (Has_contents(otmp)) delete_contents(otmp);
		    }

		    if (otmp && otmp->oartifact == ART_EQUIFRIEND) {
			register struct obj *ocont;
			ocont = mkobj(WEAPON_CLASS, FALSE, FALSE);
			if (ocont) {
				ocont->owt = weight(ocont);
				(void) add_to_container(otmp, ocont, TRUE);
			}
			ocont = mkobj(ARMOR_CLASS, FALSE, FALSE);
			if (ocont) {
				ocont->owt = weight(ocont);
				(void) add_to_container(otmp, ocont, TRUE);
			}

		    }

		    if (otmp && otmp->oartifact == ART_TOOLBOX) {
			int maincontaineramount = 3;

			register struct obj *ocont;

			while (maincontaineramount > 0) {
				maincontaineramount--;
				ocont = mkobj(TOOL_CLASS, FALSE, FALSE);
				if (ocont) {
					ocont->owt = weight(ocont);
					(void) add_to_container(otmp, ocont, TRUE);
				}
			}

		    }

		    if (otmp && otmp->oartifact == ART_IMPLANTOLOGY) {
			int maincontaineramount = rnd(3);

			register struct obj *ocont;

			while (maincontaineramount > 0) {
				maincontaineramount--;
				ocont = mkobj(IMPLANT_CLASS, FALSE, FALSE);
				if (ocont) {
					ocont->owt = weight(ocont);
					(void) add_to_container(otmp, ocont, TRUE);
				}
			}

		    }

		    if (otmp && otmp->oartifact == ART_SPELLIBRARY) {
			int maincontaineramount = rnd(3);

			register struct obj *ocont;

			while (maincontaineramount > 0) {
				maincontaineramount--;
				ocont = mkobj(SPBOOK_CLASS, FALSE, FALSE);
				if (ocont) {
					ocont->owt = weight(ocont);
					(void) add_to_container(otmp, ocont, TRUE);
				}
			}

		    }

		    if (otmp && otmp->oartifact == ART_VENOSTASH) {
			int maincontaineramount = rnd(5);

			register struct obj *ocont;

			while (maincontaineramount > 0) {
				maincontaineramount--;
				ocont = mkobj(VENOM_CLASS, FALSE, FALSE);
				if (ocont) {
					ocont->owt = weight(ocont);
					(void) add_to_container(otmp, ocont, TRUE);
				}
			}

		    }

		    if (otmp && otmp->oartifact == ART_DEMONSEAL) {
			int maincontainerclass = WEAPON_CLASS;
			int maincontaineramount = 50;

			register struct obj *ocont;

			if (!rn2(1000)) maincontainerclass = BALL_CLASS;
			else if (!rn2(2000)) maincontainerclass = CHAIN_CLASS;
			else if (!rn2(1000)) maincontainerclass = VENOM_CLASS;
			else if (!rn2(1000)) maincontainerclass = ROCK_CLASS;
			else if (!rn2(1000)) maincontainerclass = IMPLANT_CLASS;
			else switch (rnd(11)) {
				case 1: maincontainerclass = WEAPON_CLASS; break;
				case 2: maincontainerclass = ARMOR_CLASS; break;
				case 3: maincontainerclass = RING_CLASS; break;
				case 4: maincontainerclass = AMULET_CLASS; break;
				case 5: maincontainerclass = WAND_CLASS; break;
				case 6: maincontainerclass = SPBOOK_CLASS; break;
				case 7: maincontainerclass = SCROLL_CLASS; break;
				case 8: maincontainerclass = POTION_CLASS; break;
				case 9: maincontainerclass = TOOL_CLASS; break;
				case 10: maincontainerclass = FOOD_CLASS; break;
				case 11: maincontainerclass = GEM_CLASS; break;
			}

			while (maincontaineramount > 0) {
				maincontaineramount--;
				ocont = mkobj(maincontainerclass, FALSE, FALSE);
				if (ocont) {
					ocont->owt = weight(ocont);
					(void) add_to_container(otmp, ocont, TRUE);
				}
			}

		    }

		    if (otmp && otmp->oartifact == ART_HOARDS_OF_TREASURE) {

			int maincontaineramount = 50;

			register struct obj *ocont;

			while (maincontaineramount > 0) {
				maincontaineramount--;
				ocont = mkobj(RANDOM_CLASS, FALSE, FALSE);
				if (ocont) {
					ocont->owt = weight(ocont);
					(void) add_to_container(otmp, ocont, TRUE);
				}
			}

		    }

		    if (otmp && otmp->oartifact == ART_IT_S_TOO_HEAVY_FOR_YOUR) {

			register struct obj *ocont;

			ocont = mkobj(BALL_CLASS, FALSE, FALSE);
			if (ocont) {
				ocont->owt = weight(ocont);
				(void) add_to_container(otmp, ocont, TRUE);
			}

		    }

		    if (otmp && otmp->oartifact == ART_ELTRA_GREETINGS) {
			register struct obj *ocont;

			ocont = mkobj(WEAPON_CLASS, FALSE, FALSE);
			if (ocont) {
				ocont->owt = weight(ocont);
				(void) add_to_container(otmp, ocont, TRUE);
			}
			ocont = mkobj(ARMOR_CLASS, FALSE, FALSE);
			if (ocont) {
				ocont->owt = weight(ocont);
				(void) add_to_container(otmp, ocont, TRUE);
			}
			ocont = mkobj(RING_CLASS, FALSE, FALSE);
			if (ocont) {
				ocont->owt = weight(ocont);
				(void) add_to_container(otmp, ocont, TRUE);
			}
			ocont = mkobj(AMULET_CLASS, FALSE, FALSE);
			if (ocont) {
				ocont->owt = weight(ocont);
				(void) add_to_container(otmp, ocont, TRUE);
			}
			ocont = mkobj(IMPLANT_CLASS, FALSE, FALSE);
			if (ocont) {
				ocont->owt = weight(ocont);
				(void) add_to_container(otmp, ocont, TRUE);
			}
			ocont = mkobj(TOOL_CLASS, FALSE, FALSE);
			if (ocont) {
				ocont->owt = weight(ocont);
				(void) add_to_container(otmp, ocont, TRUE);
			}
			ocont = mkobj(FOOD_CLASS, FALSE, FALSE);
			if (ocont) {
				ocont->owt = weight(ocont);
				(void) add_to_container(otmp, ocont, TRUE);
			}
			ocont = mkobj(POTION_CLASS, FALSE, FALSE);
			if (ocont) {
				ocont->owt = weight(ocont);
				(void) add_to_container(otmp, ocont, TRUE);
			}
			ocont = mkobj(SCROLL_CLASS, FALSE, FALSE);
			if (ocont) {
				ocont->owt = weight(ocont);
				(void) add_to_container(otmp, ocont, TRUE);
			}
			ocont = mkobj(SPBOOK_CLASS, FALSE, FALSE);
			if (ocont) {
				ocont->owt = weight(ocont);
				(void) add_to_container(otmp, ocont, TRUE);
			}
			ocont = mkobj(WAND_CLASS, FALSE, FALSE);
			if (ocont) {
				ocont->owt = weight(ocont);
				(void) add_to_container(otmp, ocont, TRUE);
			}
			ocont = mkobj(COIN_CLASS, FALSE, FALSE);
			if (ocont) {
				ocont->owt = weight(ocont);
				(void) add_to_container(otmp, ocont, TRUE);
			}
			ocont = mkobj(GEM_CLASS, FALSE, FALSE);
			if (ocont) {
				ocont->owt = weight(ocont);
				(void) add_to_container(otmp, ocont, TRUE);
			}
			ocont = mkobj(ROCK_CLASS, FALSE, FALSE);
			if (ocont) {
				ocont->owt = weight(ocont);
				(void) add_to_container(otmp, ocont, TRUE);
			}
			ocont = mkobj(BALL_CLASS, FALSE, FALSE);
			if (ocont) {
				ocont->owt = weight(ocont);
				(void) add_to_container(otmp, ocont, TRUE);
			}
			ocont = mkobj(CHAIN_CLASS, FALSE, FALSE);
			if (ocont) {
				ocont->owt = weight(ocont);
				(void) add_to_container(otmp, ocont, TRUE);
			}
			ocont = mkobj(VENOM_CLASS, FALSE, FALSE);
			if (ocont) {
				ocont->owt = weight(ocont);
				(void) add_to_container(otmp, ocont, TRUE);
			}

		    }

		    if (otmp && otmp->oartifact == ART_GIANT_S_CONTAINER) {

			register struct obj *ocont;

			ocont = mkobj(RANDOM_CLASS, FALSE, FALSE);
			if (ocont) {
				ocont->owt = weight(ocont);
				(void) add_to_container(otmp, ocont, TRUE);
			}

		    }

		    if (otmp && otmp->oartifact == ART_BOOTY_CASE) {

			int maincontaineramount = rnd(3);

			register struct obj *ocont;

			while (maincontaineramount > 0) {
				maincontaineramount--;
				ocont = mkobj(RANDOM_CLASS, FALSE, FALSE);
				if (ocont) {
					ocont->owt = weight(ocont);
					(void) add_to_container(otmp, ocont, TRUE);
				}
			}

		    }

		    if (otmp && otmp->oartifact == ART_PIRATE_TREASURE) {

			int maincontaineramount = rnd(6);

			register struct obj *ocont;

			while (maincontaineramount > 0) {
				maincontaineramount--;
				ocont = mkobj(RANDOM_CLASS, FALSE, FALSE);
				if (ocont) {
					ocont->owt = weight(ocont);
					(void) add_to_container(otmp, ocont, TRUE);
				}
			}

		    }

		    if (otmp && otmp->oartifact == ART_HOLDYMANY) {

			int maincontaineramount = 5;

			register struct obj *ocont;

			while (maincontaineramount > 0) {
				maincontaineramount--;
				ocont = mkobj(RANDOM_CLASS, FALSE, FALSE);
				if (ocont) {
					ocont->owt = weight(ocont);
					(void) add_to_container(otmp, ocont, TRUE);
				}
			}

		    }

		    if (otmp && otmp->oartifact == ART_SELF_SIMILARITY) {
			register struct obj *ocont;

			ocont = mksobj(otmp->otyp, TRUE, FALSE, FALSE);
			if (ocont) {
				ocont->owt = weight(ocont);
				(void) add_to_container(otmp, ocont, TRUE);
			}

		    }

		    if (otmp && otmp->oartifact == ART_SEVERAL_DUNGEONS_WORTH_OF_) {
			register struct obj *ocont;

			ocont = mksobj(TREASURE_CHEST, TRUE, FALSE, FALSE);
			if (ocont) {
				ocont->owt = weight(ocont);
				(void) add_to_container(otmp, ocont, TRUE);
			}
			ocont = mksobj(LOOT_CHEST, TRUE, FALSE, FALSE);
			if (ocont) {
				ocont->owt = weight(ocont);
				(void) add_to_container(otmp, ocont, TRUE);
			}

		    }

		    if (otmp && otmp->oartifact == ART_KILILILILI_KILI) {
			register struct obj *ocont;

			ocont = mksobj(SCR_WISHING, TRUE, FALSE, FALSE);
			if (ocont) {
				curse(ocont);
				ocont->hvycurse = TRUE;
				ocont->owt = weight(ocont);
				(void) add_to_container(otmp, ocont, TRUE);
			}

		    }

		    if (otmp && otmp->oartifact == ART_OMMMMMMMG_WISH_GET) {
			register struct obj *ocont;

			ocont = mksobj(SCR_WISHING, TRUE, FALSE, FALSE);
			if (ocont) {
				ocont->owt = weight(ocont);
				(void) add_to_container(otmp, ocont, TRUE);
			}

		    }

		    if (otmp && otmp->oartifact == ART_IT_S_TOO_GREIT_FOR_YOU) {
			register struct obj *ocont;

			ocont = mksobj(TREASURE_CHEST, TRUE, FALSE, FALSE);
			if (ocont) {
				ocont->owt = weight(ocont);
				(void) add_to_container(otmp, ocont, TRUE);
			}

		    }

		    if (otmp && otmp->oartifact == ART_CHEST_WITHIN) {
			register struct obj *ocont;

			ocont = mksobj(CHEST, TRUE, FALSE, FALSE);
			if (ocont) {
				ocont->owt = weight(ocont);
				(void) add_to_container(otmp, ocont, TRUE);
			}

		    }

		    if (otmp && otmp->oartifact == ART_MEGAKITROOFTM) {
			register struct obj *ocont;

			ocont = mksobj(SCR_RELOCATION, TRUE, FALSE, FALSE);
			if (ocont) {
				ocont->quan = 2;
				ocont->owt = weight(ocont);
				(void) add_to_container(otmp, ocont, TRUE);
			}

			ocont = mksobj(SCR_RETURN, TRUE, FALSE, FALSE);
			if (ocont) {
				ocont->quan = 5;
				ocont->owt = weight(ocont);
				(void) add_to_container(otmp, ocont, TRUE);
			}

			ocont = mksobj(POT_DOWN_LEVEL, TRUE, FALSE, FALSE);
			if (ocont) {
				ocont->quan = 1;
				ocont->owt = weight(ocont);
				(void) add_to_container(otmp, ocont, TRUE);
			}

			ocont = mksobj(POT_GAIN_LEVEL, TRUE, FALSE, FALSE);
			if (ocont) {
				ocont->quan = 3;
				ocont->owt = weight(ocont);
				(void) add_to_container(otmp, ocont, TRUE);
			}

			ocont = mksobj(WAN_TRAP_DISARMING, TRUE, FALSE, FALSE);
			if (ocont) {
				ocont->owt = weight(ocont);
				(void) add_to_container(otmp, ocont, TRUE);
			}

		    }

		    if (otmp && otmp->oartifact == ART_ASSLOAD_OF_LOOT) {

			int maincontaineramount = rn1(100, 100);

			register struct obj *ocont;

			while (maincontaineramount > 0) {
				maincontaineramount--;
				ocont = mkobj(RANDOM_CLASS, FALSE, FALSE);
				if (ocont) {
					ocont->owt = weight(ocont);
					(void) add_to_container(otmp, ocont, TRUE);
				}
			}

		    }

		    if (otmp && otmp->oartifact == ART_CORONA_S_TOLL) {
			int maincontaineramount = rnd(120);

			register struct obj *ocont;

			while (maincontaineramount > 0) {
				maincontaineramount--;
				ocont = mksobj(!rn2(3) ? PILL : rn2(2) ? BANDAGE : PHIAL, TRUE, FALSE, FALSE);
				if (ocont) {
					ocont->owt = weight(ocont);
					(void) add_to_container(otmp, ocont, TRUE);
				}
			}

		    }

		    if (otmp && otmp->oartifact == ART_SYKES_S_INFINITY) {
			int maincontaineramount = rnd(180);

			register struct obj *ocont;

			while (maincontaineramount > 0) {
				maincontaineramount--;
				ocont = mksobj(BANDAGE, TRUE, FALSE, FALSE);
				if (ocont) {
					ocont->owt = weight(ocont);
					(void) add_to_container(otmp, ocont, TRUE);
				}
			}

		    }

		    if (otmp && otmp->oartifact == ART_FORTY_FOUR_IS_LUCK) {

			register struct obj *ocont;

			int extraboxitems = 5;
			while (extraboxitems > 0) {
				extraboxitems--;
				ocont = mksobj(makemusableitem(), TRUE, TRUE, FALSE);
				if (ocont) {
					ocont->owt = weight(ocont);
					(void) add_to_container(otmp, ocont, TRUE);
				}
			}

		    }

		    if (otmp && otmp->oartifact == ART_EATBONANZA) {

			register struct obj *ocont;

			int maincontaineramount = rnd(100);

			while (maincontaineramount > 0) {
				maincontaineramount--;
				register struct obj *ocont;
				ocont = mksobj(CORPSE, TRUE, FALSE, FALSE);
				if (ocont) {

					ocont->age = 0L;
					ocont->icedobject = TRUE;
					if (ocont->timed) {
					    (void) stop_timer(ROT_CORPSE, (void *)ocont);
					    (void) stop_timer(MOLDY_CORPSE, (void *)ocont);
					    (void) stop_timer(REVIVE_MON, (void *)ocont);
					}

					ocont->owt = weight(ocont);
					(void) add_to_container(otmp, ocont, TRUE);
				}
			}
		    }


		    if (otmp && otmp->oartifact == ART_WEAPONMEMORY) {

			int maincontaineramount = 10;

			register struct obj *ocont;

			while (maincontaineramount > 0) {
				maincontaineramount--;
				ocont = mkobj(WEAPON_CLASS, FALSE, FALSE);
				if (ocont) {
					ocont->owt = weight(ocont);
					(void) add_to_container(otmp, ocont, TRUE);
				}
			}

		    }

		    if (otmp && otmp->oartifact == ART_ARMORMEMORY) {

			int maincontaineramount = 10;

			register struct obj *ocont;

			while (maincontaineramount > 0) {
				maincontaineramount--;
				ocont = mkobj(ARMOR_CLASS, FALSE, FALSE);
				if (ocont) {
					ocont->owt = weight(ocont);
					(void) add_to_container(otmp, ocont, TRUE);
				}
			}

		    }

		    if (otmp && otmp->oartifact == ART_EMERGENCY_CASH) {

			register struct obj *ocont;
			ocont = mksobj(GOLD_PIECE, FALSE, FALSE, FALSE);
			ocont->quan = rn1(10000,10000);
			if (ocont) {
				ocont->owt = weight(ocont);
				(void) add_to_container(otmp, ocont, TRUE);
			}
		    }

		    if (otmp && otmp->oartifact == ART_DOLLAR_DEPOSIT) {

			register struct obj *ocont;
			ocont = mksobj(GOLD_PIECE, FALSE, FALSE, FALSE);
			ocont->quan = 10000;
			if (ocont) {
				ocont->owt = weight(ocont);
				(void) add_to_container(otmp, ocont, TRUE);
			}
		    }

		    if (otmp && otmp->oartifact == ART_GET_RICH_FAST) {

			register struct obj *ocont;
			ocont = mksobj(GOLD_PIECE, FALSE, FALSE, FALSE);
			ocont->quan = 1000000;
			if (ocont) {
				ocont->owt = weight(ocont);
				(void) add_to_container(otmp, ocont, TRUE);
			}
		    }

		    if (otmp && otmp->oartifact == ART_MAKE_MUCHO_MONEY) {

			register struct obj *ocont;
			ocont = mksobj(GOLD_PIECE, FALSE, FALSE, FALSE);
			ocont->quan = 100000;
			if (ocont) {
				ocont->owt = weight(ocont);
				(void) add_to_container(otmp, ocont, TRUE);
			}
		    }

		    if (otmp && otmp->oartifact == ART_OORTOCASH) {

			register struct obj *ocont;
			ocont = mksobj(GOLD_PIECE, FALSE, FALSE, FALSE);
			ocont->quan = rnz(2000);
			if (ocont) {
				ocont->owt = weight(ocont);
				(void) add_to_container(otmp, ocont, TRUE);
			}
		    }

		    if (otmp && otmp->oartifact == ART_ARTI_LOCKBOX) {
			register struct obj *ocont;

			boolean havegifts = u.ugifts;

			if (!havegifts) u.ugifts++;

			ocont = mk_artifact((struct obj *)0, !rn2(3) ? A_CHAOTIC : rn2(2) ? A_NEUTRAL : A_LAWFUL, TRUE);
			if (ocont) {
				ocont->owt = weight(ocont);
				(void) add_to_container(otmp, ocont, TRUE);
			}

			if (!havegifts) u.ugifts--;

		    }

		    if (otmp && otmp->oartifact == ART_RURIHUNT) {
			register struct obj *ocont;

			int ruricount = rnd(3);
			while (ruricount > 0) {

				ruricount--;
				boolean havegifts = u.ugifts;

				if (!havegifts) u.ugifts++;

				ocont = mk_artifact((struct obj *)0, !rn2(3) ? A_CHAOTIC : rn2(2) ? A_NEUTRAL : A_LAWFUL, TRUE);
				if (ocont) {
					ocont->owt = weight(ocont);
					(void) add_to_container(otmp, ocont, TRUE);
				}

				if (!havegifts) u.ugifts--;
			}

		    }

		    if (otmp && otmp->oartifact == ART_BAEAU) {
			otmp->spe += rnd(10);
		    }
		    if (otmp && otmp->oartifact == ART_YOUR_LUCKY_DAY) {
			switch (otmp->otyp) {
				case WAN_WISHING:
				case WAN_CHARGING:
				case WAN_ACQUIREMENT:
				case WAN_GAIN_LEVEL:
				case WAN_INCREASE_MAX_HITPOINTS:
					otmp->spe += Role_if(PM_WANDKEEPER) ? 3 : 1;
					break;
				default:
					otmp->spe += Role_if(PM_WANDKEEPER) ? 50 : 20;
					break;
			}
		    }
		    if (otmp && otmp->oartifact == ART_TADA) {
			otmp->spe += 10;
		    }
		    if (otmp && otmp->oartifact == ART_LIBRARY_HIDING) {
			otmp->oinvis = TRUE;
		    }
		    if (otmp && otmp->oartifact == ART_DAT_S_GOD) {
			otmp->oerodeproof = TRUE;
		    }
		    if (otmp && otmp->oartifact == ART_SPACE_BABY) {
			otmp->oerodeproof = TRUE;
		    }
		    if (otmp && otmp->oartifact == ART_DON_T_GO_AWAY) {
			otmp->oerodeproof = TRUE;
		    }
		    if (otmp && otmp->oartifact == ART_SUK_ME_HAHAHAHAHAH) {
			otmp->greased = rnd(3);
		    }
		    if (otmp && otmp->oartifact == ART_UPPER_SMARTO) {
			otmp->greased = 3;
		    }
		    if (otmp && otmp->oartifact == ART_FAEAUAPART_SUUN) {
			otmp->oeroded = 3;
		    }
		    if (otmp && otmp->oartifact == ART_HELIOKOPIS_S_SHORT_REAPPEA) {
			otmp->spe += 5;
		    }
		    if (otmp && otmp->oartifact == ART_START_WITH_EVERYTHING) {
			otmp->greased = 3;
			otmp->oerodeproof = TRUE;
			otmp->enchantment = randenchantment();
		    }
		    if (otmp && otmp->oartifact == ART_WEAR_OFF_THE_DAMN_RNG) {
			otmp->greased = 3;
		    }
		    if (otmp && otmp->oartifact == ART_IDEAL_BASE) {
			if (rn2(2)) {
				otmp->oeroded = rnd(3);
				if (!rn2(3)) otmp->oeroded2 = rnd(3);
			} else {
				otmp->oeroded2 = rnd(3);
				if (!rn2(3)) otmp->oeroded = rnd(3);
			}
		    }
		    if (otmp && otmp->oartifact == ART_WHO_CARES_ABOUT_A_LITTLE_R) {
			if (otmp->oeroded < 1) otmp->oeroded = 1;
		    }
		    if (otmp && otmp->oartifact == ART_BLEERGLANG) {
			if (otmp->oeroded < 1) otmp->oeroded = 1;
		    }
		    if (otmp && otmp->oartifact == ART_NOTHING_BUT_FILLER) {
			otmp->oerodeproof = TRUE;
			if (rn2(2)) {
				otmp->oeroded = rnd(3);
				if (!rn2(3)) otmp->oeroded2 = rnd(3);
			} else {
				otmp->oeroded2 = rnd(3);
				if (!rn2(3)) otmp->oeroded = rnd(3);
			}
		    }
		    if (otmp && otmp->oartifact == ART_FIND_ME_NEVERTHELESS) {
			otmp->oinvis = otmp->oinvisreal = TRUE;
		    }
		    if (otmp && otmp->oartifact == ART_STRONG_) {
			otmp->spe += rn1(7,7);
		    }

		    if (otmp->oartifact == ART_PECULIAR_MARKINGS) otmp->spe = 2;

		    if (otmp && otmp->oartifact == ART_MODERN_DIGICAM) {
			otmp->spe *= 10;
		    }
		    if (otmp && otmp->oartifact == ART_DON_T_RUN_OUT_OF_HALLOWEEN) {
			otmp->spe *= 3;
		    }
		    if (otmp && otmp->oartifact == ART_BEH__TOO_EASY) {
			otmp->spe *= 2;
		    }
		    if (otmp && otmp->oartifact == ART_NUTRIROLL) {
			otmp->spe *= 3;
		    }
		    if (otmp && otmp->oartifact == ART_SING_S_STOCK) {
			otmp->spe *= 3;
		    }
		    if (otmp && otmp->oartifact == ART_SING_S_LAST_LAUGH) {
			otmp->spe *= 10;
		    }

		    if (otmp && otmp->oartifact == ART_BOAH_WHAT_A_STACK) {
			otmp->quan += 200;
			otmp->owt = weight(otmp);
		    }
		    if (otmp && otmp->oartifact == ART_FIRSTACKE) {
			otmp->quan += 15;
			otmp->owt = weight(otmp);
		    }
		    if (otmp && otmp->oartifact == ART_ITAK_HONE) {
			otmp->quan += 4;
			otmp->owt = weight(otmp);
		    }
		    if (otmp && otmp->oartifact == ART_SPARKLE_DEEDLE) {
			otmp->quan += 5;
			otmp->owt = weight(otmp);
		    }
		    if (otmp && otmp->oartifact == ART_BLOCKEL_EM) {
			otmp->quan += 10;
			otmp->owt = weight(otmp);
		    }
		    if (otmp && otmp->oartifact == ART_SYLVIE_S_NECKBAND) {
			otmp->quan += rnz(50);
			otmp->owt = weight(otmp);
		    }
		    if (otmp && otmp->oartifact == ART_MULTIPOT) {
			otmp->quan += rn1(6,6);
			otmp->owt = weight(otmp);
		    }
		    if (otmp && otmp->oartifact == ART_WIUNEW) {
			otmp->quan += rn1(4,4);
			otmp->owt = weight(otmp);
		    }
		    if (otmp && otmp->oartifact == ART_HEAP_FROM_THE_YARD) {
			otmp->quan += rn1(500,500);
			otmp->owt = weight(otmp);
		    }
		    if (otmp && otmp->oartifact == ART_PEWWWWWWW) {
			otmp->quan += rn1(9,9);
			otmp->owt = weight(otmp);
		    }
		    if (otmp && otmp->oartifact == ART_LITTLE_BOY) {
			otmp->quan += rnz(10);
			otmp->owt = weight(otmp);
		    }
		    if (otmp && otmp->oartifact == ART_DOHLOW) {
			otmp->quan += 4;
			otmp->owt = weight(otmp);
		    }
		    if (otmp && otmp->oartifact == ART_TROPICAL_WOOD_SELECTION) {
			otmp->quan += 4;
			otmp->owt = weight(otmp);
		    }
		    if (otmp && otmp->oartifact == ART_REGROWN_RESOURCE) {
			otmp->oerodeproof = TRUE;
			otmp->quan += 9;
			otmp->owt = weight(otmp);
		    }
		    if (otmp && otmp->oartifact == ART_JUMPING_FLAMING_HE_TIE_CLI) {
			otmp->quan += rnz(50);
			otmp->owt = weight(otmp);
		    }
		    if (otmp && otmp->oartifact == ART_SUNSET_SASAPARILLA) {
			otmp->quan += rn1(10,10);
			otmp->owt = weight(otmp);
		    }
		    if (otmp && otmp->oartifact == ART_POINTED_JAVELIN) {
			otmp->quan += rn1(5, 5);
			otmp->owt = weight(otmp);
		    }
		    if (otmp && otmp->oartifact == ART______STOCKPILE) {
			otmp->quan += 400;
			otmp->owt = weight(otmp);
		    }
		    if (otmp && otmp->oartifact == ART_WU_TSCHI_) {
			otmp->quan += rnd(10);
			otmp->owt = weight(otmp);
		    }
		    if (otmp && otmp->oartifact == ART_POEPOEPOEPOEOEU_) {
			otmp->quan += 5;
			otmp->owt = weight(otmp);
		    }
		    if (otmp && otmp->oartifact == ART_DOUBLECLASH) {
			otmp->quan += 1;
			otmp->owt = weight(otmp);
		    }
		    if (otmp && otmp->oartifact == ART_WELLDER_GRANT) {
			otmp->quan += rn1(3, 2);
			otmp->owt = weight(otmp);
		    }
		    if (otmp && otmp->oartifact == ART_KSSCHL__KSSCHL_) {
			otmp->quan += 400;
			otmp->owt = weight(otmp);
		    }
		    if (otmp && otmp->oartifact == ART_ZIEIEIE_) {
			otmp->quan += 400;
			otmp->owt = weight(otmp);
		    }
		    if (otmp && otmp->oartifact == ART_LOROFEM) {
			otmp->quan += rn1(7, 3);
			otmp->owt = weight(otmp);
		    }
		    if (otmp && otmp->oartifact == ART_THEO_S_BOX) {
			otmp->quan += rnd(otmp->quan * 4);
			otmp->owt = weight(otmp);
		    }
		    if (otmp && otmp->oartifact == ART_MUHISH) {
			otmp->quan *= 3;
			otmp->owt = weight(otmp);
		    }
		    if (otmp && otmp->oartifact == ART_AMMOFORM) {
			otmp->quan *= 2;
			otmp->owt = weight(otmp);
		    }
		    if (otmp && otmp->oartifact == ART_FRUITSTOCK) {
			otmp->quan *= 2;
			otmp->owt = weight(otmp);
		    }
		    if (otmp && otmp->oartifact == ART_AMMO_GALORE) {
			otmp->quan *= 5;
			otmp->owt = weight(otmp);
		    }
		    if (otmp && otmp->oartifact == ART_SENSHI_NO_BICHIKU) {
			otmp->quan *= 3;
			otmp->owt = weight(otmp);
		    }
		    if (otmp && otmp->oartifact == ART_LARGE_MAGAZINE) {
			otmp->quan *= 3;
			otmp->owt = weight(otmp);
		    }
		    if (otmp && otmp->oartifact == ART_COUPLE_IN_THE_BOX) {
			otmp->quan *= 3;
			otmp->owt = weight(otmp);
		    }
		    if (otmp && otmp->oartifact == ART_HUGESTOCK) {
			otmp->quan *= 5;
			otmp->owt = weight(otmp);
		    }
		    if (otmp && otmp->oartifact == ART_FLIUFLIUFLIUUUUUUU_) {
			otmp->quan *= 3;
			otmp->owt = weight(otmp);
		    }
		    if (otmp && otmp->oartifact == ART_KLARNIGUR) {
			otmp->quan *= 2;
			otmp->owt = weight(otmp);
		    }
		    if (otmp && otmp->oartifact == ART_COMPLETE_BUGNOSE) {
			pline("Lol, you have encountered a nose!");
		    }
		    if (otmp && otmp->oartifact == ART_LAMEMAKER) {
			IncreasedGravity += 500;
		    }
		    if (otmp && otmp->oartifact == ART_TSCHENEREYT_DA_SCHAINYS) {
			CompletelyBadPartBug |= FROMOUTSIDE;
		    }
		    if (otmp && otmp->oartifact == ART_SOME_SINISTER_DIFFICULTY) {
			BadPartBug += 20000;
		    }
		    if (otmp && otmp->oartifact == ART_SYLVIE_S_INADVERTENT_GLITC) {
			HighscoreBug += 15000;
		    }
		    if (otmp && otmp->oartifact == ART_DICE_NINE_SIDES_TWO) {
			destroy_item(POTION_CLASS, AD_VENO);
			destroy_item(FOOD_CLASS, AD_VENO);
			destroy_item(POTION_CLASS, AD_COLD);
			destroy_item(POTION_CLASS, AD_FIRE);
		      destroy_item(SCROLL_CLASS, AD_FIRE);
		      destroy_item(SPBOOK_CLASS, AD_FIRE);
			destroy_item(RING_CLASS, AD_ELEC);
			destroy_item(WAND_CLASS, AD_ELEC);
			destroy_item(AMULET_CLASS, AD_ELEC);
		    }
		    if (otmp && otmp->oartifact == ART_FIELD_INITED__SORRY) {
			int fieldtrapamount = rn1(11,11);
			while (fieldtrapamount > 0) {
				fieldtrapamount--;
				makerandomtrap(TRUE);
			}
		    }
		    if (otmp && otmp->oartifact == ART_COB_AUTO) {
			otmp->quan *= rn1(3,3);
			otmp->owt = weight(otmp);
			if (objects[otmp->otyp].oc_material != MT_COBALT) objects[otmp->otyp].oc_material = MT_COBALT;
		    }
		    if (otmp && otmp->oartifact == ART_ETHER_DAGGER) {
			if (objects[otmp->otyp].oc_material != MT_ETHER) objects[otmp->otyp].oc_material = MT_ETHER;
		    }
		    if (otmp && otmp->oartifact == ART_TRISHA_S_ABILITIES) {
			if (objects[otmp->otyp].oc_material != MT_STEEL) objects[otmp->otyp].oc_material = MT_STEEL;

			if (P_MAX_SKILL(P_CLUB) == P_ISRESTRICTED) {
				unrestrict_weapon_skill(P_CLUB);
			} else if (P_MAX_SKILL(P_CLUB) == P_UNSKILLED) {
				unrestrict_weapon_skill(P_CLUB);
				P_MAX_SKILL(P_CLUB) = P_BASIC;
			} else if (P_MAX_SKILL(P_CLUB) == P_BASIC) {
				P_MAX_SKILL(P_CLUB) = P_SKILLED;
			} else if (P_MAX_SKILL(P_CLUB) == P_SKILLED) {
				P_MAX_SKILL(P_CLUB) = P_EXPERT;
			} else if (P_MAX_SKILL(P_CLUB) == P_EXPERT) {
				P_MAX_SKILL(P_CLUB) = P_MASTER;
			} else if (P_MAX_SKILL(P_CLUB) == P_MASTER) {
				P_MAX_SKILL(P_CLUB) = P_GRAND_MASTER;
			} else if (P_MAX_SKILL(P_CLUB) == P_GRAND_MASTER) {
				P_MAX_SKILL(P_CLUB) = P_SUPREME_MASTER;
			}

			if (P_MAX_SKILL(P_MACE) == P_ISRESTRICTED) {
				unrestrict_weapon_skill(P_MACE);
			} else if (P_MAX_SKILL(P_MACE) == P_UNSKILLED) {
				unrestrict_weapon_skill(P_MACE);
				P_MAX_SKILL(P_MACE) = P_BASIC;
			} else if (P_MAX_SKILL(P_MACE) == P_BASIC) {
				P_MAX_SKILL(P_MACE) = P_SKILLED;
			} else if (P_MAX_SKILL(P_MACE) == P_SKILLED) {
				P_MAX_SKILL(P_MACE) = P_EXPERT;
			} else if (P_MAX_SKILL(P_MACE) == P_EXPERT) {
				P_MAX_SKILL(P_MACE) = P_MASTER;
			} else if (P_MAX_SKILL(P_MACE) == P_MASTER) {
				P_MAX_SKILL(P_MACE) = P_GRAND_MASTER;
			} else if (P_MAX_SKILL(P_MACE) == P_GRAND_MASTER) {
				P_MAX_SKILL(P_MACE) = P_SUPREME_MASTER;
			}

			if (P_MAX_SKILL(P_MORNING_STAR) == P_ISRESTRICTED) {
				unrestrict_weapon_skill(P_MORNING_STAR);
			} else if (P_MAX_SKILL(P_MORNING_STAR) == P_UNSKILLED) {
				unrestrict_weapon_skill(P_MORNING_STAR);
				P_MAX_SKILL(P_MORNING_STAR) = P_BASIC;
			} else if (P_MAX_SKILL(P_MORNING_STAR) == P_BASIC) {
				P_MAX_SKILL(P_MORNING_STAR) = P_SKILLED;
			} else if (P_MAX_SKILL(P_MORNING_STAR) == P_SKILLED) {
				P_MAX_SKILL(P_MORNING_STAR) = P_EXPERT;
			} else if (P_MAX_SKILL(P_MORNING_STAR) == P_EXPERT) {
				P_MAX_SKILL(P_MORNING_STAR) = P_MASTER;
			} else if (P_MAX_SKILL(P_MORNING_STAR) == P_MASTER) {
				P_MAX_SKILL(P_MORNING_STAR) = P_GRAND_MASTER;
			} else if (P_MAX_SKILL(P_MORNING_STAR) == P_GRAND_MASTER) {
				P_MAX_SKILL(P_MORNING_STAR) = P_SUPREME_MASTER;
			}

			if (P_MAX_SKILL(P_HAMMER) == P_ISRESTRICTED) {
				unrestrict_weapon_skill(P_HAMMER);
				P_MAX_SKILL(P_HAMMER) = P_SKILLED;
			} else if (P_MAX_SKILL(P_HAMMER) == P_UNSKILLED) {
				unrestrict_weapon_skill(P_HAMMER);
				P_MAX_SKILL(P_HAMMER) = P_SKILLED;
			} else if (P_MAX_SKILL(P_HAMMER) == P_BASIC) {
				P_MAX_SKILL(P_HAMMER) = P_EXPERT;
			} else if (P_MAX_SKILL(P_HAMMER) == P_SKILLED) {
				P_MAX_SKILL(P_HAMMER) = P_MASTER;
			} else if (P_MAX_SKILL(P_HAMMER) == P_EXPERT) {
				P_MAX_SKILL(P_HAMMER) = P_GRAND_MASTER;
			} else if (P_MAX_SKILL(P_HAMMER) == P_MASTER) {
				P_MAX_SKILL(P_HAMMER) = P_SUPREME_MASTER;
			} else if (P_MAX_SKILL(P_HAMMER) == P_GRAND_MASTER) {
				P_MAX_SKILL(P_HAMMER) = P_SUPREME_MASTER;
			}
			You("suddenly feel much more skilled with blunt weapons!");
		    }
		    if (otmp && otmp->oartifact == ART_TITODESC) {
			if (objects[otmp->otyp].oc_material != MT_TITANIUM) objects[otmp->otyp].oc_material = MT_TITANIUM;
		    }
		    if (otmp && otmp->oartifact == ART_LOW_SURPRISE) {
			otmp->spe += rnd(5);
			if (objects[otmp->otyp].oc_material != MT_CHITIN) objects[otmp->otyp].oc_material = MT_CHITIN;
		    }
		    if (otmp && otmp->oartifact == ART_PARADOX_PUZZLE) {
			if (objects[otmp->otyp].oc_material != MT_CONUNDRUM) objects[otmp->otyp].oc_material = MT_CONUNDRUM;
		    }
		    if (otmp && otmp->oartifact == ART_MENGHETA_MATIC) {
			if (objects[otmp->otyp].oc_material != MT_MENGETIUM) objects[otmp->otyp].oc_material = MT_MENGETIUM;
		    }
		    if (otmp && otmp->oartifact == ART_SPILBOMATE) {
			objects[otmp->otyp].oc_material = rn2(LASTMATERIAL + 1); /* allow every material, including 0 (mysterious) */
		    }
		    if (otmp && otmp->oartifact == ART_BRICK_CLOSEL) {
			if (objects[otmp->otyp].oc_material != MT_BRICK) objects[otmp->otyp].oc_material = MT_BRICK;
		    }
		    if (otmp && otmp->oartifact == ART_MOST_EROTIC_AIR_CURRENT_NO) {
			objects[otmp->otyp].oc_color = CLR_BRIGHT_MAGENTA;
		    }
		    if (otmp && otmp->oartifact == ART_GTWCTTWW) {
			objects[otmp->otyp].oc_color = CLR_YELLOW;
		    }
		    if (otmp && otmp->oartifact == ART_ELIF_S_BEAUTY) {
			objects[otmp->otyp].oc_color = CLR_WHITE;
		    }
		    if (otmp && otmp->oartifact == ART_SANDRA_S_CUTE_SPIKE) {
			objects[otmp->otyp].oc_color = CLR_ORANGE;
		    }
		    if (otmp && otmp->oartifact == ART_TINPLAGUE) {
			if (objects[otmp->otyp].oc_material != MT_SINNUM) objects[otmp->otyp].oc_material = MT_SINNUM;
		    }
		    if (otmp && otmp->oartifact == ART_BRASS_CLOSEL) {
			if (objects[otmp->otyp].oc_material != MT_ALLOY) objects[otmp->otyp].oc_material = MT_ALLOY;
		    }
		    if (otmp && otmp->oartifact == ART_XAW_MUNNATS_PFOUT) {
			if (objects[otmp->otyp].oc_material != MT_SINNUM) objects[otmp->otyp].oc_material = MT_SINNUM;
		    }
		    if (otmp && otmp->oartifact == ART_CLIRR) {
			if (objects[otmp->otyp].oc_material != MT_GLASS) objects[otmp->otyp].oc_material = MT_GLASS;
			wake_nearby();
			pline("*clirr!*");
		    }
		    if (otmp && otmp->oartifact == ART_RIMSKY_S_HAND_STAR) {
			if (objects[otmp->otyp].oc_material != MT_MITHRIL) objects[otmp->otyp].oc_material = MT_MITHRIL;
		    }
		    if (otmp && otmp->oartifact == ART_CLONE_DYKE_TREASURE) {
			if (objects[otmp->otyp].oc_material != MT_GOLD) objects[otmp->otyp].oc_material = MT_GOLD;
		    }
		    if (otmp && otmp->oartifact == ART_GUILDED_MISDIRECTION) {
			if (objects[otmp->otyp].oc_material != MT_GOLD) objects[otmp->otyp].oc_material = MT_GOLD;
		    }
		    if (otmp && otmp->oartifact == ART_INKSCOVER) {
			if (objects[otmp->otyp].oc_material != MT_INKA) objects[otmp->otyp].oc_material = MT_INKA;
		    }
		    if (otmp && otmp->oartifact == ART_HOLE_IN_THE_TREE) {
			if (objects[otmp->otyp].oc_material != MT_AMBER) objects[otmp->otyp].oc_material = MT_AMBER;
		    }
		    if (otmp && otmp->oartifact == ART_D_N_H__D_N_H_) {
			if (objects[otmp->otyp].oc_material != MT_PWN_BUBBLE) objects[otmp->otyp].oc_material = MT_PWN_BUBBLE;
		    }
		    if (otmp && otmp->oartifact == ART_FULLY_ADAMANT) {
			if (objects[otmp->otyp].oc_material != MT_ADAMANTIUM) objects[otmp->otyp].oc_material = MT_ADAMANTIUM;
		    }
		    if (otmp && otmp->oartifact == ART_DAGGER_SURROUNDED_BY_WIND) {
			if (objects[otmp->otyp].oc_material != MT_ETHER) objects[otmp->otyp].oc_material = MT_ETHER;
		    }
		    if (otmp && otmp->oartifact == ART_BOW_SURROUNDED_BY_WIND) {
			if (objects[otmp->otyp].oc_material != MT_ETHER) objects[otmp->otyp].oc_material = MT_ETHER;
		    }
		    if (otmp && otmp->oartifact == ART_REFRACTURA) {
			if (!FemtrapActiveRuth) pline("You feel that you'll have to fight lots of female shoes, and more powerful ones too.");
			FemaleTrapJohanetta |= FROMOUTSIDE;
		    }
		    if (otmp && otmp->oartifact == ART_FLIUMILL) {
			otmp->quan *= 2;
			otmp->owt = weight(otmp);
		    }
		    if (otmp && otmp->oartifact == ART_VENOREAL && Role_if(PM_POISON_MAGE)) {
			otmp->quan *= 3;
			otmp->quan += 25;
			otmp->owt = weight(otmp);
		    }
		    if (otmp && otmp->oartifact == ART_MUCHO_TALCUM) {
			otmp->age *= 3;
		    }
		    if (otmp && otmp->oartifact == ART_HALLOWEEN_FUEL) {
			otmp->age *= 2;
		    }
		    if (otmp && otmp->oartifact == ART_QUASIMAGICAL_SHINE) {
			otmp->age *= 3;
		    }
		    if (otmp && otmp->oartifact == ART_WHILEHOLD) {
			otmp->age *= 3;
		    }
		    if (otmp && otmp->oartifact == ART_SUCKSTRIKE) {
			otmp->age *= 5;
		    }
		    if (otmp && otmp->oartifact == ART_LASTDARK) {
			otmp->age *= 10;
		    }
		    if (otmp && otmp->oartifact == ART_ALL_WASTED) {
			otmp->quan /= 3;
			if (otmp->quan < 1) otmp->quan = 1;
			otmp->owt = weight(otmp);
		    }
		    if (mod) {
			/* Light up Candle of Eternal Flame and
			 * Holy Spear of Light on creation.
			 */
			if (!artiexist[m] && artifact_light(otmp) &&
			  otmp->oartifact != ART_SUNSWORD && otmp->oartifact != ART_SUNSPIKE && otmp->oartifact != ART_MORNINGSTAR_OF_DAWN && otmp->oartifact != ART_RADIANT_WARDEN && otmp->oartifact != ART_SUNSCREEN && otmp->oartifact != ART_SUNTINOPENER && otmp->oartifact != ART_SUNRUBBERHOSE)
			    begin_burn(otmp, FALSE);
			/*otmp->quan = 1;*/ /* guarantee only one of this artifact */ /* Amy edit: artifact ammo should not suck... */
/* Artifacts are immune to unpolypile --ALI */
			if (is_hazy(otmp)) {
			    (void) stop_timer(UNPOLY_OBJ, (void *) otmp);
			    otmp->oldtyp = STRANGE_OBJECT;
			}
		    }
		    /* the age field is used both for lightsaber power and the invoke timer... ugh --Amy
		     * but thankfully we can fix that BS, now we use otmp->invoketimer */
		    /* if (a->inv_prop || otmp->oartifact == ART_LIGHTSABER_PROTOTYPE || otmp->oartifact == ART_DEFINITE_LIGHTSABER) */
		    otmp->invoketimer = 0;
		    if ((mod == FALSE) || rn2(100)) artiexist[m] = mod;
		    break;
		} /* if artimatch */
	    } /* for artilist */
	return;
}

int
nartifact_exist()
{
    int a = 0;
    int n = SIZE(artiexist);

    while(n > 1)
	if(artiexist[--n]) a++;

    return a;
}
#endif /* OVLB */
#ifdef OVL0

boolean
spec_ability(otmp, abil)
struct obj *otmp;
unsigned long abil;
{
	const struct artifact *arti = get_artifact(otmp);

	return((boolean)(arti && (arti->spfx & abil)));
}

boolean
cspec_ability(otmp, abil)
struct obj *otmp;
unsigned long abil;
{
	const struct artifact *arti = get_artifact(otmp);

	return((boolean)(arti && (arti->cspfx & abil)));
}

/* determine if a given artifact is "evil" (used in pickup.c) --Amy */
boolean
arti_is_evil(obj)
struct obj *obj;
{
    return (obj->oartifact && spec_ability(obj, SPFX_EVIL));
}

/* determine if a given artifact is nonwishable --Amy */
boolean
arti_nonwishable(obj)
struct obj *obj;
{
    return (obj->oartifact && spec_ability(obj, SPFX_NOWISH));
}

/* used so that callers don't need to known about SPFX_ codes
 * Amy edit: gaaaaaaaaah idiotic vanilla programmers, why don't you differ between "confers luck when equipped" and
 * "confers luck when carried"??? that's, like, SO stupid, why even have those flags in the first place if you can't be
 * bothered to make them work? */
boolean
confers_luck(obj)
struct obj *obj;
{
	boolean invokenotworn = FALSE;
    /* might as well check for this too */
    if (obj->otyp == LUCKSTONE) return TRUE;

    if (obj->otyp == FEDORA && obj == uarmh) return TRUE;

    if (obj->oartifact && spec_ability(obj, SPFX_LUCK)) {

	if (obj->oclass == ARMOR_CLASS && !(obj->owornmask & W_ARMOR) ) invokenotworn = TRUE;
	if (obj->oclass == WEAPON_CLASS && !(obj->owornmask & W_WEP) ) invokenotworn = TRUE;
	if (obj->oclass == RING_CLASS && !(obj->owornmask & W_RING) ) invokenotworn = TRUE;
	if (obj->oclass == AMULET_CLASS && !(obj->owornmask & W_AMUL) ) invokenotworn = TRUE;
	if (obj->oclass == IMPLANT_CLASS && !(obj->owornmask & W_IMPLANT) ) invokenotworn = TRUE;
	if (obj->oclass == BALL_CLASS && !(obj->owornmask & W_WEP) ) invokenotworn = TRUE;
	if (obj->oclass == CHAIN_CLASS && !(obj->owornmask & W_WEP) ) invokenotworn = TRUE;
	if (obj->oclass == VENOM_CLASS && !(obj->owornmask & W_WEP) ) invokenotworn = TRUE;
	if (obj->oclass == GEM_CLASS && !(obj->owornmask & W_WEP) ) invokenotworn = TRUE;
	if (is_weptool(obj) && !(obj->owornmask & W_WEP) ) invokenotworn = TRUE;
	if (is_blindfold_slot(obj) && !(obj->owornmask & W_TOOL) ) invokenotworn = TRUE;

	if (obj->oclass != ARMOR_CLASS && obj->oclass != RING_CLASS && obj->oclass != AMULET_CLASS && obj->oclass != IMPLANT_CLASS && !(is_blindfold_slot(obj)) && !(obj->owornmask & W_WEP) ) invokenotworn = TRUE;

	if (!invokenotworn) return TRUE;
    }

    if (obj->oartifact && cspec_ability(obj, SPFX_LUCK)) return TRUE;

    return FALSE;
}

/* used to check whether a monster is getting reflection from an artifact */
boolean
arti_reflects(obj)
struct obj *obj;
{
    const struct artifact *arti = get_artifact(obj);

    if (arti) {      
	/* while being worn */
	if ((obj->owornmask & ~W_ART) && (arti->spfx & SPFX_REFLECT))
	    return TRUE;
	/* just being carried */
	if (arti->cspfx & SPFX_REFLECT) return TRUE;
    }
    return FALSE;
}

#endif /* OVL0 */
#ifdef OVLB

boolean
restrict_name(otmp, name)  /* returns 1 if name is restricted for otmp->otyp */
register struct obj *otmp;
register const char *name;
{
	register const struct artifact *a;
	register const char *aname;

	if (!*name) return FALSE;
	if (!strncmpi(name, "the ", 4)) name += 4;

		/* Since almost every artifact is SPFX_RESTR, it doesn't cost
		   us much to do the string comparison before the spfx check.
		   Bug fix:  don't name multiple elven daggers "Sting".
		 */
	for (a = artilist+1; a->otyp; a++) {
	    /*if (a->otyp != otmp->otyp) continue;*/ /* artifact naming bug --Amy */
	    aname = a->name;
	    if (!strncmpi(aname, "the ", 4)) aname += 4;
	    if (!strcmp(aname, name))
		return ((boolean)((a->spfx & (SPFX_NOGEN|SPFX_RESTR)) != 0 ||
			otmp->quan > 1L));
	}

	return FALSE;
}

STATIC_OVL boolean
attacks(adtyp, otmp)
register int adtyp;
register struct obj *otmp;
{
	register const struct artifact *weap;

	if ((weap = get_artifact(otmp)) != 0)
		return((boolean)(weap->attk.adtyp == adtyp));
	return FALSE;
}

boolean
defends(adtyp, otmp)
register int adtyp;
register struct obj *otmp;
{
	register const struct artifact *weap;

	if ((weap = get_artifact(otmp)) != 0)
		return((boolean)(weap->defn.adtyp == adtyp));
	return FALSE;
}

/* used for monsters */
boolean
protects(adtyp, otmp)
int adtyp;
struct obj *otmp;
{
	register const struct artifact *weap;

	if ((weap = get_artifact(otmp)) != 0)
		return (boolean)(weap->cary.adtyp == adtyp);
	return FALSE;
}

/*
 * a potential artifact has just been worn/wielded/picked-up or
 * unworn/unwielded/dropped.  Pickup/drop only set/reset the W_ART mask.
 */
void
set_artifact_intrinsic(otmp,on,wp_mask)
register struct obj *otmp;
boolean on;
long wp_mask;
{
	long *mask = 0;
	register const struct artifact *oart = get_artifact(otmp);
	uchar dtyp;
	long spfx;

	if (!oart) return;

	/* effects from the defn field */
	dtyp = (wp_mask != W_ART) ? oart->defn.adtyp : oart->cary.adtyp;

	if (dtyp == AD_FIRE)
	    mask = &EFire_resistance;
	else if (dtyp == AD_COLD)
	    mask = &ECold_resistance;
	else if (dtyp == AD_ACID)
	    mask = &EAcid_resistance;
	else if (dtyp == AD_ELEC)
	    mask = &EShock_resistance;
	else if (dtyp == AD_MAGM)
	    mask = &EAntimagic;
	else if (dtyp == AD_DISN)
	    mask = &EDisint_resistance;
	else if (dtyp == AD_DRST)
	    mask = &EPoison_resistance;
	else if (dtyp == AD_STUN)
	    mask = &EStun_resist;
	else if (dtyp == AD_DRLI) 
	    mask = &EDrain_resistance;

	if (mask && wp_mask == W_ART && !on) {
	    /* find out if some other artifact also confers this intrinsic */
	    /* if so, leave the mask alone */
	    register struct obj* obj;
	    for(obj = invent; obj; obj = obj->nobj)
		if(obj != otmp && obj->oartifact) {
		    register const struct artifact *art = get_artifact(obj);
		    if(art->cary.adtyp == dtyp) {
			mask = (long *) 0;
			break;
		    }
		}
	}
	if(mask) {
	    if (on) *mask |= wp_mask;
	    else *mask &= ~wp_mask;
	}

	/* intrinsics from the spfx field; there could be more than one */
	spfx = (wp_mask != W_ART) ? oart->spfx : oart->cspfx;
	if(spfx && wp_mask == W_ART && !on) {
	    /* don't change any spfx also conferred by other artifacts */
	    register struct obj* obj;
	    for(obj = invent; obj; obj = obj->nobj)
		if(obj != otmp && obj->oartifact) {
		    register const struct artifact *art = get_artifact(obj);
		    spfx &= ~art->cspfx;
		}
	}

	if (spfx & SPFX_SEARCH) {
	    if(on) ESearching |= wp_mask;
	    else ESearching &= ~wp_mask;
	}
	if (spfx & SPFX_SEEK) {
	    if(on) ESearching |= wp_mask;
	    else ESearching &= ~wp_mask;
	}
	if (spfx & SPFX_HALRES) {
	    /* make_hallucinated must (re)set the mask itself to get
	     * the display right */
	    /* restoring needed because this is the only artifact intrinsic
	     * that can print a message--need to guard against being printed
	     * when restoring a game
	     */
	    (void) make_hallucinated((long)!on, restoring ? FALSE : TRUE, wp_mask);
	}
	if (spfx & SPFX_ESP) {
	    if(on) ETelepat |= wp_mask;
	    else ETelepat &= ~wp_mask;
	    see_monsters();
	}
	if (spfx & SPFX_STLTH) {
	    if (on) EStealth |= wp_mask;
	    else EStealth &= ~wp_mask;
	}
	if (spfx & SPFX_REGEN) {
	    if (on) ERegeneration |= wp_mask;
	    else ERegeneration &= ~wp_mask;
	}
	if (spfx & SPFX_TCTRL) {
	    if (on) ETeleport_control |= wp_mask;
	    else ETeleport_control &= ~wp_mask;
	}
	/* weapon warning is specially handled in mon.c */
	if (spfx & SPFX_WARN) {
	    if (spec_m2(otmp)) {
	    	if (on) {
			EWarn_of_mon |= wp_mask;
			flags.warntype |= spec_m2(otmp);
	    	} else {
			EWarn_of_mon &= ~wp_mask;
	    		flags.warntype &= ~spec_m2(otmp);
		}
		see_monsters();
	    } else {
		if (on) EWarning |= wp_mask;
	    	else EWarning &= ~wp_mask;
	    }
	}
	if (spfx & SPFX_EREGEN) {
	    if (on) EEnergy_regeneration |= wp_mask;
	    else EEnergy_regeneration &= ~wp_mask;
	}
	if (spfx & SPFX_HSPDAM) {
	    if (on) EHalf_spell_damage |= wp_mask;
	    else EHalf_spell_damage &= ~wp_mask;
	}
	if (spfx & SPFX_HPHDAM) {
	    if (on) EHalf_physical_damage |= wp_mask;
	    else EHalf_physical_damage &= ~wp_mask;
	}
	if (spfx & SPFX_PROTEC) {
	    if (on) {
		/*u.ublessed += 2;
		HProtection |= FROMOUTSIDE;*/
		u.artifactprotection = 1;
	    } else {
	    	/*u.ublessed -= 2;
		if (u.ublessed <= 0) HProtection &= ~FROMOUTSIDE;*/
		u.artifactprotection = 0;
	    }
	}
	if (spfx & SPFX_XRAY) {
	    if (on) EAstral_vision |= wp_mask;
	    else EAstral_vision &= ~wp_mask;
	    /* xray_range is now modified in allmain.c --Amy */
	}
	/* KMH -- Reflection when wielded */
	if ((spfx & SPFX_REFLECT)) { /* fix by Chris_ANG (ported to SLEX by Amy) - why the heck was this on being wielded only??? */
	    if (on) EReflecting |= wp_mask;
	    else EReflecting &= ~wp_mask;
	}

	if(wp_mask == W_ART && !on && oart->inv_prop) {
	    /* might have to turn off invoked power too */
	    if (oart->inv_prop <= LAST_PROP &&
		(u.uprops[oart->inv_prop].extrinsic & W_ARTI))
		(void) arti_invoke(otmp);
	}
}

/*
 * creature (usually player) tries to touch (pick up or wield) an artifact obj.
 * Returns 0 if the object refuses to be touched.
 * This routine does not change any object chains.
 * Ignores such things as gauntlets, assuming the artifact is not
 * fooled by such trappings.
 */
int
touch_artifact(obj,mon)
    struct obj *obj;
    struct monst *mon;
{
    register const struct artifact *oart = get_artifact(obj);
    boolean badclass, badalign, self_willed, yours;

    if(!oart) return 1;

    /* [ALI] Thiefbane has a special affinity with shopkeepers */
    if (mon->isshk && obj->oartifact == ART_THIEFBANE) return 1;

    yours = (mon == &youmonst);
    /* all quest artifacts are self-willed; it this ever changes, `badclass'
       will have to be extended to explicitly include quest artifacts */
    self_willed = ((oart->spfx & SPFX_INTEL) != 0);
    if (yours) {
	badclass = self_willed &&
		   ((oart->role != NON_PM && !Role_if(oart->role)) ||
		    (oart->race != NON_PM && !Race_if(oart->race)));
	badalign = (oart->spfx & SPFX_RESTR) && oart->alignment != A_NONE &&
		   (oart->alignment != u.ualign.type || u.ualign.record < 0);
    } else if (!is_covetous(mon->data) && !is_mplayer(mon->data)) {
	badclass = self_willed &&
		   oart->role != NON_PM && oart != &artilist[ART_EXCALIBUR];
	badalign = (oart->spfx & SPFX_RESTR) && oart->alignment != A_NONE &&
		   (oart->alignment != sgn(mon->data->maligntyp));
    } else {    /* an M3_WANTSxxx monster or a fake player */
	/* special monsters trying to take the Amulet, invocation tools or
	   quest item can touch anything except for `spec_applies' artifacts */
	badclass = badalign = FALSE;
    }
    /* weapons which attack specific categories of monsters are
       bad for them even if their alignments happen to match */
    if (!badalign && (oart->spfx & SPFX_DBONUS) != 0) {
	struct artifact tmp;

	tmp = *oart;
	tmp.spfx &= SPFX_DBONUS;
	badalign = !!spec_applies(&tmp, mon);
    }

    if (((((badclass || badalign) && self_willed) || (badalign && (!yours || !rn2(4)))) && !RngeBlastShielding) || (ArtiblastEffect || u.uprops[ARTIBLAST_EFFECT].extrinsic || autismweaponcheck(ART_ULTRA_ANNOYANCE) || (uarmh && uarmh->oartifact == ART_ARABELLA_S_BEAUTY_BIRD) || have_blaststone()) ) {
	int dmg;
	char buf[BUFSZ];

	/* Amy change: allowing monsters to just use artifacts anyway, because it's a silly restriction anyway */
	/* In Soviet Russia, none of the Kreml's troops may use weapons that have been forged by the enemy, because doing so
	 * counts as defecting - after all, who knows whose side they're really on if they're not using Russian weapons? */
	if (!yours) {
		if (issoviet) return 0;
		else return 1;
	}
	You("are blasted by %s power!", s_suffix(the(xname(obj))));
	u.cnd_artiblastcount++;
	dmg = d((Race_if(PM_KUTAR) ? 8 : StrongAntimagic ? 3 : Antimagic ? 6 : 8), (self_willed ? 10 : 6));
	if (!issoviet && (u.ulevel < 10)) { /* picking up unknown artifacts should not be a crapshoot for low-level chars. --Amy */
		dmg *= u.ulevel;
		dmg /= 10;
		if (dmg < 1) dmg = 1;
	}

	/* having the artiblast nastytrap means that blast shielding doesn't prevent artifact blasts, but since we don't
	 * want the property to be completely useless in that case, it reduces the blast damage instead --Amy */

	if ((ArtiblastEffect || u.uprops[ARTIBLAST_EFFECT].extrinsic || autismweaponcheck(ART_ULTRA_ANNOYANCE) || (uarmh && uarmh->oartifact == ART_ARABELLA_S_BEAUTY_BIRD) || have_blaststone()) && RngeBlastShielding) {
		dmg /= 2;
		if (dmg < 1) dmg = 1;
	}

	/* the blasts are just too goddamn annoying, and all they really do is blow your symbiote to smithereens... so, I
	 * decided that they deal much less damage, unless you have the nastytrap effect or soviet mode. --Amy */
	if (!(ArtiblastEffect || u.uprops[ARTIBLAST_EFFECT].extrinsic || autismweaponcheck(ART_ULTRA_ANNOYANCE) || (uarmh && uarmh->oartifact == ART_ARABELLA_S_BEAUTY_BIRD) || have_blaststone()) && !issoviet) {
		dmg /= (self_willed ? 4 : 6);
		if (dmg < 1) dmg = 1;
	}

	/* Yes, I know, this probably means you cannot instantly die by having an artifact spawn on your location while
	 * having autopickup on, unless you're a DQ Slime or something, but still... */

	/* In Soviet Russia, artifacts are not meant to be used by little children. Parents who want to get rid of their kids place Excaliburs and Stormbringers in their house on purpose, hoping that their offspring will make the mistake of touching  it and get killed instantly. --Amy */
	if (issoviet) pline("Bum, vy tol'ko chto vzorvali dlya massivnogo povrezhdeniya. Kha-kha-kha, tip bloka l'da smeyetsya nad vami.");

	/*if (wizard) pline("damage calc");*/
	sprintf(buf, "touching an artifact (%s)", oart->name);
	/*if (wizard) pline("sprintf");*/
	losehp(dmg, buf, KILLED_BY);
	/*if (wizard) pline("losehp done");*/
	exercise(A_WIS, FALSE);
    }

    /* can pick it up unless you're totally non-synch'd with the artifact
     * Amy edit: spawning artifacts that you just cannot pick up is as stupid as role-specific gear in Diablo 2...
     * so now, you have a 1 in 4 chance of picking up the item anyway; constant blasts still make the item dangerous */
    if (badclass && badalign && self_willed && (rn2(4) || issoviet) ) {
	if (yours) {
		pline("%s your grasp!", Tobjnam(obj, "evade"));
		if (issoviet) pline("Muakhakha-kha-kha, ty ne budesh' ispol'zovat' etu shtuku. Zamedleniye.");
	}
	return 0;
    }
    /* This is a kludge, but I'm not sure where else to put it */
    if (oart == &artilist[ART_IRON_BALL_OF_LIBERATION]) {
	if (Role_if(PM_CONVICT) && (!obj->oerodeproof)) {
	    obj->oerodeproof = TRUE;
	    obj->owt = 900; /* Magically lightened, but still heavy */
	}

	if (Punished && (obj != uball)) {
	    unpunish(); /* Remove a mundane heavy iron ball */
	}
    }

    return 1;
}

#endif /* OVLB */
#ifdef OVL1

/* decide whether an artifact's special attacks apply against mtmp
 * Amy edit: MAKE SURE you keep the other function below in line, too! This first one is just for touching artifacts,
 * and "wayne intressierts" if a player polyd into a vortex doesn't get blasted when trying to pick up that one artifact
 * which has damage bonuses against both elementals and vortices. The important part is that the artifact in question
 * actually deals bonus damage to both of those monster types when used in combat, which is now governed by the other
 * function while this one will be for stuff that doesn't require the artifact ID.
 * Still, why the heck did they make it so that the "artifact" structure doesn't store the artifact ID is beyond me. */
STATIC_OVL int
spec_applies(weap, mtmp)
register const struct artifact *weap;
struct monst *mtmp;
{
	int retval = TRUE;
	struct permonst *ptr;
	boolean yours;

	if(!(weap->spfx & (SPFX_DBONUS | SPFX_ATTK)))
	    return(weap->attk.adtyp == AD_PHYS);

	yours = (mtmp == &youmonst);
	ptr = mtmp->data;

	/* [ALI] Modified to support multiple DBONUS and ATTK flags set.
	 * Not all combinations are possible because many DBONUS flags
	 * use mtype and would conflict. Where combinations are possible,
	 * both checks must pass in order for the special attack to
	 * apply against mtmp.
	 */
	if (weap->spfx & SPFX_DMONS) {
	    retval &= (ptr == &mons[(int)weap->mtype]);
	} else if (weap->spfx & SPFX_DCLAS) {
	    retval &= (weap->mtype == (unsigned long)ptr->mlet);
	} else if (weap->spfx & SPFX_DFLAG1) {
	    retval &= ((ptr->mflags1 & weap->mtype) != 0L);
	} else if (weap->spfx & SPFX_DFLAG2) {
	    retval &= ((ptr->mflags2 & weap->mtype) || (yours &&
			   ((!Upolyd && (urace.selfmask & weap->mtype)) ||
			    ((weap->mtype & M2_WERE) && u.ulycn >= LOW_PM))));
	}
	if (weap->spfx & SPFX_DALIGN) {
	    retval &= yours ? (u.ualign.type != weap->alignment) :
			   (ptr->maligntyp == A_NONE ||
				sgn(ptr->maligntyp) != weap->alignment);
	}
	if (weap->spfx & SPFX_ATTK) {
	    struct obj *defending_weapon = (yours ? uwep : MON_WEP(mtmp));

	    if (defending_weapon && defending_weapon->oartifact &&
		    defends((int)weap->attk.adtyp, defending_weapon))
		return FALSE;
	    switch(weap->attk.adtyp) {
		case AD_FIRE:
			if (yours ? Fire_resistance : (resists_fire(mtmp) && !player_will_pierce_resistance()) )
			    retval = FALSE;
			break;
		case AD_ACID:
			if (yours ? Acid_resistance : (resists_acid(mtmp) && !player_will_pierce_resistance()) )
			    retval = FALSE;
			break;
		case AD_COLD:
			if (yours ? Cold_resistance : (resists_cold(mtmp) && !player_will_pierce_resistance()) )
			    retval = FALSE;
			break;
		case AD_ELEC:
			if (yours ? Shock_resistance : (resists_elec(mtmp) && !player_will_pierce_resistance()) )
			    retval = FALSE;
			break;
		case AD_MAGM:
			if (yours ? Antimagic : resists_magm(mtmp))
			    retval = FALSE;
			break;
		case AD_STUN:
			if (yours ? Antimagic : (rn2(100) < ptr->mr))
			    retval = FALSE;
			break;
		case AD_DRST:
			if (yours ? Poison_resistance : (resists_poison(mtmp) && !player_will_pierce_resistance()) )
			    retval = FALSE;
			break;
		case AD_DRLI:
			if (yours ? Drain_resistance : resists_drli(mtmp))
			    retval = FALSE;
			break;
		case AD_STON:
			if (yours ? Stone_resistance : resists_ston(mtmp))
			    retval = FALSE;
			break;
		case AD_PHYS:
			break;
		default:	impossible("Weird weapon special attack.");
	    }
	}
	return retval;
}

/* same function but WE WANT TO BE ABLE TO GET THE BLOODY INDEX NUMBER OF THE BLOODY ARTIFACT GAAAAAH --Amy */
STATIC_OVL int
spec_applies_number(weap, mtmp, otmp)
register const struct artifact *weap;
struct monst *mtmp;
struct obj *otmp;
{
	int retval = TRUE;
	struct permonst *ptr;
	boolean yours;

	if(!(weap->spfx & (SPFX_DBONUS | SPFX_ATTK)))
	    return(weap->attk.adtyp == AD_PHYS);

	yours = (mtmp == &youmonst);
	ptr = mtmp->data;

	/* [ALI] Modified to support multiple DBONUS and ATTK flags set.
	 * Not all combinations are possible because many DBONUS flags
	 * use mtype and would conflict. Where combinations are possible,
	 * both checks must pass in order for the special attack to
	 * apply against mtmp.
	 */
	if (weap->spfx & SPFX_DMONS) {
	    retval &= (ptr == &mons[(int)weap->mtype]);
	} else if (weap->spfx & SPFX_DCLAS) {
	    retval &= (weap->mtype == (unsigned long)ptr->mlet);

		/* ultra stupid that we can't just define several in artilist.h... this means that all the "banes" are "narrow weapons" (according to a certain very smart
		 * individual who comes up with weird-ass terms and then expects everyone to magically know what they mean), i.e. weapons that work only against a very
		 * narrow subset of monsters while it deals just the base item's damage versus everything else. if we can have weapons whose bonuses work against more than
		 * one single letter of monsters at least, maybe they'll be a biiiiiiit better, so this extra code is needed --Amy */

		if (otmp && otmp->oartifact == ART_JONADAB_S_BRAINSTORMING) {
			if (S_DEMON == (unsigned long)ptr->mlet) retval = TRUE;
		}
		if (otmp && otmp->oartifact == ART_OGRE_AND_GIANTSLAYER) {
			if (S_GIANT == (unsigned long)ptr->mlet) retval = TRUE;
		}
		if (otmp && otmp->oartifact == ART_LOOKS_LIKE_A_DILDO) {
			if (S_KOP == (unsigned long)ptr->mlet) retval = TRUE;
		}
		if (otmp && otmp->oartifact == ART_SHUGO) {
			if (S_UNICORN == (unsigned long)ptr->mlet) retval = TRUE;
		}
		if (otmp && otmp->oartifact == ART_STAFF_OF_MOON) {
			if (S_VORTEX == (unsigned long)ptr->mlet) retval = TRUE;
		}
		if (otmp && otmp->oartifact == ART_POLE_OF_MOON) {
			if (S_VORTEX == (unsigned long)ptr->mlet) retval = TRUE;
		}
		if (otmp && otmp->oartifact == ART_STAFF_OF_STAR) {
			if (S_VORTEX == (unsigned long)ptr->mlet) retval = TRUE;
		}
	} else if (weap->spfx & SPFX_DFLAG1) {
	    retval &= ((ptr->mflags1 & weap->mtype) != 0L);
	} else if (weap->spfx & SPFX_DFLAG2) {
	    retval &= ((ptr->mflags2 & weap->mtype) || (yours &&
			   ((!Upolyd && (urace.selfmask & weap->mtype)) ||
			    ((weap->mtype & M2_WERE) && u.ulycn >= LOW_PM))));
	}
	if (weap->spfx & SPFX_DALIGN) {
	    retval &= yours ? (u.ualign.type != weap->alignment) :
			   (ptr->maligntyp == A_NONE ||
				sgn(ptr->maligntyp) != weap->alignment);
	}
	if (weap->spfx & SPFX_ATTK) {
	    struct obj *defending_weapon = (yours ? uwep : MON_WEP(mtmp));

	    if (defending_weapon && defending_weapon->oartifact &&
		    defends((int)weap->attk.adtyp, defending_weapon))
		return FALSE;
	    switch(weap->attk.adtyp) {
		case AD_FIRE:
			if (yours ? Fire_resistance : (resists_fire(mtmp) && !player_will_pierce_resistance()) )
			    retval = FALSE;
			if (otmp && otmp->oartifact == ART_DICHOTOMY) { /* special artifact that also deals cold dmg --Amy */
				if (yours ? !Cold_resistance : !(resists_cold(mtmp)) ) retval = TRUE;
			}
			break;
		case AD_ACID:
			if (yours ? Acid_resistance : (resists_acid(mtmp) && !player_will_pierce_resistance()) )
			    retval = FALSE;
			break;
		case AD_COLD:
			if (yours ? Cold_resistance : (resists_cold(mtmp) && !player_will_pierce_resistance()) )
			    retval = FALSE;
			break;
		case AD_ELEC:
			if (yours ? Shock_resistance : (resists_elec(mtmp) && !player_will_pierce_resistance()) )
			    retval = FALSE;
			break;
		case AD_MAGM:
			if (yours ? Antimagic : resists_magm(mtmp))
			    retval = FALSE;
			break;
		case AD_STUN:
			if (yours ? Antimagic : (rn2(100) < ptr->mr))
			    retval = FALSE;
			break;
		case AD_DRST:
			if (yours ? Poison_resistance : (resists_poison(mtmp) && !player_will_pierce_resistance()) )
			    retval = FALSE;
			break;
		case AD_DRLI:
			if (yours ? Drain_resistance : resists_drli(mtmp))
			    retval = FALSE;
			break;
		case AD_STON:
			if (yours ? Stone_resistance : resists_ston(mtmp))
			    retval = FALSE;
			break;
		case AD_PHYS:
			break;
		default:	impossible("Weird weapon special attack.");
	    }
	}
	return retval;
}

/* return the M2 flags of monster that an artifact's special attacks apply against */
long
spec_m2(otmp)
struct obj *otmp;
{
	register const struct artifact *artifact = get_artifact(otmp);
	if (artifact)
		return artifact->mtype;
	return 0L;
}

/* special attack bonus */
int
spec_abon(otmp, mon)
struct obj *otmp;
struct monst *mon;
{
	register const struct artifact *weap = get_artifact(otmp);

	/* no need for an extra check for `NO_ATTK' because this will
	   always return 0 for any artifact which has that attribute */

	/* to-hit h@ck by Amy because of the brain-dead programming where PHYS(1,0) gives double damage but PHYS(0,0)
	 * does not; how the hell am I supposed to make an artifact that only gives double damage but no to-hit??? */

	if (otmp && otmp->oartifact) {
		switch (otmp->oartifact) {

			case ART_BIDETHANDER:
			case ART_MEAT_SCRAPER:
			case ART_DAMNBLAST:
			case ART_RITUAL_RINGED_SPEAR:
			case ART_SUPAHIT:
			case ART_BANGSPRANG:
			case ART_BLACK_MAW:
			case ART_MI_BOMBO:
			case ART_DEATH_MAW:
			case ART_SCALPEL_OF_LIFE_AND_DEATH:
			case ART_NADJA_S_BROKEN_NAIL:
			case ART_FAMOUS_LANCE:
			case ART_EMERALD_SWORD:
			case ART_NAMED_AFTER_ITSELF:
			case ART_PULVERIZE_EM:
			case ART_POST_OFFICE_COURSE:
			case ART_ROOMMATE_S_SPECIAL_IDEA:
			case ART_MR__AHLBLOW_S_SIGNAGE:
			case ART_CARAMBOLAGE:
			case ART_HOMICIDE___:
			case ART_DO_YOU_EVEN_LIFT:
			case ART_MARINE_THREAT_NEUTERED:
			case ART_WILD_HEAVY_SWINGS:
			case ART_MILL_SHOVEL:
			case ART_SWORD_OF_SPITE:
			case ART_CRUELTY_OF_EVISCERATION:
			case ART_COMPLETELY_OFF:
				return 0; /* no to-hit bonus */

			case ART_ANTILUCKBLADE:
				if (Luck < 0) return abs((int)Luck);
				break;

			case ART_ORRATH_S_EVENTIDE:
				if (twilighttime()) return 20;
				break;

			default: break;
		}
	}

	if (weap && weap->attk.damn && spec_applies_number(weap, mon, otmp)) {
	    return (int)weap->attk.damn;
	}
	return 0;
}

/* special damage bonus */
int
spec_dbon(otmp, mon, tmp)
struct obj *otmp;
struct monst *mon;
int tmp;
{
	register const struct artifact *weap = get_artifact(otmp);

	/* damage h@ck by Amy because of the brain-dead programming where PHYS(1,0) gives double damage in addition to
	 * +1 to-hit; how the hell am I supposed to make an artifact that only gives to-hit but no damage bonus???
	 * keyword for grepping: 'dmg h@ck' */
	if (otmp && otmp->oartifact) {
		switch (otmp->oartifact) {

			case ART_M__M__M_:
			case ART_MUHISH:
			case ART_FLIUMILL:
			case ART_BLOODLETTER:
			case ART_ZUSE_S_COMP:
			case ART_SKIN_DEGREE:
			case ART_WATERTROOPER:
			case ART_MISS_LAUNCHER:
			case ART_TSCHUEUU:
			case ART_BROWNING:
			case ART_WIUNEW:
			case ART_LONGBOW_OF_DIANA:
			case ART_HEFFER_S_BOW:
			case ART_GUNBOW:
			case ART_PRECISION_STRIKE:
			case ART_HOMING_BEAM:
			case ART_TONA_S_GAMES:
			case ART_VIHAT_BAGUETTEN_BUS_STOP:
			case ART_DIG__OF_COURSE:
			case ART_SIDE_GATE:
			case ART_THEO_S_BOX:
			case ART_CRABBOMAT:
			case ART_ANNOYPRICK:
			case ART_MADBALL:
			case ART_MAUSER_C___CUSTOM:
			case ART_STRUCK_ON:
			case ART_HITTEM_:
			case ART_WARRIOR_WOMAN:
			case ART_WINNETOU_S_FRIEND:
				return 0; /* no damage bonus */

			case ART_ANTILUCKBLADE: /* h@ck for luck-dependant damage bonus --Amy */
				if (Luck < 0) {
					int boosteramount = abs((int)Luck);
					return rnd(boosteramount);
				}
				break;

			case ART_HELENE_S_EMBERTOUCH_GLOVES:
				if (u.ualign.type == A_CHAOTIC) return ( rnd((int)weap->attk.damd * 2) );

				break;

			case ART_ORRATH_S_EVENTIDE:
				if (twilighttime()) return 15;
				break;

			case ART_POINT_DEXTER: /* h@ck for dexterity-dependant damage bonus --Amy */
				if (ACURR(A_DEX) < 1) return 1;
				else if (ACURR(A_DEX) > 25) return rnd(25);
				else return rnd(ACURR(A_DEX));

			default: break;
		}
	}

	if (!weap || (weap->attk.adtyp == AD_PHYS && /* check for `NO_ATTK' */
			weap->attk.damn == 0 && weap->attk.damd == 0)) {
	    spec_dbon_applies = FALSE;
	} else {
	    spec_dbon_applies = spec_applies_number(weap, mon, otmp);
	}

	/* Amy edit: the fact that they always did max damage was fucked up, IMHO. */

	if (spec_dbon_applies) {

	    if (otmp && otmp->oartifact == ART_MI_BOMBO) {
			return rnd(max(tmp + 10, 1)); /* double damage and +10 */
	    }
	    if (otmp && otmp->oartifact == ART_PULVERIZE_EM) {
			return rnd(max(tmp * 2, 1)); /* triple damage!! */
	    }
	    if (otmp && otmp->oartifact == ART_BETTER_HALF_MOON && (flags.moonphase == 2 || flags.moonphase == 6) ) {
			return rnd(max(tmp * 2, 1)); /* triple damage!! */
	    }
	    if (otmp && otmp->oartifact == ART_LERYN_S_HAMMER) {
			return rnd(max(tmp,1)) + rnd((int)weap->attk.damd); /* doubles the damage first, then adds the random damage bonus from artilist.h */
	    }
	    if (otmp && otmp->oartifact == ART_SOVIET_WINTER && issoviet) {
			return rnd(max(tmp * 2, 1)); /* triple damage!! */
	    }
	    if (otmp && otmp->oartifact == ART_CRUELTY_OF_EVISCERATION) {
			return rnd(max(tmp * 2, 1)); /* triple damage!! */
	    }
	    if (otmp && otmp->oartifact == ART_BLOOD_MOON_ANCHOR && (flags.moonphase == FULL_MOON)) {
			return rnd(max(tmp * 2, 1)); /* triple damage!! */
	    }
	    if (otmp && otmp->oartifact == ART_MOTORCYCLE_DRIVE && u.usteed) {
			return rnd(max(tmp * 2, 1)); /* triple damage!! */
	    }
	    if (otmp && otmp->oartifact == ART_SWORD_OF_SPITE && ((uwep && (otmp == uwep)) || (u.twoweap && uswapwep && (otmp == uswapwep)) ) && ( (!Upolyd && (u.uhp < (u.uhpmax / 2))) || (Upolyd && (u.mh < (u.mhmax / 2))) ) ) {
			return rnd(max(tmp * 2, 1)); /* triple damage!! */
	    }

		/* used to be that launchers wouldn't get double damage... but then how the hell am I supposed to make a
		 * launcher artifact that deals double damage??? fucked-ass programmers who didn't simply make a SPFX_DBLDAMAGE
		 * flag so that we can easily add double damage if we want it to be on an artifact... --Amy */
	    return weap->attk.damd ? rnd((int)weap->attk.damd) : rnd(max(tmp,1)); /* double damage was too strong --Amy */

	}

	return 0;
}

/* add identified artifact to discoveries list */
void
discover_artifact(m)
int m;
{
    int i;

    /* look for this artifact in the discoveries list;
       if we hit an empty slot then it's not present, so add it */
    for (i = 0; i < NROFARTIFACTS; i++)
	if (artidisco[i] == 0 || artidisco[i] == m) {
	    artidisco[i] = m;
	    return;
	}
    /* there is one slot per artifact, so we should never reach the
       end without either finding the artifact or an empty slot... */
    impossible("couldn't discover artifact (%d)", (int)m);
}

/* used to decide whether an artifact has been fully identified */
boolean
undiscovered_artifact(m)
int m;
{
    int i;

    /* look for this artifact in the discoveries list;
       if we hit an empty slot then it's undiscovered */
    for (i = 0; i < NROFARTIFACTS; i++)
	if (artidisco[i] == m)
	    return FALSE;
	else if (artidisco[i] == 0)
	    break;
    return TRUE;
}

/* display a list of discovered artifacts; return their count */
int
disp_artifact_discoveries(tmpwin)
winid tmpwin;		/* supplied by dodiscover() */
{
    int i, m, otyp;
    char buf[BUFSZ];
    anything any;

    any.a_void = 0;
    for (i = 0; i < NROFARTIFACTS; i++) {
	if (artidisco[i] == 0) break;	/* empty slot implies end of list */
	if (i == 0)
	    add_menu(tmpwin, NO_GLYPH, &any, 0, 0, iflags.menu_headings,
	      "Artifacts", MENU_UNSELECTED);
	m = artidisco[i];
	otyp = artilist[m].otyp;
	sprintf(buf, "  %s [%s %s]", artiname(m),
		align_str(artilist[m].alignment), simple_typename(otyp));
	add_menu(tmpwin, objnum_to_glyph(otyp), &any, 0, 0, ATR_NONE,
	  buf, MENU_UNSELECTED);
    }
    return i;
}

void
dump_artifact_discoveries()
{
    int i, m, otyp;
    char buf[BUFSZ];

    for (i = 0; i < NROFARTIFACTS; i++) {
	if (artidisco[i] == 0) break;	/* empty slot implies end of list */
	if (i == 0)
		    dump("", "  Artifacts");
	m = artidisco[i];
	otyp = artilist[m].otyp;
	sprintf(buf, "  %s [%s %s]", artiname(m),
		align_str(artilist[m].alignment), simple_typename(otyp));
		dump("  ", buf);
    }
}

#endif /* OVL1 */

#ifdef OVLB


	/*
	 * Magicbane's intrinsic magic is incompatible with normal
	 * enchantment magic.  Thus, its effects have a negative
	 * dependence on spe.  Against low mr victims, it typically
	 * does "double athame" damage, 2d4.  Occasionally, it will
	 * cast unbalancing magic which effectively averages out to
	 * 4d4 damage (3d4 against high mr victims), for spe = 0.
	 *
	 * Prior to 3.4.1, the cancel (aka purge) effect always
	 * included the scare effect too; now it's one or the other.
	 * Likewise, the stun effect won't be combined with either
	 * of those two; it will be chosen separately or possibly
	 * used as a fallback when scare or cancel fails.
	 *
	 * [Historical note: a change to artifact_hit() for 3.4.0
	 * unintentionally made all of Magicbane's special effects
	 * be blocked if the defender successfully saved against a
	 * stun attack.  As of 3.4.1, those effects can occur but
	 * will be slightly less likely than they were in 3.3.x.]
	 */
#define MB_MAX_DIEROLL		8	/* rolls above this aren't magical */
static const char * const mb_verb[2][4] = {
	{ "probe", "stun", "scare", "cancel" },
	{ "prod", "amaze", "tickle", "purge" },
};
#define MB_INDEX_PROBE		0
#define MB_INDEX_STUN		1
#define MB_INDEX_SCARE		2
#define MB_INDEX_CANCEL		3

/* called when someone is being hit by Magicbane */
STATIC_OVL boolean
Mb_hit(magr, mdef, mb, dmgptr, dieroll, vis, hittee, specialtype)
struct monst *magr, *mdef;	/* attacker and defender */
struct obj *mb;			/* Magicbane */
int *dmgptr;			/* extra damage target will suffer */
int dieroll;			/* d20 that has already scored a hit */
boolean vis;			/* whether the action can be seen */
char *hittee;			/* target's name: "you" or mon_nam(mdef) */
int specialtype;			/* by Amy: additional effects for specific artifacts */

/* special types:
   0 = nothing
   1 = the stun has 1 in 3 chance to also confuse the opponent
*/

{
    struct permonst *old_uasmon;
    const char *verb;
    boolean youattack = (magr == &youmonst),
	    youdefend = (mdef == &youmonst),
	    resisted = FALSE, do_stun, do_confuse, result;
    int attack_indx, scare_dieroll = MB_MAX_DIEROLL / 2;

    result = FALSE;		/* no message given yet */
    /* the most severe effects are less likely at higher enchantment */
    if (mb->spe >= 3)
	scare_dieroll /= (1 << (mb->spe / 3));
    /* if target successfully resisted the artifact damage bonus,
       reduce overall likelihood of the assorted special effects */
    if (!spec_dbon_applies) dieroll += 1;

    /* might stun even when attempting a more severe effect, but
       in that case it will only happen if the other effect fails;
       extra damage will apply regardless; 3.4.1: sometimes might
       just probe even when it hasn't been enchanted */
    do_stun = (max(mb->spe,0) < rn2(spec_dbon_applies ? 11 : 7));

    /* the special effects also boost physical damage; increments are
       generally cumulative, but since the stun effect is based on a
       different criterium its damage might not be included; the base
       damage is either 1d4 (athame) or 2d4 (athame+spec_dbon) depending
       on target's resistance check against AD_STUN (handled by caller)
       [note that a successful save against AD_STUN doesn't actually
       prevent the target from ending up stunned] */
    attack_indx = MB_INDEX_PROBE;
    *dmgptr += rnd(4);			/* (2..3)d4 */
    if (do_stun) {
	attack_indx = MB_INDEX_STUN;
	*dmgptr += rnd(4);		/* (3..4)d4 */
    }
    if (dieroll <= scare_dieroll) {
	attack_indx = MB_INDEX_SCARE;
	*dmgptr += rnd(4);		/* (3..5)d4 */
    }
    if (dieroll <= (scare_dieroll / 2)) {
	attack_indx = MB_INDEX_CANCEL;
	*dmgptr += rnd(4);		/* (4..6)d4 */
    }

    /* give the hit message prior to inflicting the effects */
    verb = mb_verb[!!Hallucination][attack_indx];
    if (youattack || youdefend || vis) {
	result = TRUE;
	pline_The("magic-absorbing weapon %s %s!",
		  vtense((const char *)0, verb), hittee);
	/* assume probing has some sort of noticeable feedback
	   even if it is being done by one monster to another */
	if (attack_indx == MB_INDEX_PROBE && !canspotmon(mdef) && !(monstersoundtype(mdef) == MS_DEEPSTATE) && !(mdef->egotype_deepstatemember))
	    map_invisible(mdef->mx, mdef->my);
    }

    /* now perform special effects */
    switch (attack_indx) {
    case MB_INDEX_CANCEL:
	old_uasmon = youmonst.data;
	/* No mdef->mcan check: even a cancelled monster can be polymorphed
	 * into a golem, and the "cancel" effect acts as if some magical
	 * energy remains in spellcasting defenders to be absorbed later.
	 */
	boolean alreadycancel = (youattack && mdef && mdef->mcan);

	if (!cancel_monst(mdef, mb, youattack, FALSE, FALSE)) {
	    resisted = TRUE;
	} else {
	    do_stun = FALSE;
	    if (youdefend) {
		if (youmonst.data != old_uasmon)
		    *dmgptr = 0;    /* rehumanized, so no more damage */
		if (u.uenmax > 0) {
		    You("lose magical energy!");
		    u.uenmax--;
		    if (u.uen > 0) u.uen--;
		    flags.botl = 1;
		}
	    } else {
		if (mdef->data == &mons[PM_CLAY_GOLEM])
		    mdef->mhp = 1;	/* cancelled clay golems will die */
		if (youattack && !alreadycancel && attacktype(mdef->data, AT_MAGC)) {
		    You("absorb magical energy!");
		    u.uenmax++;
		    u.uen++;
		    flags.botl = 1;
		}
	    }
	}
	break;

    case MB_INDEX_SCARE:
	if (youdefend) {
	    if (Antimagic) {
		resisted = TRUE;
	    } else {
		nomul(-3, "being scared stiff", TRUE);
		nomovemsg = "";
		if (magr && magr == u.ustuck && sticks(youmonst.data)) {
		    setustuck((struct monst *)0);
		    You("release %s!", mon_nam(magr));
		}
	    }
	} else {
	    if (rn2(2) && resist(mdef, WEAPON_CLASS, 0, NOTELL))
		resisted = TRUE;
	    else
		monflee(mdef, 3, FALSE, (mdef->mhp > *dmgptr), FALSE);
	}
	if (!resisted) do_stun = FALSE;
	break;

    case MB_INDEX_STUN:
	do_stun = TRUE;		/* (this is redundant...) */
	break;

    case MB_INDEX_PROBE:
	if (youattack && (mb->spe == 0 || !rn2(3 * abs(mb->spe)))) {
	    pline_The("%s is insightful.", verb);
	    /* pre-damage status */
	    probe_monster(mdef);
	}
	break;
    }
    /* stun if that was selected and a worse effect didn't occur */
    if (do_stun) {
	if (youdefend) {
	    make_stunned((HStun + 3), FALSE);
	    if (specialtype == 1 && !rn2(3)) make_confused(HConfusion + 4, FALSE);
	} else {
	    mdef->mstun = 1;
	    if (specialtype == 1 && !rn2(3)) mdef->mconf = 1;
	}
	/* avoid extra stun message below if we used mb_verb["stun"] above */
	if (attack_indx == MB_INDEX_STUN) do_stun = FALSE;
    }
    /* lastly, all this magic can be confusing... */
    do_confuse = !rn2(12);
    if (do_confuse) {
	if (youdefend)
	    make_confused(HConfusion + 4, FALSE);
	else
	    mdef->mconf = 1;
    }

    if (youattack || youdefend || vis) {
	(void) upstart(hittee);	/* capitalize */
	if (resisted) {
	    pline("%s %s!", hittee, vtense(hittee, "resist"));
	    shieldeff(youdefend ? u.ux : mdef->mx,
		      youdefend ? u.uy : mdef->my);
	}
	if ((do_stun || do_confuse) && flags.verbose) {
	    char buf[BUFSZ];

	    buf[0] = '\0';
	    if (do_stun) strcat(buf, "stunned");
	    if (do_stun && do_confuse) strcat(buf, " and ");
	    if (do_confuse) strcat(buf, "confused");
	    pline("%s %s %s%c", hittee, vtense(hittee, "are"),
		  buf, (do_stun && do_confuse) ? '!' : '.');
	}
    }

    return result;
}

/* will a given weapon "otmp" with an egotype get a double damage bonus against the monster "mtmp"? by Amy
 * for egotype weapons */
boolean
ego_slay_applies(otmp, mtmp)
struct obj *otmp;
struct monst *mtmp;
{
	if (!otmp) {
		impossible("ego_slay_applies called with no otmp?");
		return FALSE;
	}
	if (!mtmp) {
		impossible("ego_slay_applies called with no mtmp?");
		return FALSE;
	}
	if (!otmp->enchantment) return FALSE;

	switch (otmp->enchantment) {

		case WEAPEGO_SLAY_ORC: return ((mtmp->data->mflags2 & M2_ORC) || mtmp->data->mlet == S_ORC);
		case WEAPEGO_SLAY_ANT: return (mtmp->data->mlet == S_ANT);
		case WEAPEGO_SLAY_COCK: return (mtmp->data->mlet == S_COCKATRICE);
		case WEAPEGO_SLAY_CANINE: return (mtmp->data->mlet == S_DOG);
		case WEAPEGO_SLAY_FELINE: return (mtmp->data->mlet == S_FELINE);
		case WEAPEGO_SLAY_HUMANOID: return (mtmp->data->mlet == S_HUMANOID);
		case WEAPEGO_SLAY_DEMON: return (mtmp->data->mlet == S_IMP || mtmp->data->mlet == S_DEMON || (mtmp->data->mflags2 & M2_DEMON) );
		case WEAPEGO_SLAY_KOBOLD: return (mtmp->data->mlet == S_KOBOLD);
		case WEAPEGO_SLAY_NYMPH: return (mtmp->data->mlet == S_NYMPH);
		case WEAPEGO_SLAY_QUADRUPED: return (mtmp->data->mlet == S_QUADRUPED);
		case WEAPEGO_SLAY_RODENT: return (mtmp->data->mlet == S_RODENT);
		case WEAPEGO_SLAY_SPIDER: return (mtmp->data->mlet == S_SPIDER || (mtmp->data->mflags3 & M3_SPIDER) );
		case WEAPEGO_SLAY_EQUINE: return (mtmp->data->mlet == S_UNICORN);
		case WEAPEGO_SLAY_VORTEX: return (mtmp->data->mlet == S_VORTEX);
		case WEAPEGO_SLAY_XAN: return (mtmp->data->mlet == S_XAN);
		case WEAPEGO_SLAY_LIGHT: return (mtmp->data->mlet == S_LIGHT);
		case WEAPEGO_SLAY_ZOUTHERN: return (mtmp->data->mlet == S_ZOUTHERN);
		case WEAPEGO_SLAY_ANGEL: return (mtmp->data->mlet == S_ANGEL);
		case WEAPEGO_SLAY_BIRD: return (mtmp->data->mlet == S_BAT);
		case WEAPEGO_SLAY_DRAGON: return (mtmp->data->mlet == S_DRAGON);
		case WEAPEGO_SLAY_ELEMENTAL: return (mtmp->data->mlet == S_ELEMENTAL);
		case WEAPEGO_SLAY_FUNGUS: return (mtmp->data->mlet == S_FUNGUS);
		case WEAPEGO_SLAY_GNOME: return (mtmp->data->mlet == S_GNOME || (mtmp->data->mflags2 & M2_GNOME) );
		case WEAPEGO_SLAY_GIANT: return (mtmp->data->mlet == S_GIANT || (mtmp->data->mflags2 & M2_GIANT) );
		case WEAPEGO_SLAY_FISH: return (mtmp->data->mlet == S_EEL || mtmp->data->mlet == S_FLYFISH);
		case WEAPEGO_SLAY_KOP: return (mtmp->data->mlet == S_KOP);
		case WEAPEGO_SLAY_UNDEAD: return (mtmp->data->mflags2 & M2_UNDEAD);
		case WEAPEGO_SLAY_SNAKE: return (mtmp->data->mlet == S_NAGA || mtmp->data->mlet == S_SNAKE);
		case WEAPEGO_SLAY_OGRE: return (mtmp->data->mlet == S_OGRE);
		case WEAPEGO_SLAY_RUSTMONST: return (mtmp->data->mlet == S_RUSTMONST);
		case WEAPEGO_SLAY_TROLL: return (mtmp->data->mlet == S_TROLL);
		case WEAPEGO_SLAY_UMBER: return (mtmp->data->mlet == S_UMBER);
		case WEAPEGO_SLAY_XORN: return (mtmp->data->mlet == S_XORN);
		case WEAPEGO_SLAY_APE: return (mtmp->data->mlet == S_YETI);
		case WEAPEGO_SLAY_HUMAN: return (mtmp->data->mlet == S_HUMAN);
		case WEAPEGO_SLAY_GOLEM: return (mtmp->data->mlet == S_GOLEM);
		case WEAPEGO_SLAY_LIZARD: return (mtmp->data->mlet == S_LIZARD);
		case WEAPEGO_SLAY_FOOD: return (mtmp->data->mlet == S_BAD_FOOD);
		case WEAPEGO_SLAY_COIN: return (mtmp->data->mlet == S_BAD_COINS);
		case WEAPEGO_SLAY_NEMESIS: return (monstersoundtype(mtmp) == MS_NEMESIS);
		case WEAPEGO_SLAY_GRUE: return (mtmp->data->mlet == S_GRUE);
		case WEAPEGO_SLAY_WALL: return (mtmp->data->mlet == S_WALLMONST);
		case WEAPEGO_SLAY_TURRET: return (mtmp->data->mlet == S_TURRET);
		case WEAPEGO_SLAY_TILDE: return (mtmp->data->mlet == S_WORM_TAIL);
		case WEAPEGO_SLAY_SOLDIER: return (monstersoundtype(mtmp) == MS_SOLDIER);
		case WEAPEGO_SLAY_RIDER: return (monstersoundtype(mtmp) == MS_RIDER);
		case WEAPEGO_SLAY_SHOPKEEPER: return (monstersoundtype(mtmp) == MS_SELL);
		case WEAPEGO_SLAY_PRIEST: return (monstersoundtype(mtmp) == MS_PRIEST);
		case WEAPEGO_SLAY_WERE: return (monstersoundtype(mtmp) == MS_WERE);
		case WEAPEGO_SLAY_PROSTITUTE: return (monstersoundtype(mtmp) == MS_WHORE);
		case WEAPEGO_SLAY_SUPERMAN: return (monstersoundtype(mtmp) == MS_SUPERMAN);
		case WEAPEGO_SLAY_FARTER: return (monstersoundtype(mtmp) == MS_FART_NORMAL || monstersoundtype(mtmp) == MS_FART_QUIET || monstersoundtype(mtmp) == MS_FART_LOUD);
		case WEAPEGO_SLAY_BOSS: return (monstersoundtype(mtmp) == MS_BOSS);
		case WEAPEGO_SLAY_SHOE: return (monstersoundtype(mtmp) == MS_SHOE);
		case WEAPEGO_SLAY_PERFUME: return (monstersoundtype(mtmp) == MS_STENCH);
		case WEAPEGO_SLAY_CONVERTER: return (monstersoundtype(mtmp) == MS_CONVERT);
		case WEAPEGO_SLAY_HCALIEN: return (monstersoundtype(mtmp) == MS_HCALIEN);
		case WEAPEGO_SLAY_SOCK: return (monstersoundtype(mtmp) == MS_SOCKS);
		case WEAPEGO_SLAY_PANTS: return (monstersoundtype(mtmp) == MS_PANTS);
		case WEAPEGO_SLAY_CAR: return (monstersoundtype(mtmp) == MS_CAR);
		case WEAPEGO_SLAY_PRINCESS: return (monstersoundtype(mtmp) == MS_PRINCESSLEIA);
		case WEAPEGO_SLAY_SING: return (monstersoundtype(mtmp) == MS_SING);
		case WEAPEGO_SLAY_ALLA: return (monstersoundtype(mtmp) == MS_ALLA);
		case WEAPEGO_SLAY_ROBOT: return (monstersoundtype(mtmp) == MS_BOT);
		case WEAPEGO_SLAY_WOLLOH: return (monstersoundtype(mtmp) == MS_WOLLOH);
		case WEAPEGO_SLAY_MAFIA: return (monstersoundtype(mtmp) == MS_METALMAFIA);
		case WEAPEGO_SLAY_DEEPSTATE: return (monstersoundtype(mtmp) == MS_DEEPSTATE);
		case WEAPEGO_SLAY_TALON: return (monstersoundtype(mtmp) == MS_TALONCOMPANY);
		case WEAPEGO_SLAY_REGULATOR: return (monstersoundtype(mtmp) == MS_REGULATOR);
		case WEAPEGO_SLAY_RAIDER: return (monstersoundtype(mtmp) == MS_RAIDER);
		case WEAPEGO_SLAY_ENCLAVE: return (monstersoundtype(mtmp) == MS_ENCLAVE);
		case WEAPEGO_SLAY_MUTANT: return (monstersoundtype(mtmp) == MS_MUTANT);
		case WEAPEGO_SLAY_BOS: return (monstersoundtype(mtmp) == MS_BOS);
		case WEAPEGO_SLAY_OUTCAST: return (monstersoundtype(mtmp) == MS_OUTCAST);
		case WEAPEGO_SLAY_ENCHRES: return ((mtmp->data->mresists & MR_PLUSFOUR) || (mtmp->data->mresists & MR_PLUSTHREE) || (mtmp->data->mresists & MR_PLUSTWO) || (mtmp->data->mresists & MR_PLUSONE) );
		case WEAPEGO_SLAY_AIR: return (mtmp->data->mflags1 & M1_FLY);
		case WEAPEGO_SLAY_STUPID: return (mtmp->data->mflags1 & M1_MINDLESS);
		case WEAPEGO_SLAY_ANIMAL: return (mtmp->data->mflags1 & M1_ANIMAL);
		case WEAPEGO_SLAY_VEGETARIAN: return ((mtmp->data->mflags1 & M1_HERBIVORE) && !(mtmp->data->mflags1 & M1_CARNIVORE));
		case WEAPEGO_SLAY_ELF: return (mtmp->data->mflags2 & M2_ELF);
		case WEAPEGO_SLAY_DWARF: return (mtmp->data->mflags2 & M2_DWARF);
		case WEAPEGO_SLAY_HOBBIT: return (mtmp->data->mflags2 & M2_HOBBIT);
		case WEAPEGO_SLAY_LORD: return ((mtmp->data->mflags2 & M2_LORD) || (mtmp->data->mflags2 & M2_PRINCE) );
		case WEAPEGO_SLAY_MAN: return (mtmp->data->mflags2 & M2_MALE);
		case WEAPEGO_SLAY_WOMAN: return (mtmp->data->mflags2 & M2_FEMALE);
		case WEAPEGO_SLAY_NEUTRUM: return (mtmp->data->mflags2 & M2_NEUTER);
		case WEAPEGO_SLAY_DOMESTIC: return (mtmp->data->mflags2 & M2_NEUTER);
		case WEAPEGO_SLAY_NASTY: return (mtmp->data->mflags2 & M2_NASTY);
		case WEAPEGO_SLAY_NONMOVING: return ((mtmp->data->mflags3 & M3_NONMOVING) || (mtmp->data->mlet == S_TURRET) || !(mtmp->data->mmove) );
		case WEAPEGO_SLAY_EGO: return (mtmp->isegotype);
		case WEAPEGO_SLAY_MIND_FLAYER: return (mtmp->data->mflags3 & M3_IS_MIND_FLAYER);
		case WEAPEGO_SLAY_UNCOMMON: return ((mtmp->data->mflags3 & M3_FREQ_UNCOMMON2) || (mtmp->data->mflags3 & M3_FREQ_UNCOMMON3) || (mtmp->data->mflags3 & M3_FREQ_UNCOMMON5) || (mtmp->data->mflags3 & M3_FREQ_UNCOMMON7) || (mtmp->data->mflags3 & M3_FREQ_UNCOMMON10) );
		case WEAPEGO_SLAY_COW: return (mtmp->data->mflags5 & M5_SPACEWARS);
		case WEAPEGO_SLAY_JOKE: return (mtmp->data->mflags5 & M5_JOKE);
		case WEAPEGO_SLAY_DIABLO: return (mtmp->data->mflags5 & M5_DIABLO);
		case WEAPEGO_SLAY_VANILLA: return (mtmp->data->mflags5 & M5_VANILLA);
		case WEAPEGO_SLAY_RANDO: return (mtmp->data->mflags5 & M5_RANDOMIZED);
		case WEAPEGO_SLAY_SCRIPT: return (mtmp->data->mflags5 & M5_JONADAB);
		case WEAPEGO_SLAY_ELONA: return (mtmp->data->mflags5 & M5_ELONA);
		case WEAPEGO_SLAY_AOE: return (mtmp->data->mflags5 & M5_AOE);
		case WEAPEGO_SLAY_CDDA: return (mtmp->data->mflags5 & M5_CDDA);

		case WEAPEGO_FIERY: return (!resists_fire(mtmp));
		case WEAPEGO_FROSTY: return (!resists_cold(mtmp));
		case WEAPEGO_ACID: return (!resists_acid(mtmp));
		case WEAPEGO_SHOCK: return (!resists_elec(mtmp));
		case WEAPEGO_POISON: return (!resists_poison(mtmp));
		case WEAPEGO_MAGIC: return (!resists_magm(mtmp));

		default: return FALSE;
	}

	return FALSE;
}

/* Function used when someone attacks someone else with an artifact
 * weapon.  Only adds the special (artifact) damage, and returns a 1 if it
 * did something special (in which case the caller won't print the normal
 * hit message).  This should be called once upon every artifact attack;
 * dmgval() no longer takes artifact bonuses into account.  Possible
 * extension: change the killer so that when an orc kills you with
 * Stormbringer it's "killed by Stormbringer" instead of "killed by an orc".
 */
boolean
artifact_hit(magr, mdef, otmp, dmgptr, dieroll)
struct monst *magr, *mdef;
struct obj *otmp;
int *dmgptr;
int dieroll; /* needed for Magicbane and vorpal blades */
{
	boolean youattack = (magr == &youmonst);
	boolean youdefend = (mdef == &youmonst);
	boolean vis = (!youattack && magr && cansee(magr->mx, magr->my))
	    || (!youdefend && cansee(mdef->mx, mdef->my))
	    || (youattack && u.uswallow && mdef == u.ustuck && !Blind);
	boolean realizes_damage;
	const char *wepdesc;
	static const char you[] = "you";
	char hittee[BUFSIZ];
	boolean special_applies;
	boolean willreturntrue = 0;
	int specialtype = 0; /* for magicbane-esque artifacts --Amy */

	/* monsters can smash you with e.g. Instant Death even though that's not a melee weapon, this is intentional --Amy
	 * however, we can't allow the player's pets to smash enemies with such weapons as that would be way too OP! */
	if (magr && !youattack && magr->mtame && (is_launcher(otmp) || is_missile(otmp) || is_ammo(otmp) || (is_lightsaber(otmp) && !otmp->lamplit) || (is_pole(otmp)) ) ) return 0;

	strcpy(hittee, youdefend ? you : mon_nam(mdef));

	/* The following takes care of most of the damage, but not all--
	 * the exception being for level draining, which is specially
	 * handled.  Messages are done in this function, however.
	 */
	*dmgptr += spec_dbon(otmp, mdef, *dmgptr);

	if (spec_dbon_applies)
	    special_applies = TRUE;
	else {
	    const struct artifact *weap = get_artifact(otmp);
	    special_applies = weap && spec_applies_number(weap, mdef, otmp);
	}

	if (youattack && youdefend) {
	    impossible("attacking yourself with weapon?");
	    return FALSE;
	}

	realizes_damage = (youdefend || vis || 
			   /* feel the effect even if not seen */
			   (youattack && mdef == u.ustuck));

	/* the four basic attacks: fire, cold, shock and missiles */
	if (attacks(AD_FIRE, otmp)) {
	    if (realizes_damage) {
		if (otmp && otmp->oartifact == ART_DICHOTOMY) { /* too lazy to account for monsters with one of the two res */
			pline_The("hot-cold weapon %s %s%c",
			!spec_dbon_applies ? "hits" : "frost-burns",
			hittee, !spec_dbon_applies ? '.' : '!');
		} else {
			pline_The("fiery weapon %s %s%c",
			!spec_dbon_applies ? "hits" :
			(mdef->data == &mons[PM_WATER_ELEMENTAL]) ?
			"vaporizes part of" : "burns",
			hittee, !spec_dbon_applies ? '.' : '!');
		}
	    }
	    if (!rn2(50)) (void) destroy_mitem(mdef, POTION_CLASS, AD_FIRE);
	    if (!rn2(50)) (void) destroy_mitem(mdef, SCROLL_CLASS, AD_FIRE);
	    if (!rn2(75)) (void) destroy_mitem(mdef, SPBOOK_CLASS, AD_FIRE);
	    if (youdefend && Slimed) burn_away_slime();
	    if (realizes_damage) willreturntrue = 1;
	}
	if (attacks(AD_COLD, otmp)) {
	    if (realizes_damage)
		pline_The("ice-cold weapon %s %s%c",
			!spec_dbon_applies ? "hits" : "freezes",
			hittee, !spec_dbon_applies ? '.' : '!');
	    if (!rn2(100)) (void) destroy_mitem(mdef, POTION_CLASS, AD_COLD);
	    if (realizes_damage) willreturntrue = 1;
	}
	if (attacks(AD_DRST, otmp)) {
	    if (realizes_damage)
		pline_The("venom-covered weapon %s %s%c",
			!spec_dbon_applies ? "hits" : "poisons",
			hittee, !spec_dbon_applies ? '.' : '!');
	    if (realizes_damage) willreturntrue = 1;
	}
	if (attacks(AD_ELEC, otmp)) {
	    if (realizes_damage)
		pline_The("electrified weapon hits%s %s%c",
			  !spec_dbon_applies ? "" : "!  Lightning strikes",
			  hittee, !spec_dbon_applies ? '.' : '!');
	    if (!rn2(150)) (void) destroy_mitem(mdef, RING_CLASS, AD_ELEC);
	    if (!rn2(150)) (void) destroy_mitem(mdef, WAND_CLASS, AD_ELEC);
	    if (realizes_damage) willreturntrue = 1;
	}
	if (attacks(AD_ACID, otmp)) {
	    if (realizes_damage)
		pline_The("corrosive weapon %s %s%c",
			!spec_dbon_applies ? "hits" : "vitriolizes",
			hittee, !spec_dbon_applies ? '.' : '!');
	    if (!rn2(30)) erode_armor(mdef, TRUE);
	    if (realizes_damage) willreturntrue = 1;
	}
	if (attacks(AD_MAGM, otmp)) {
	    if (realizes_damage)
		pline_The("imaginary widget hits%s %s%c",
			  !spec_dbon_applies ? "" :
				"!  A hail of magic missiles strikes",
			  hittee, !spec_dbon_applies ? '.' : '!');
	    if (realizes_damage) willreturntrue = 1;
	}

	if (attacks(AD_STUN, otmp) && dieroll <= MB_MAX_DIEROLL) {

	    specialtype = 0;
	    if (otmp->oartifact == ART_SCREAMOUT) specialtype = 1;

	    /* Magicbane's special attacks (possibly modifies hittee[]) */
	    if (Mb_hit(magr, mdef, otmp, dmgptr, dieroll, vis, hittee, specialtype)) willreturntrue = 1;
	}

	if (!special_applies) {
	    /* since damage bonus didn't apply, nothing more to do;  
	       no further attacks have side-effects on inventory */
	    /* [ALI] The Tsurugi of Muramasa has no damage bonus but
	       is handled below so avoid early exit if SPFX_BEHEAD set
	       and the defender is vulnerable */
	    /* Amy edit: way too many special cases, in the case of
		 doubt we have to go through the remaining possibilities
		 anyway to ensure none are missed
	     * edit again: but we need to make sure only susceptible
		 monsters are affected! */

	    return FALSE;
	}

	if(otmp->oartifact == ART_REAVER){
	 if(youattack){
	  if(mdef->minvent && (Role_if(PM_PIRATE) || !rn2(10) ) ){
		struct obj *otmp2, **minvent_ptr;
		long unwornmask;

		if((otmp2 = mdef->minvent) != 0) {
			/* take the object away from the monster */
			obj_extract_self(otmp2);
			if ((unwornmask = otmp2->owornmask) != 0L) {
				mdef->misc_worn_check &= ~unwornmask;
				if (otmp2->owornmask & W_WEP) {
					setmnotwielded(mdef,otmp2);
					MON_NOWEP(mdef);
				}
				otmp2->owornmask = 0L;
				update_mon_intrinsics(mdef, otmp2, FALSE, FALSE);
			}
			/* give the object to the character */
			otmp2 = (Role_if(PM_PIRATE) || Role_if(PM_KORSAIR) || PirateSpeakOn) ? 
				hold_another_object(otmp2, "Ye snatched but dropped %s.",
						   doname(otmp2), "Ye steal: ") :
				hold_another_object(otmp2, "You snatched but dropped %s.",
						   doname(otmp2), "You steal: ");
			if (otmp2->otyp == CORPSE &&
				touch_petrifies(&mons[otmp2->corpsenm]) && (!uarmg || FingerlessGloves)) {
				static char kbuf[BUFSZ];

				sprintf(kbuf, "a stolen petrifying corpse");
				instapetrify(kbuf);
			}
			if (otmp2->otyp == PETRIFYIUM_BAR && (!uarmg || FingerlessGloves)) {
				static char kbuf[BUFSZ];

				sprintf(kbuf, "a stolen petrifyium bar");
				instapetrify(kbuf);

			}
			if (otmp2->otyp == PETRIFYIUM_BRA && (!uarmg || FingerlessGloves)) {
				static char kbuf[BUFSZ];

				sprintf(kbuf, "a stolen petrifyium bra");
				instapetrify(kbuf);

			}
			/* more take-away handling, after theft message */
			if (unwornmask & W_WEP) {		/* stole wielded weapon */
				possibly_unwield(mdef, FALSE);
			} else if (unwornmask & W_ARMG) {	/* stole worn gloves */
				mselftouch(mdef, (const char *)0, TRUE);
				if (mdef->mhp <= 0)	/* it's now a statue */
					return 1; /* monster is dead */
			}
		}
	  }
	 }
	 else if(youdefend){
		char buf[BUFSZ];
		buf[0] = '\0';
		steal(magr, buf, FALSE, FALSE, FALSE);
	 }
	 else{
		struct obj *obj;
		/* find an object to steal, non-cursed if magr is tame */
		for (obj = mdef->minvent; obj; obj = obj->nobj)
		    if (!magr->mtame || !obj->cursed)
				break;

		if (obj) {
			char buf[BUFSZ], onambuf[BUFSZ], mdefnambuf[BUFSZ];

			/* make a special x_monnam() call that never omits
			   the saddle, and save it for later messages */
			strcpy(mdefnambuf, x_monnam(mdef, ARTICLE_THE, (char *)0, 0, FALSE));
			if (u.usteed == mdef &&
					obj == which_armor(mdef, W_SADDLE))
				/* "You can no longer ride <steed>." */
				dismount_steed(DISMOUNT_POLY);
			obj_extract_self(obj);
			if (obj->owornmask) {
				mdef->misc_worn_check &= ~obj->owornmask;
				if (obj->owornmask & W_WEP)
				    setmnotwielded(mdef,obj);
				obj->owornmask = 0L;
				update_mon_intrinsics(mdef, obj, FALSE, FALSE);
			}
			/* add_to_minv() might free obj [if it merges] */
			if (vis)
				strcpy(onambuf, doname(obj));
			(void) add_to_minv(magr, obj);
			if (vis) {
				strcpy(buf, Monnam(magr));
				pline("%s steals %s from %s!", buf,
				    onambuf, mdefnambuf);
			}
			possibly_unwield(mdef, FALSE);
			mdef->mstrategy &= ~STRAT_WAITFORU;
			mselftouch(mdef, (const char *)0, FALSE);
			if (mdef->mhp <= 0)
				return 1;
		}
	 }
	}

	/* STEPHEN WHITE'S NEW CODE - note by Amy: this is for weapons which can poison the enemy */
	if (otmp->oartifact == ART_SERPENT_S_TONGUE || otmp->oartifact == ART_GIVE_US_A_NAME || otmp->oartifact == ART_DIRGE || otmp->oartifact == ART_BLOODGIFTED_VENOM || otmp->oartifact == ART_IRON_SERPENT || otmp->oartifact == ART_IRON_LOTUS || otmp->oartifact == ART_VENOMLASH || otmp->oartifact == ART_ROLLROLLROLL___ || otmp->oartifact == ART_HOH_LEVEL_GREENITY || otmp->oartifact == ART_CAPSULITH || otmp->oartifact == ART_TOXIC_PINK || otmp->oartifact == ART_BIBLICAL_PLAGUE || otmp->oartifact == ART_THORNS || otmp->oartifact == ART_DEVIOUS_DILJER || otmp->oartifact == ART_NECMEASURE || otmp->oartifact == ART_VENOREAL || otmp->oartifact == ART_TWISTED_TURN || otmp->oartifact == ART_VERYGRIMTOOTH || otmp->oartifact == ART_SHIZUGAMI_S_MIZUCHI || otmp->oartifact == ART_SCHOSCHO_BARBITUER || otmp->oartifact == ART_WONDERLIGHT || otmp->oartifact == ART_WAR_DECLARATION || otmp->oartifact == ART_GREENLINGS_LASH || otmp->oartifact == ART_EGRI_DUEU || otmp->oartifact == ART_WRONG_GREEN || otmp->oartifact == ART_POISON_BURST || otmp->oartifact == ART_THOSE_LAZY_PROGRAMMERS || otmp->oartifact == ART_HALLOW_MOONFALL || otmp->oartifact == ART_QUEUE_STAFF || otmp->oartifact == ART_SNAKELASH || otmp->oartifact == ART_SWORD_OF_BHELEU) {
	    otmp->dknown = TRUE;
	    pline_The("twisted weapon poisons %s!",
		    youdefend ? "you" : mon_nam(mdef));
	    if (!youdefend && otmp->oartifact == ART_SCHOSCHO_BARBITUER) adjalign(-1);

	    if (youdefend ? (Poison_resistance && (StrongPoison_resistance || rn2(10)) ) : (resists_poison(mdef) && !player_will_pierce_resistance()) ) {
		if (youdefend)
		    You("are not affected by the poison.");
		else
		    pline("%s seems unaffected by the poison.", Monnam(mdef));
		willreturntrue = 1;
	    }
	    switch (rnd(10)) {
		case 1:
		case 2:
		case 3:
		case 4:
		    *dmgptr += d(1,6) + 2;
		    break;
		case 5:
		case 6:
		case 7:
		    *dmgptr += d(2,6) + 4;
		    break;
		case 8:
		case 9:
		    *dmgptr += d(3,6) + 6;
		    break;
		case 10:
			if (!rn2(20) && !(!youdefend && resists_poison(mdef)) && !(youdefend && uarmf && uarmf->oartifact == ART_PURPLE_JUNGLE) && !(youdefend && uarms && uarms->oartifact == ART_ANTINSTANT_DEATH) ) {
		    pline_The("poison was deadly...");
		    *dmgptr = 2 *
			    (youdefend ? Upolyd ? u.mh : u.uhp : mdef->mhp) +
			    FATAL_DAMAGE_MODIFIER;
			}
			else { *dmgptr += d(4,6) + 6; }
		    break;
	    }
	    willreturntrue = 1;
	}

       if (otmp->oartifact == ART_DOOMBLADE && dieroll < 6) {
	    if (youattack)
		You("plunge the Doomblade deeply into %s!",
			mon_nam(mdef));
	    else
		pline("%s plunges the Doomblade deeply into %s!",
			Monnam(magr), hittee);
		if (youattack && (PlayerHearsSoundEffects)) pline(issoviet ? "Tak chto vy dumayete, vy mozhete bit' igru tol'ko potomu, chto vy nashli artefakt. Bednyy zabluzhdayutsya dusha." : "Doaaaaaai!");
	    *dmgptr += rnd(4) * 5;
	    willreturntrue = 1;
       }

       if (otmp->oartifact == ART_FUHITSUYONA_HAMETSU_NO_GAR && dieroll < 6) {
	    if (youattack)
		You("plunge the sword deeply into %s!",
			mon_nam(mdef));
	    else
		pline("%s plunges the sword deeply into %s!",
			Monnam(magr), hittee);
		if (youattack && (PlayerHearsSoundEffects)) pline(issoviet ? "Tak chto vy dumayete, vy mozhete bit' igru tol'ko potomu, chto vy nashli artefakt. Bednyy zabluzhdayutsya dusha." : "Doaaaaaai!");
	    *dmgptr += rnd(4) * 5;
	    willreturntrue = 1;
       }

       if (otmp->oartifact == ART_INRAM && !rn2(5)) {
	    if (youattack)
		You("ram the heel into %s!", mon_nam(mdef));
	    else
		pline("%s rams the heel into %s!", Monnam(magr), hittee);
	    *dmgptr += rnd(20);
	    willreturntrue = 1;
       }

       if (otmp->oartifact == ART_WOEBLADE && dieroll < 6) {
	    if (youattack)
		You("plunge the Woeblade deeply into %s!",
			mon_nam(mdef));
	    else
		pline("%s plunges the Woeblade deeply into %s!",
			Monnam(magr), hittee);
		if (youattack && (PlayerHearsSoundEffects)) pline(issoviet ? "Tak chto vy dumayete, vy mozhete bit' igru tol'ko potomu, chto vy nashli artefakt. Bednyy zabluzhdayutsya dusha." : "Doaaaaaai!");
	    *dmgptr += rnd(4) * 5;
	    willreturntrue = 1;
       }

      /* END OF STEPHEN WHITE'S NEW CODE */

#if 0
	   if (otmp->oartifact == ART_SCALPEL && dieroll < 5) {
		/* faster than a speeding bullet is the Gray Mouser... */
		pline("There is a flurry of blows!");
		/* I suppose this could theoretically continue forever... */
		while (dieroll < 5) {
		   *dmgptr += rnd(8) + 1 + otmp->spe;
		   dieroll = rn2(11);
		}
	   }
	   if (otmp->oartifact == ART_HEARTSEEKER && dieroll < 3) {
		/* this weapon just sounds nasty... yuck... */
		if (!youdefend) {
		   You("plunge Heartseeker into %s!",mon_nam(mdef));
		} else {
		   pline("%s plunges Heartseeker into you!",mon_nam(mdef));
		}
		*dmgptr += rnd(6)+rnd(6)+rnd(6)+rnd(6)+4;
	   }
#endif


	/* We really want "on a natural 20" but Nethack does it in */
	/* reverse from AD&D. */
	if (spec_ability(otmp, SPFX_BEHEAD)) {
	    if ( (otmp->oartifact == ART_TSURUGI_OF_MURAMASA || otmp->oartifact == ART_HAHA_OWNED || otmp->oartifact == ART_GAYSECT || otmp->oartifact == ART_SHATTER_IN_TWO || otmp->oartifact == ART_THOUSAND_FRAGMENTS || otmp->oartifact == ART_THEIR_DED || otmp->oartifact == ART_KAMI_SORI_NO_USUI_HA || otmp->oartifact == ART_ASHIKAGA_S_REVENGE || otmp->oartifact == ART_SIGMUND_S_SMALL_LOAD || otmp->oartifact == ART_KATANA_OF_MASAMUNE || otmp->oartifact == ART_GOOD_GAME_ZUANG_LI || otmp->oartifact == ART_MINOPOWER || otmp->oartifact == ART_LIGHTNING_STROKE || otmp->oartifact == ART_DRAGONCLAN_SWORD || otmp->oartifact == ART_KILLING_EDGE) && dieroll < 2) {
		wepdesc = "The razor-sharp blade";

		if (!youdefend && mdef->data->geno & G_UNIQ) {
		    if (youattack) You("critically hit %s!", mon_nam(mdef));
		    else if (vis) pline("%s critically hits %s!", Monnam(magr), hittee);
		    *dmgptr += (GushLevel * 2);
		    willreturntrue = 1;
		    goto beheadingdone;
		}

		/* not really beheading, but so close, why add another SPFX
		 * Amy edit: that's like totally imba, man, why on earth does that work even on targets that would be
		 * too large to bisect or lack a head to behead? let's just make it deal extra damage */
		if (youattack && u.uswallow && mdef == u.ustuck) {
		    You("slice %s wide open!", mon_nam(mdef));
		    *dmgptr += (GushLevel * 2);
		    willreturntrue = 1;
		    goto beheadingdone;
		}
		if (!youdefend) {
			/* allow normal cutworm() call to add extra damage */
			if(notonhead) {
				goto beheadingdone;
			}

			if (bigmonst(mdef->data)) {
				if (youattack)
					You("slice deeply into %s!",
						mon_nam(mdef));
				else if (vis)
					pline("%s cuts deeply into %s!",
					      Monnam(magr), hittee);
				*dmgptr *= 2;
				willreturntrue = 1;
				goto beheadingdone;
			}
			*dmgptr = 2 * mdef->mhp + FATAL_DAMAGE_MODIFIER;
			pline("%s cuts %s in half!", wepdesc, mon_nam(mdef));
			if (!youdefend && otmp->oartifact == ART_HAHA_OWNED && otmp->spe > -20) otmp->spe--;
			otmp->dknown = TRUE;
			willreturntrue = 1;
			goto beheadingdone;
		} else {
			/* Invulnerable player won't be bisected */
			if (bigmonst(youmonst.data) || (uwep && uwep->oartifact == ART_KATANA_OF_MASAMUNE) || (uarms && uarms->oartifact == ART_NEXTO_LER) || StrongDiminishedBleeding || Invulnerable || ((PlayerInBlockHeels || PlayerInWedgeHeels) && tech_inuse(T_EXTREME_STURDINESS) && !rn2(2) ) || (Stoned_chiller && Stoned && !(u.stonedchilltimer) && !rn2(3)) ) {
				pline("%s cuts deeply into you!",
				      magr ? Monnam(magr) : wepdesc);
				*dmgptr *= 2;
				willreturntrue = 1;
				goto beheadingdone;
			}

			/* Players with negative AC's take less damage instead
			 * of just not getting hit.  We must add a large enough
			 * value to the damage so that this reduction in
			 * damage does not prevent death.
			 */
			*dmgptr = 2 * (Upolyd ? u.mh : u.uhp) + FATAL_DAMAGE_MODIFIER;
			pline("%s cuts you in half!", wepdesc);
			otmp->dknown = TRUE;
			willreturntrue = 1;
			goto beheadingdone;
		}
	    } else if (dieroll < 2 || (otmp->oartifact == ART_VORPAL_BLADE && mdef->data->mlet == S_JABBERWOCK)) {
		static const char * const behead_msg[2] = {
		     "%s beheads %s!",
		     "%s decapitates %s!"
		};

		if (!youdefend && mdef->data->geno & G_UNIQ) {

		    if (!has_head(mdef->data) || notonhead || u.uswallow || noncorporeal(mdef->data) || amorphous(mdef->data)) {
			    goto beheadingdone;
		    }

		    if (youattack) You("critically hit %s!", mon_nam(mdef));
		    else if (vis) pline("%s critically hits %s!", Monnam(magr), hittee);
		    *dmgptr += (GushLevel * 2);
		    willreturntrue = 1;
		    goto beheadingdone;
		}

		if (youattack && u.uswallow && mdef == u.ustuck) {
			goto beheadingdone;
		}
		wepdesc = artilist[otmp->oartifact].name;
		if (!youdefend) {
			if (!has_head(mdef->data) || notonhead || u.uswallow) {
				if (youattack)
					pline("Somehow, you miss %s wildly.",
						mon_nam(mdef));
				else if (vis)
					pline("Somehow, %s misses wildly.",
						mon_nam(magr));
				*dmgptr = 0;
				if (youattack || vis) willreturntrue = 1;
				goto beheadingdone;
			}
			if (noncorporeal(mdef->data) || amorphous(mdef->data)) {
				pline("%s slices through %s %s.", wepdesc,
				      s_suffix(mon_nam(mdef)),
				      mbodypart(mdef,NECK));
				willreturntrue = 1;
				goto beheadingdone;
			}
			*dmgptr = 2 * mdef->mhp + FATAL_DAMAGE_MODIFIER;
			pline(behead_msg[rn2(SIZE(behead_msg))],
			      wepdesc, mon_nam(mdef));
			otmp->dknown = TRUE;
			willreturntrue = 1;
			goto beheadingdone;
		} else {

			if (!has_head(youmonst.data) || Role_if(PM_COURIER)) {
				pline("Somehow, %s misses you wildly.", magr ? mon_nam(magr) : wepdesc);
				*dmgptr = 0;
				willreturntrue = 1;
				goto beheadingdone;
			}

			if (uamul && uamul->otyp == AMULET_OF_NECK_BRACE) {
				pline("Somehow, %s misses you wildly.", magr ? mon_nam(magr) : wepdesc);
				*dmgptr = 0;
				willreturntrue = 1;
				goto beheadingdone;
			}

			if (powerfulimplants() && uimplant && uimplant->oartifact == ART_DECAPITATION_UP) {
				pline("Somehow, %s misses you wildly.", magr ? mon_nam(magr) : wepdesc);
				*dmgptr = 0;
				willreturntrue = 1;
				goto beheadingdone;
			}

			if (uarms && uarms->oartifact == ART_NEXTO_LER) {
				pline("Somehow, %s misses you wildly.", magr ? mon_nam(magr) : wepdesc);
				*dmgptr = 0;
				willreturntrue = 1;
				goto beheadingdone;
			}

			if (uarmh && uarmh->oartifact == ART_REST_THE_CASE) {
				pline("Somehow, %s misses you wildly.", magr ? mon_nam(magr) : wepdesc);
				*dmgptr = 0;
				willreturntrue = 1;
				goto beheadingdone;
			}
			/* buhurt means 95% chance to not be beheaded, but tesla power helm already prevents it...
			 * so, since you still take the regular damage, buhurt makes it so that the tesla helm completely prevents the attack from hitting you --Amy */
			if (u.martialstyle == MARTIALSTYLE_BUHURT && uarmh && uarmh->otyp == TESLA_POWER_HELM && rn2(20)) {
				pline("Somehow, %s misses you wildly.", magr ? mon_nam(magr) : wepdesc);
				*dmgptr = 0;
				willreturntrue = 1;
				goto beheadingdone;
			}

			if (u.martialstyle == MARTIALSTYLE_BUHURT && uarmh && is_power_helm(uarmh) && rn2(20)) {
				pline("%s slices into your %s.", wepdesc, body_part(NECK));
				willreturntrue = 1;
				goto beheadingdone;
			}
			if (uarmh && uarmh->otyp == TESLA_POWER_HELM) {
				pline("%s slices into your %s.", wepdesc, body_part(NECK));
				willreturntrue = 1;
				goto beheadingdone;
			}
			if (uarmh && uarmh->oartifact == ART_COLONEL_BASTARD_S_BALLISTI) {
				pline("%s slices into your %s.", wepdesc, body_part(NECK));
				willreturntrue = 1;
				goto beheadingdone;
			}
			if (uarmh && itemhasappearance(uarmh, APP_COMPLETE_HELMET) ) {
				pline("%s slices into your %s.", wepdesc, body_part(NECK));
				willreturntrue = 1;
				goto beheadingdone;
			}
			if (RngeAntiBeheading) {
				pline("%s slices into your %s.", wepdesc, body_part(NECK));
				willreturntrue = 1;
				goto beheadingdone;
			}

			if (noncorporeal(youmonst.data) || amorphous(youmonst.data)) {
				pline("%s slices through your %s.", wepdesc, body_part(NECK));
				willreturntrue = 1;
				goto beheadingdone;
			}
			*dmgptr = 2 * (Upolyd ? u.mh : u.uhp) + FATAL_DAMAGE_MODIFIER;
			if (Invulnerable || ((PlayerInBlockHeels || PlayerInWedgeHeels) && tech_inuse(T_EXTREME_STURDINESS) && !rn2(2) ) || (Stoned_chiller && Stoned && !(u.stonedchilltimer) && !rn2(3)) ) {
				pline("%s slices into your %s.", wepdesc, body_part(NECK));
				willreturntrue = 1;
				goto beheadingdone;
			}
			pline(behead_msg[rn2(SIZE(behead_msg))],
			      wepdesc, "you");
			otmp->dknown = TRUE;
			/* Should amulets fall off? */
			willreturntrue = 1;
			goto beheadingdone;
		}
	    }
	}
beheadingdone:
	if (spec_ability(otmp, SPFX_DRLI)) {

		if (!youdefend) {
		    if (!resists_drli(mdef)) {
			if (vis) {
			    if(otmp->oartifact == ART_STORMBRINGER)
				pline_The("%s blade draws the life from %s!",
				      hcolor(NH_BLACK),
				      mon_nam(mdef));
#if 0	/* OBSOLETE */
			    else if(otmp->oartifact == ART_TENTACLE_STAFF)
				pline("The writhing tentacles draw the life from %s!",
				      mon_nam(mdef));
#endif
			    else
				pline("%s draws the life from %s!",
				      The(distant_name(otmp, xname)),
				      mon_nam(mdef));
			}
			if (mdef->m_lev == 0) {
			    *dmgptr = 2 * mdef->mhp + FATAL_DAMAGE_MODIFIER;
			} else {
			    int drain = rnd(8);
			    *dmgptr += drain;
			    mdef->mhpmax -= drain;
			    mdef->m_lev--;
			    drain /= 2;
			    if (drain && youattack) healup(drain, 0, FALSE, FALSE);
			    else if (drain && magr) healup_mon(magr, drain, 0, FALSE, FALSE);
			}
			if (vis) willreturntrue = 1;
		    }
		} else if (!Drain_resistance) { /* youdefend */
			int oldhpmax = u.uhpmax;

			if (Blind)
				You_feel("an %s drain your life!",
				    otmp->oartifact == ART_STORMBRINGER ?
				    "unholy blade" : "object");
			else if (otmp->oartifact == ART_STORMBRINGER)
				pline_The("%s blade drains your life!",
				      hcolor(NH_BLACK));
			else
				pline("%s drains your life!",
				      The(distant_name(otmp, xname)));
			losexp("life drainage", FALSE, TRUE);
			if (magr && magr->mhp < magr->mhpmax) {
			    magr->mhp += (oldhpmax - u.uhpmax)/2;
			    if (magr->mhp > magr->mhpmax) magr->mhp = magr->mhpmax;
			}
			willreturntrue = 1;
		}
	}
	/* WAC -- 1/6 chance of cancellation with foobane weapons */
	if (otmp->oartifact == ART_GIANTKILLER ||
	    otmp->oartifact == ART_ORCRIST ||
	    otmp->oartifact == ART_DRAGONBANE ||
	    otmp->oartifact == ART_DEMONBANE ||
	    otmp->oartifact == ART_WEREBANE ||
	    otmp->oartifact == ART_TROLLSBANE ||
	    otmp->oartifact == ART_THIEFBANE ||
	    otmp->oartifact == ART_OGRESMASHER ||
	    otmp->oartifact == ART_ELFRIST) {
		if (dieroll < 4) {
		    if (realizes_damage) {
			pline("%s %s!", The(distant_name(otmp, xname)), Blind ?
				"roars deafeningly" : "shines brilliantly");
			pline("It strikes %s!", hittee);
		    }
		    cancel_monst(mdef, otmp, youattack, TRUE, magr == mdef);
		    willreturntrue = 1;
		}
	}
	if (willreturntrue) return TRUE;

	return FALSE;
}

static NEARDATA const char recharge_type[] = { ALLOW_COUNT, ALL_CLASSES, 0 };
static NEARDATA const char invoke_types[] = { ALL_CLASSES, 0 };
		/* #invoke: an "ugly check" filters out most objects */

int
doinvoke()
{
    register struct obj *obj, *acqo;

	if (is_pentagram(u.ux, u.uy)) {
		if (yn("Invoke the magical pentagram?") == 'y') {

			You("attune yourself with the magical energy.");
			u.cnd_pentagramamount++;

			if (u.ualign.type == A_CHAOTIC) adjalign(1);

			if (rn2(3)) {
				pline("Your mana increases.");
				u.uenmax++;
			} else switch (rnd(30)) {

				case 1:
					HTeleport_control += 2;
					tele();
					break;
				case 2:
					{
					acqo = mkobj_at(SPBOOK_CLASS, u.ux, u.uy, FALSE, FALSE);
					if (acqo) {
						acqo->bknown = acqo->known = TRUE;
						pline("A book appeared at your %s!", makeplural(body_part(FOOT)));
					} else {
						pline("Nothing happens...");
						if (FailureEffects || u.uprops[FAILURE_EFFECTS].extrinsic || have_failurestone()) {
							pline("Oh wait, actually something bad happens...");
							badeffect();
						}
					  }
					}
					break;
				case 3:
					(void) monster_detect((struct obj *)0, 0);
					exercise(A_WIS, TRUE);
					break;
				case 4:
					trap_detect((struct obj *)0);
					break;
				case 5:
					object_detect((struct obj *)0, 0, FALSE);
					break;
				case 6:
					{
					boolean havegifts = u.ugifts;

					if (!havegifts) u.ugifts++;

					acqo = mk_artifact((struct obj *)0, !rn2(3) ? A_CHAOTIC : rn2(2) ? A_NEUTRAL : A_LAWFUL, TRUE);
					if (acqo) {
					    dropy(acqo);
						int acqoskill = get_obj_skill(acqo, TRUE);

						if (P_MAX_SKILL(acqoskill) == P_ISRESTRICTED) {
						    unrestrict_weapon_skill(acqoskill);
						} else if (P_MAX_SKILL(acqoskill) == P_UNSKILLED) {
							unrestrict_weapon_skill(acqoskill);
							P_MAX_SKILL(acqoskill) = P_BASIC;
						} else if (rn2(2) && P_MAX_SKILL(acqoskill) == P_BASIC) {
							P_MAX_SKILL(acqoskill) = P_SKILLED;
						} else if (!rn2(4) && P_MAX_SKILL(acqoskill) == P_SKILLED) {
							P_MAX_SKILL(acqoskill) = P_EXPERT;
						} else if (!rn2(10) && P_MAX_SKILL(acqoskill) == P_EXPERT) {
							P_MAX_SKILL(acqoskill) = P_MASTER;
						} else if (!rn2(100) && P_MAX_SKILL(acqoskill) == P_MASTER) {
							P_MAX_SKILL(acqoskill) = P_GRAND_MASTER;
						} else if (!rn2(200) && P_MAX_SKILL(acqoskill) == P_GRAND_MASTER) {
							P_MAX_SKILL(acqoskill) = P_SUPREME_MASTER;
						}

						if (Race_if(PM_RUSMOT)) {
							if (P_MAX_SKILL(acqoskill) == P_ISRESTRICTED) {
							    unrestrict_weapon_skill(acqoskill);
							} else if (P_MAX_SKILL(acqoskill) == P_UNSKILLED) {
								unrestrict_weapon_skill(acqoskill);
								P_MAX_SKILL(acqoskill) = P_BASIC;
							} else if (rn2(2) && P_MAX_SKILL(acqoskill) == P_BASIC) {
								P_MAX_SKILL(acqoskill) = P_SKILLED;
							} else if (!rn2(4) && P_MAX_SKILL(acqoskill) == P_SKILLED) {
								P_MAX_SKILL(acqoskill) = P_EXPERT;
							} else if (!rn2(10) && P_MAX_SKILL(acqoskill) == P_EXPERT) {
								P_MAX_SKILL(acqoskill) = P_MASTER;
							} else if (!rn2(100) && P_MAX_SKILL(acqoskill) == P_MASTER) {
								P_MAX_SKILL(acqoskill) = P_GRAND_MASTER;
							} else if (!rn2(200) && P_MAX_SKILL(acqoskill) == P_GRAND_MASTER) {
								P_MAX_SKILL(acqoskill) = P_SUPREME_MASTER;
							}
						}

					    discover_artifact(acqo->oartifact);

						if (!havegifts) u.ugifts--;
						pline("An artifact appeared beneath you!");

					}	

					else pline("Opportunity knocked, but nobody was home.  Bummer.");

					}

					break;
				case 7:
					pline("The RNG decides to curse-weld an item to you.");
					bad_artifact_xtra();
					break;
				case 8:
					{
					int aggroamount = rnd(6);
					if (isfriday) aggroamount *= 2;
					u.aggravation = 1;
					reset_rndmonst(NON_PM);
					while (aggroamount) {
						u.cnd_aggravateamount++;
						makemon((struct permonst *)0, u.ux, u.uy, MM_ANGRY|MM_FRENZIED);
						aggroamount--;
						if (aggroamount < 0) aggroamount = 0;
					}
					u.aggravation = 0;
					pline("Several monsters come out of a portal.");

					}

					break;
				case 9:
					pline("Your body suddenly becomes all stiff!");
					if (isstunfish) nomul(-(rnz(15)), "paralyzed by a pentagram", TRUE);
					else nomul(-(rnd(15)), "paralyzed by a pentagram", TRUE);
					break;
				case 10:

					pline("The dungeon is getting more chaotic!");
					{
					int madepool = 0;
					do_clear_areaX(u.ux, u.uy, 12, do_terrainfloodP, (void *)&madepool);
					}

					break;
				case 11:
					You_feel("powered up!");
					u.uenmax += rnd(5);
					u.uen = u.uenmax;
					break;
				case 12:
					pline("Suddenly, you gain a new companion!");
					(void) make_familiar((struct obj *)0, u.ux, u.uy, FALSE, FALSE);
					break;
				case 13:
					{

					if (Aggravate_monster) {
						u.aggravation = 1;
						reset_rndmonst(NON_PM);
					}

					    coord dd;
					    coord cc;
					    int cx,cy;
						int i;
						int randsp, randmnst, randmnsx;
						struct permonst *randmonstforspawn;
						int monstercolor;

				      cx = rn2(COLNO);
				      cy = rn2(ROWNO);

					if (!rn2(4)) {

					randsp = rno(14);
					if (!rn2(10)) randsp += rno(2);
					if (!rn2(100)) randsp += rno(5);
					if (!rn2(1000)) randsp += rno(10);
					if (!rn2(10000)) randsp += rno(20);
					randmnst = (rn2(187) + 1);
					randmnsx = (rn2(100) + 1);

					pline("You suddenly feel a surge of tension!");

					for (i = 0; i < randsp; i++) {
					/* This function will fill the map with a random amount of monsters of one class. --Amy */

					if (!enexto(&dd, u.ux, u.uy, (struct permonst *)0) ) continue;

					if (randmnst < 6)
				 	    (void) makemon(mkclass(S_ANT,0), cx, cy, MM_ADJACENTOK);
					else if (randmnst < 9)
				 	    (void) makemon(mkclass(S_BLOB,0), cx, cy, MM_ADJACENTOK);
					else if (randmnst < 11)
				 	    (void) makemon(mkclass(S_COCKATRICE,0), cx, cy, MM_ADJACENTOK);
					else if (randmnst < 15)
				 	    (void) makemon(mkclass(S_DOG,0), cx, cy, MM_ADJACENTOK);
					else if (randmnst < 18)
				 	    (void) makemon(mkclass(S_EYE,0), cx, cy, MM_ADJACENTOK);
					else if (randmnst < 22)
				 	    (void) makemon(mkclass(S_FELINE,0), cx, cy, MM_ADJACENTOK);
					else if (randmnst < 24)
				 	    (void) makemon(mkclass(S_GREMLIN,0), cx, cy, MM_ADJACENTOK);
					else if (randmnst < 29)
				 	    (void) makemon(mkclass(S_HUMANOID,0), cx, cy, MM_ADJACENTOK);
					else if (randmnst < 33)
				 	    (void) makemon(mkclass(S_IMP,0), cx, cy, MM_ADJACENTOK);
					else if (randmnst < 36)
				 	    (void) makemon(mkclass(S_JELLY,0), cx, cy, MM_ADJACENTOK);
					else if (randmnst < 41)
				 	    (void) makemon(mkclass(S_KOBOLD,0), cx, cy, MM_ADJACENTOK);
					else if (randmnst < 44)
				 	    (void) makemon(mkclass(S_LEPRECHAUN,0), cx, cy, MM_ADJACENTOK);
					else if (randmnst < 47)
				 	    (void) makemon(mkclass(S_MIMIC,0), cx, cy, MM_ADJACENTOK);
					else if (randmnst < 50)
				 	    (void) makemon(mkclass(S_NYMPH,0), cx, cy, MM_ADJACENTOK);
					else if (randmnst < 54)
				 	    (void) makemon(mkclass(S_ORC,0), cx, cy, MM_ADJACENTOK);
					else if (randmnst < 55)
				 	    (void) makemon(mkclass(S_PIERCER,0), cx, cy, MM_ADJACENTOK);
					else if (randmnst < 58)
				 	    (void) makemon(mkclass(S_QUADRUPED,0), cx, cy, MM_ADJACENTOK);
					else if (randmnst < 62)
				 	    (void) makemon(mkclass(S_RODENT,0), cx, cy, MM_ADJACENTOK);
					else if (randmnst < 65)
				 	    (void) makemon(mkclass(S_SPIDER,0), cx, cy, MM_ADJACENTOK);
					else if (randmnst < 66)
				 	    (void) makemon(mkclass(S_TRAPPER,0), cx, cy, MM_ADJACENTOK);
					else if (randmnst < 69)
				 	    (void) makemon(mkclass(S_UNICORN,0), cx, cy, MM_ADJACENTOK);
					else if (randmnst < 71)
				 	    (void) makemon(mkclass(S_VORTEX,0), cx, cy, MM_ADJACENTOK);
					else if (randmnst < 73)
				 	    (void) makemon(mkclass(S_WORM,0), cx, cy, MM_ADJACENTOK);
					else if (randmnst < 75)
				 	    (void) makemon(mkclass(S_XAN,0), cx, cy, MM_ADJACENTOK);
					else if (randmnst < 76)
				 	    (void) makemon(mkclass(S_LIGHT,0), cx, cy, MM_ADJACENTOK);
					else if (randmnst < 77)
				 	    (void) makemon(mkclass(S_ZOUTHERN,0), cx, cy, MM_ADJACENTOK);
					else if (randmnst < 78)
				 	    (void) makemon(mkclass(S_ANGEL,0), cx, cy, MM_ADJACENTOK);
					else if (randmnst < 81)
				 	    (void) makemon(mkclass(S_BAT,0), cx, cy, MM_ADJACENTOK);
					else if (randmnst < 83)
				 	    (void) makemon(mkclass(S_CENTAUR,0), cx, cy, MM_ADJACENTOK);
					else if (randmnst < 86)
				 	    (void) makemon(mkclass(S_DRAGON,0), cx, cy, MM_ADJACENTOK);
					else if (randmnst < 89)
				 	    (void) makemon(mkclass(S_ELEMENTAL,0), cx, cy, MM_ADJACENTOK);
					else if (randmnst < 94)
				 	    (void) makemon(mkclass(S_FUNGUS,0), cx, cy, MM_ADJACENTOK);
					else if (randmnst < 99)
				 	    (void) makemon(mkclass(S_GNOME,0), cx, cy, MM_ADJACENTOK);
					else if (randmnst < 102)
				 	    (void) makemon(mkclass(S_GIANT,0), cx, cy, MM_ADJACENTOK);
					else if (randmnst < 103)
				 	    (void) makemon(mkclass(S_JABBERWOCK,0), cx, cy, MM_ADJACENTOK);
					else if (randmnst < 104)
				 	    (void) makemon(mkclass(S_KOP,0), cx, cy, MM_ADJACENTOK);
					else if (randmnst < 105)
				 	    (void) makemon(mkclass(S_LICH,0), cx, cy, MM_ADJACENTOK);
					else if (randmnst < 108)
				 	    (void) makemon(mkclass(S_MUMMY,0), cx, cy, MM_ADJACENTOK);
					else if (randmnst < 110)
				 	    (void) makemon(mkclass(S_NAGA,0), cx, cy, MM_ADJACENTOK);
					else if (randmnst < 113)
				 	    (void) makemon(mkclass(S_OGRE,0), cx, cy, MM_ADJACENTOK);
					else if (randmnst < 115)
				 	    (void) makemon(mkclass(S_PUDDING,0), cx, cy, MM_ADJACENTOK);
					else if (randmnst < 116)
				 	    (void) makemon(mkclass(S_QUANTMECH,0), cx, cy, MM_ADJACENTOK);
					else if (randmnst < 118)
				 	    (void) makemon(mkclass(S_RUSTMONST,0), cx, cy, MM_ADJACENTOK);
					else if (randmnst < 121)
				 	    (void) makemon(mkclass(S_SNAKE,0), cx, cy, MM_ADJACENTOK);
					else if (randmnst < 123)
				 	    (void) makemon(mkclass(S_TROLL,0), cx, cy, MM_ADJACENTOK);
					else if (randmnst < 124)
				 	    (void) makemon(mkclass(S_UMBER,0), cx, cy, MM_ADJACENTOK);
					else if (randmnst < 125)
				 	    (void) makemon(mkclass(S_VAMPIRE,0), cx, cy, MM_ADJACENTOK);
					else if (randmnst < 127)
				 	    (void) makemon(mkclass(S_WRAITH,0), cx, cy, MM_ADJACENTOK);
					else if (randmnst < 128)
				 	    (void) makemon(mkclass(S_XORN,0), cx, cy, MM_ADJACENTOK);
					else if (randmnst < 130)
				 	    (void) makemon(mkclass(S_YETI,0), cx, cy, MM_ADJACENTOK);
					else if (randmnst < 135)
				 	    (void) makemon(mkclass(S_ZOMBIE,0), cx, cy, MM_ADJACENTOK);
					else if (randmnst < 145)
				 	    (void) makemon(mkclass(S_HUMAN,0), cx, cy, MM_ADJACENTOK);
					else if (randmnst < 147)
				 	    (void) makemon(mkclass(S_GHOST,0), cx, cy, MM_ADJACENTOK);
					else if (randmnst < 149)
				 	    (void) makemon(mkclass(S_GOLEM,0), cx, cy, MM_ADJACENTOK);
					else if (randmnst < 152)
				 	    (void) makemon(mkclass(S_DEMON,0), cx, cy, MM_ADJACENTOK);
					else if (randmnst < 155)
				 	    (void) makemon(mkclass(S_EEL,0), cx, cy, MM_ADJACENTOK);
					else if (randmnst < 160)
				 	    (void) makemon(mkclass(S_LIZARD,0), cx, cy, MM_ADJACENTOK);
					else if (randmnst < 162)
				 	    (void) makemon(mkclass(S_BAD_FOOD,0), cx, cy, MM_ADJACENTOK);
					else if (randmnst < 165)
				 	    (void) makemon(mkclass(S_BAD_COINS,0), cx, cy, MM_ADJACENTOK);
					else if (randmnst < 166) {
						if (randmnsx < 96)
				 	    (void) makemon(mkclass(S_HUMAN,0), cx, cy, MM_ADJACENTOK);
						else
				 	    (void) makemon(mkclass(S_NEMESE,0), cx, cy, MM_ADJACENTOK);
						}
					else if (randmnst < 171)
				 	    (void) makemon(mkclass(S_GRUE,0), cx, cy, MM_ADJACENTOK);
					else if (randmnst < 176)
				 	    (void) makemon(mkclass(S_WALLMONST,0), cx, cy, MM_ADJACENTOK);
					else if (randmnst < 180)
				 	    (void) makemon(mkclass(S_RUBMONST,0), cx, cy, MM_ADJACENTOK);
					else if (randmnst < 181) {
						if (randmnsx < 99)
				 	    (void) makemon(mkclass(S_HUMAN,0), cx, cy, MM_ADJACENTOK);
						else
				 	    (void) makemon(mkclass(S_ARCHFIEND,0), cx, cy, MM_ADJACENTOK);
						}
					else if (randmnst < 186)
				 	    (void) makemon(mkclass(S_TURRET,0), cx, cy, MM_ADJACENTOK);
					else if (randmnst < 187)
				 	    (void) makemon(mkclass(S_FLYFISH,0), cx, cy, MM_ADJACENTOK);
					else
				 	    (void) makemon((struct permonst *)0, cx, cy, MM_ADJACENTOK);

					}

					}

					else if (!rn2(3)) {

					randsp = rno(14);
					if (!rn2(10)) randsp += rno(2);
					if (!rn2(100)) randsp += rno(5);
					if (!rn2(1000)) randsp += rno(10);
					if (!rn2(10000)) randsp += rno(20);
					randmonstforspawn = rndmonst();

					You_feel("the arrival of monsters!");

					for (i = 0; i < randsp; i++) {

						if (!enexto(&cc, u.ux, u.uy, (struct permonst *)0) ) continue;

						(void) makemon(randmonstforspawn, cx, cy, MM_ADJACENTOK);
					}

					}

					else if (!rn2(2)) {

					randsp = rno(14);
					if (!rn2(10)) randsp += rno(2);
					if (!rn2(100)) randsp += rno(5);
					if (!rn2(1000)) randsp += rno(10);
					if (!rn2(10000)) randsp += rno(20);
					monstercolor = rnd(15);

					You_feel("a colorful sensation!");

					for (i = 0; i < randsp; i++) {

						if (!enexto(&cc, u.ux, u.uy, (struct permonst *)0) ) continue;

						(void) makemon(colormon(monstercolor), cx, cy, MM_ADJACENTOK);
					}

					}

					else {

					randsp = rno(14);
					if (!rn2(10)) randsp += rno(2);
					if (!rn2(100)) randsp += rno(5);
					if (!rn2(1000)) randsp += rno(10);
					if (!rn2(10000)) randsp += rno(20);
					monstercolor = rnd(434);

					You_feel("that a group has arrived!");

					for (i = 0; i < randsp; i++) {

						if (!enexto(&cc, u.ux, u.uy, (struct permonst *)0) ) continue;

						(void) makemon(specialtensmon(monstercolor), cx, cy, MM_ADJACENTOK);
					}

					}

					u.aggravation = 0;

					}
					break;
				case 14:

					if (u.uhunger < 1500) {
						pline("Your %s fills.", body_part(STOMACH));
						u.uhunger = 1500;
						u.uhs = 1; /* NOT_HUNGRY */
						flags.botl = 1;
					} else {
						pline("Nothing happens...");
						if (FailureEffects || u.uprops[FAILURE_EFFECTS].extrinsic || have_failurestone()) {
							pline("Oh wait, actually something bad happens...");
							badeffect();
						}
					}
					break;
				case 15:
					if (u.ualign.record < -1) {
						adjalign(-(u.ualign.record / 2));
						You_feel("partially absolved.");
					} else {
						u.alignlim++;
						adjalign(10);
						You_feel("appropriately %s.", align_str(u.ualign.type));
					}
					break;
				case 16:
					{

					/* occasionally get extremely lucky --Amy */
					if (!rn2(50)) {
						u.weapon_slots++;
						You("feel very skillful, and gain an extra skill slot!");
						break;
					}

					int nastytrapdur = (Role_if(PM_GRADUATE) ? 6 : Role_if(PM_GEEK) ? 12 : 24);
					if (!nastytrapdur) nastytrapdur = 24; /* fail safe */
					int blackngdur = (Role_if(PM_GRADUATE) ? 2000 : Role_if(PM_GEEK) ? 1000 : 500);
					if (!blackngdur ) blackngdur = 500; /* fail safe */

					pline("Your mana increases.");
					u.uenmax++;
					/* nasty trap effect - no extra message because, well, nastiness! --Amy */
					randomnastytrapeffect(rnz(nastytrapdur * (monster_difficulty() + 1)), (blackngdur - (monster_difficulty() * 3)));

					}
					break;
				case 17:
					{
					int i = rn2(A_MAX);
					adjattrib(i, 1, 0, TRUE);
					adjattrib(i, 1, 0, TRUE);
					adjattrib(i, 1, 0, TRUE);
					adjattrib(i, 1, 0, TRUE);
					adjattrib(i, 1, 0, TRUE);
					}
					break;
				case 18:
					Your("intrinsics change.");
					intrinsicgainorloss(0);
					break;
				case 19:
					{
					struct obj *pseudo;
					pseudo = mksobj(SCR_ITEM_GENOCIDE, FALSE, 2, FALSE);
					if (!pseudo) {
						pline("Nothing happens...");
						if (FailureEffects || u.uprops[FAILURE_EFFECTS].extrinsic || have_failurestone()) {
							pline("Oh wait, actually something bad happens...");
							badeffect();
						}
						break;
					}
					if (pseudo->otyp == GOLD_PIECE) pseudo->otyp = SCR_ITEM_GENOCIDE;
					(void) seffects(pseudo);
					obfree(pseudo, (struct obj *)0);	/* now, get rid of it */

					}

					break;
				case 20:
					doubleskilltraining();
					break;
				case 21:
					if (!(HAggravate_monster & INTRINSIC) && !(HAggravate_monster & TIMEOUT)) {

						int maxtrainingamount = 0;
						int skillnumber = 0;
						int actualskillselection = 0;
						int amountofpossibleskills = 1;
						int i;

						for (i = 0; i < P_NUM_SKILLS; i++) {
							if (P_SKILL(i) != P_ISRESTRICTED) continue;

							if (P_ADVANCE(i) > 0 && P_ADVANCE(i) >= maxtrainingamount) {
								if (P_ADVANCE(i) > maxtrainingamount) {
									amountofpossibleskills = 1;
									skillnumber = i;
									maxtrainingamount = P_ADVANCE(i);
								} else if (!rn2(amountofpossibleskills + 1)) {
									amountofpossibleskills++;
									skillnumber = i;
								} else {
									amountofpossibleskills++;
								}
							}
						}

						if (skillnumber > 0 && maxtrainingamount > 0) {
							unrestrict_weapon_skill(skillnumber);

							register int maxcap = P_BASIC;
							if (!rn2(2)) {
								maxcap = P_SKILLED;
								if (!rn2(2)) {
									maxcap = P_EXPERT;
									if (maxtrainingamount >= 20 && !rn2(2)) {
										maxcap = P_MASTER;
										if (maxtrainingamount >= 160 && !rn2(2)) {
											maxcap = P_GRAND_MASTER;
											if (maxtrainingamount >= 540 && !rn2(2)) {
												maxcap = P_SUPREME_MASTER;
											}
										}
									}
								}
							}

							P_MAX_SKILL(skillnumber) = maxcap;
							pline("You can now learn the %s skill, with a new cap of %s.", wpskillname(skillnumber), maxcap == P_SUPREME_MASTER ? "supreme master" : maxcap == P_GRAND_MASTER ? "grand master" : maxcap == P_MASTER ? "master" : maxcap == P_EXPERT ? "expert" : maxcap == P_SKILLED ? "skilled" : "basic");
						} else {
							pline("Nothing happens...");
							if (FailureEffects || u.uprops[FAILURE_EFFECTS].extrinsic || have_failurestone()) {
								pline("Oh wait, actually something bad happens...");
								badeffect();
							}
						}

					}

					if (HAggravate_monster & INTRINSIC) {
						HAggravate_monster &= ~INTRINSIC;
						You_feel("more acceptable!");
					}
					if (HAggravate_monster & TIMEOUT) {
						HAggravate_monster &= ~TIMEOUT;
						You_feel("more acceptable!");
					}
					break;
				case 22:
					{
						u.aggravation = 1;
						reset_rndmonst(NON_PM);
						int attempts = 0;
						register struct permonst *ptrZ;
newboss:
					do {

						ptrZ = rndmonst();
						attempts++;
						if (attempts && (attempts % 10000 == 0)) u.mondiffhack++;
						if (!rn2(2000)) reset_rndmonst(NON_PM);

					} while ( (!ptrZ || (ptrZ && !(ptrZ->geno & G_UNIQ))) && attempts < 50000);

					if (ptrZ && ptrZ->geno & G_UNIQ) {
						if (wizard) pline("monster generation: %s", ptrZ->mname);
						(void) makemon(ptrZ, u.ux, u.uy, MM_ANGRY);
					}
					else if (rn2(50)) {
						attempts = 0;
						goto newboss;
					}

					u.mondiffhack = 0;

					if (!rn2(10) ) {
						attempts = 0;
						goto newboss;
					}
					pline("Boss monsters appear from nowhere!");

					}
					u.aggravation = 0;

					break;
				case 23:
					if (!rn2(6400)) {
						ragnarok(TRUE);
						if (evilfriday) evilragnarok(TRUE,level_difficulty());

					}

					u.aggravation = 1;
					u.heavyaggravation = 1;
					DifficultyIncreased += 1;
					HighlevelStatus += 1;
					EntireLevelMode += 1;

					(void) makemon(mkclass(S_NEMESE,0), u.ux, u.uy, MM_ANGRY|MM_FRENZIED);

					u.aggravation = 0;
					u.heavyaggravation = 0;

					break;
				case 24:
					wonderspell(-1, 0);
					break;
				case 25:

					{
					int tryct = 0;
					int x, y;
					boolean canbeinawall = FALSE;
					if (!rn2(Passes_walls ? 5 : 25)) canbeinawall = TRUE;
					register struct trap *ttmp;
					for (tryct = 0; tryct < 2000; tryct++) {
						x = rn1(COLNO-3,2);
						y = rn2(ROWNO);

						if (isok(x, y) && ((levl[x][y].typ > DBWALL) || canbeinawall) && !(t_at(x, y)) ) {
								ttmp = maketrap(x, y, rndtrap(), 0, TRUE);
							if (ttmp) {
								ttmp->tseen = 0;
								ttmp->hiddentrap = 1;
							}
							if (!rn2(5)) break;
						}
					}

					You_feel("in grave danger...");
					}
					break;
				case 26:
					badeffect();
					break;
				case 27:
					if (!uinsymbiosis) {
						getrandomsymbiote(FALSE, FALSE);
						pline("Suddenly you have a symbiote!");
					} else {
						u.usymbiote.mhpmax += rnd(10);
						maybe_evolve_symbiote();
						if (u.usymbiote.mhpmax > 500) u.usymbiote.mhpmax = 500;
						flags.botl = TRUE;
						Your("symbiote seems much stronger now.");
					}
					break;
				case 28:
					decontaminate(100);
					You_feel("decontaminated.");
					break;
				case 29:
					pline("Wow!  This makes you feel good!");
					{
					int i, ii, lim;
					i = rn2(A_MAX);
					for (ii = 0; ii < A_MAX; ii++) {
						lim = AMAX(i);
						if (ABASE(i) < lim) {
							ABASE(i) = lim;
							flags.botl = 1;
							break;
						}
						if(++i >= A_MAX) i = 0;
					}

					}
					break;
				case 30:
					boostknownskillcap();
					break;
				default:
					impossible("undefined pentagram effect");
					break;

			}

			if (!rn2(6) && IS_PENTAGRAM(levl[u.ux][u.uy].typ)) {

				if (wizard) {
					if (yn("Make the pentagram fade?") == 'n')
					return 1;
				}

				levl[u.ux][u.uy].typ = ROOM;
				pline_The("pentagram fades away completely.");
				newsym(u.ux,u.uy);
			}

			return 1;
		}
	}

    obj = getobj(invoke_types, "invoke");
    if (!obj) return 0;
    if (obj->oartifact && !touch_artifact(obj, &youmonst)) return 1;
    return arti_invoke(obj);
}

STATIC_OVL int
arti_invoke(obj)
    register struct obj *obj;
{
    register const struct artifact *oart = get_artifact(obj);
	    register struct monst *mtmp;
	    register struct monst *mtmp2;
	    register struct permonst *pm;

    int summon_loop;
    int unseen;
/*
    int kill_loop;
 */

	/* highly randomized timeout; squeaking skill helps --Amy */
	int artitimeout = rnz(2000);
	if (!rn2(5)) artitimeout = rnz(20000);
	if (u.arti_carry_thamiorshard) artitimeout += 1000;
	if (obj && obj->oartifact == ART_MARC_S_DEFINITIVE_BREAK) artitimeout *= rn1(2,2);
	if (!PlayerCannotUseSkills) {
		switch (P_SKILL(P_SQUEAKING)) {
	      	case P_BASIC:	artitimeout *= 9; artitimeout /= 10; break;
	      	case P_SKILLED:	artitimeout *= 8; artitimeout /= 10; break;
	      	case P_EXPERT:	artitimeout *= 7; artitimeout /= 10; break;
	      	case P_MASTER:	artitimeout *= 6; artitimeout /= 10; break;
	      	case P_GRAND_MASTER:	artitimeout *= 5; artitimeout /= 10; break;
	      	case P_SUPREME_MASTER:	artitimeout *= 4; artitimeout /= 10; break;
	      	default: break;
		}
	}
	if (artitimeout < 1) artitimeout = 1; /* fail safe */

	if (obj->oartifact == ART_FUEL_NAIL) {
		if (u.roxannemode) {
			pline("You can only summon Roxanne once.");
			return 1;
		}
		u.roxannemode = TRUE;
		use_skill(P_SQUEAKING, 20);

		register struct monst *roxannesummon;
		roxannesummon = makemon(&mons[PM_ROXANNE], u.ux, u.uy, NO_MM_FLAGS);
		if (roxannesummon) {

			/* she's traitorious, and anyway you could get unlucky to have her be untamed by something, so we
			 * specifically change her permonst struct permanently to allow you to tame her with food */
			struct permonst* poisonroxanne = &mons[PM_ROXANNE];
			poisonroxanne->mflags2 |= M2_DOMESTIC;

			tamedog(roxannesummon, (struct obj *) 0, TRUE);
			verbalize("You've summoned me! I'll fight on your side. If you want to power me up, chat to me and give me a few crossbow bolts, then I'll turn on my poison enchantment that will poison our enemies.");
		}

		return 1;
	}

	if (obj->oartifact == ART_RE_POISON) {

		if (!obj->opoisoned) {
			obj->opoisoned = TRUE;
			pline("The arrows have been poisoned.");
		} else pline("These arrows are already poisoned.");
		return 1;
	}

	if (obj->oartifact == ART_ATARU_ONE) {
		if (!u.ataruinvoked && !exist_artifact(ETERNIUM_BLADE, artiname(ART_ATARU_TWO))) {
			register struct obj *trophy;
			u.ataruinvoked = TRUE;
			trophy = mksobj(ETERNIUM_BLADE, TRUE, FALSE, FALSE);
			if (trophy) {
				trophy = oname(trophy, artiname(ART_ATARU_TWO));
				dropy(trophy);
			}
			pline("Ataru Two was dropped on the floor.");
		} else pline("It seems that Ataru Two has been generated already.");
		return 1;
	}

	if (obj->oartifact == ART_ATAR_ATAR) {
		if (!u.ataratarinvoked) {
			register struct obj *trophy;
			u.ataratarinvoked = TRUE;
			trophy = mksobj(GREEN_LIGHTSABER, TRUE, FALSE, FALSE);
			if (trophy) {
				trophy = onameX(trophy, artiname(ART_ATAR_ATAR));
				dropy(trophy);
			}
			pline("Another copy of this artifact was dropped on the floor.");
		} else pline("Since this invocation has already been done, it cannot be performed again.");
		return 1;
	}

	if (obj->oartifact == ART_ONE_CATHLETTE) {
		if (!u.cathletteinvoked) {
			register struct obj *trophy;
			u.cathletteinvoked = TRUE;
			trophy = mksobj(KITTEN_HEEL_PUMP, TRUE, FALSE, FALSE);
			if (trophy) {
				trophy = onameX(trophy, artiname(ART_ONE_CATHLETTE));
				dropy(trophy);
			}
			pline("Another copy of this artifact was dropped on the floor.");
		} else pline("Since this invocation has already been done, it cannot be performed again.");
		return 1;
	}

	if (obj->oartifact == ART_ATARU_TWO) {
		if (!u.ataruinvoked && !exist_artifact(CRYSTAL_SWORD, artiname(ART_ATARU_ONE))) {
			register struct obj *trophy;
			u.ataruinvoked = TRUE;
			trophy = mksobj(CRYSTAL_SWORD, TRUE, FALSE, FALSE);
			if (trophy) {
				trophy = oname(trophy, artiname(ART_ATARU_ONE));
				dropy(trophy);
			}
			pline("Ataru One was dropped on the floor.");
		} else pline("It seems that Ataru One has been generated already.");
		return 1;
	}

    if(!oart || !oart->inv_prop) {
	if(obj->otyp == CRYSTAL_BALL)
	    use_crystal_ball(obj);
	else {
		pline("%s", nothing_happens);
		if (FailureEffects || u.uprops[FAILURE_EFFECTS].extrinsic || have_failurestone()) {
			pline("Oh wait, actually something bad happens...");
			badeffect();
		}
	}
	return 1;
    }

	/* all actual invokes require you to actually have the item equipped if it has a slot it "fits" in --Amy
	 * only the "special" invokes that aren't actually using something in the invocation field in artilist.h are exempt,
	 * because those also don't use invoke timeouts */

    if (oart) {
	boolean invokenotworn = FALSE;
	if (obj->oclass == ARMOR_CLASS && !(obj->owornmask & W_ARMOR) ) invokenotworn = TRUE;
	if (obj->oclass == WEAPON_CLASS && !(obj->owornmask & W_WEP) ) invokenotworn = TRUE;
	if (obj->oclass == RING_CLASS && !(obj->owornmask & W_RING) ) invokenotworn = TRUE;
	if (obj->oclass == AMULET_CLASS && !(obj->owornmask & W_AMUL) ) invokenotworn = TRUE;
	if (obj->oclass == IMPLANT_CLASS && !(obj->owornmask & W_IMPLANT) ) invokenotworn = TRUE;
	if (obj->oclass == BALL_CLASS && !(obj->owornmask & W_WEP) ) invokenotworn = TRUE;
	if (obj->oclass == CHAIN_CLASS && !(obj->owornmask & W_WEP) ) invokenotworn = TRUE;
	if (obj->oclass == VENOM_CLASS && !(obj->owornmask & W_WEP) ) invokenotworn = TRUE;
	if (is_weptool(obj) && !(obj->owornmask & W_WEP) ) invokenotworn = TRUE;
	if (is_blindfold_slot(obj) && !(obj->owornmask & W_TOOL) ) invokenotworn = TRUE;
	if (invokenotworn) {
		pline("That artifact cannot be invoked unless you wear it first.");
		return 1;
	}
    }

    if(oart->inv_prop > LAST_PROP) {
	/* It's a special power, not "just" a property */

	if (obj->oartifact >= ART_ORB_OF_DETECTION && !is_quest_artifact(obj)) {
		pline("Tapping into the powers of artifacts that don't belong to you is dangerous.");
		contaminate(rnz(100), TRUE);
		increasesanity(rnz(100));
		adjalign(-rnz(100));
	}

	if(obj->invoketimer > monstermoves) {
	    /* the artifact is tired :-) */
	    You_feel("that %s %s ignoring you.",
		     the(xname(obj)), otense(obj, "are"));
	    /* and just got more so; patience is essential... */
	    obj->invoketimer += (long) d(3,10);
	    if (!rn2(5)) obj->invoketimer += (long) rnz(100);
	    return 1;
	}
	obj->invoketimer = monstermoves + artitimeout;
	use_skill(P_SQUEAKING, rnd(10));

	u.cnd_invokecount++;

	switch(oart->inv_prop) {
	case TAMING: {
	    struct obj pseudo;

	    pseudo = zeroobj;	/* neither cursed nor blessed */
	    pseudo.otyp = SCR_TAMING;
	    (void) seffects(&pseudo);
	    break;
	  }
	case IDENTIFY:
	    {
		/* Amy edit: why on earth was there a kludge where a pseudo spellbook of id was created??? */
		int cval = rn2(4);

		if (invent) identify_pack(cval, 0, FALSE); /* like, the identify_pack function has already been invented! */

		if (obj && obj->oartifact == ART_ARKENSTONE_OF_THRAIN) {
			curse(obj);
			pline("The power of the Arkenstone is uncontrollable, but you knew that.");
			badeffect(); badeffect(); badeffect(); badeffect(); badeffect(); badeffect(); badeffect(); badeffect(); badeffect(); badeffect();
		}

		break;
	    }
	case HEALING: {
	    int healamt = (u.uhpmax + 1 - u.uhp) / 2;
	    long creamed = (long)u.ucreamed;

	    if (Upolyd) healamt = (u.mhmax + 1 - u.mh) / 2;
	    if (healamt || Sick || Slimed || Blinded > creamed)
		You_feel("better.");
	    else
		goto nothing_special;
	    if (healamt > 0) {
		if (Upolyd) u.mh += healamt;
		else u.uhp += healamt;
	    }
	    if(Sick) make_sick(0L,(char *)0,FALSE,SICK_ALL);
	    if(Slimed) Slimed = 0L;
	    if (Blinded > creamed) make_blinded(creamed, FALSE);
	    flags.botl = 1;
	    break;
	  }
	case ENERGY_BOOST: {
	    int epboost = (u.uenmax + 1 - u.uen) / 2;
	    if (epboost > 120) epboost = 120;		/* arbitrary */
	    else if (epboost < 12) epboost = u.uenmax - u.uen;
	    if(epboost) {
		You_feel("re-energized.");
		u.uen += epboost;
		percentrestoremana(2);
		flags.botl = 1;
	    } else
		goto nothing_special;
	    break;
	  }
	case UNTRAP: {
	    if(!untrap(TRUE)) {
		obj->invoketimer = 0; /* don't charge for changing their mind */
		return 0;
	    }
	    break;
	  }
	case CHARGE_OBJ:
chargingchoice:
	    {
	    if (CannotSelectItemsInPrompts) return 0;
	    struct obj *otmp = getobj(recharge_type, "charge");
	    boolean b_effect;

	    if (!otmp) {
		if (yn("Really exit with no object selected?") == 'y')
			pline("You just wasted the opportunity to charge your items.");
		else goto chargingchoice;
		obj->invoketimer = 0;
		return 0;
	    }
	    b_effect = (obj->blessed && (Role_switch == oart->role));
	    if (obj->oartifact == ART_CHARGE_O_MANIA && powerfulimplants()) b_effect = TRUE;
	    recharge(otmp, b_effect ? 1 : obj->cursed ? -1 : 0);
	    update_inventory();
	    break;
	  }
	case LEV_TELE:
	      if (!playerlevelportdisabled()) level_tele();
		else pline("You are disallowed to use this ability.");
	    break;
	case DRAGON_BREATH:
	    getdir(NULL);
	    buzz(20+AD_FIRE-1,6,u.ux,u.uy,u.dx,u.dy);
	/*       ^^^^^^^^^^^^ - see zap.c / ZT_* defines */
	    break;
	case LIGHT_AREA:
	    if (!Blind)
		pline("%s shines brightly for an instant!", The(xname(obj)));
	    else
		pline("%s grows warm for a second!", The(xname(obj)));
	    litroom(TRUE, obj);
	    vision_recalc(0);
	    if (is_undead(youmonst.data)) {
		You("burn in the radiance!");
		/* This is ground zero.  Not good news ... */
		u.uhp /= 100;
		if (u.uhp < 1) {
		    u.youaredead = 1;
		    u.uhp = 0;
		    killer_format = KILLED_BY;
		    killer = "the Holy Spear of Light";
		    done(DIED);
		    u.youaredead = 0;
		}
	    }
	    /* Undead and Demonics can't stand the light */
	    unseen = 0;
	    for (mtmp = fmon; mtmp; mtmp = mtmp->nmon) {
		if (DEADMONSTER(mtmp)) continue;
	    	if (distu(mtmp->mx, mtmp->my) > 9*9) continue;
		if (couldsee(mtmp->mx, mtmp->my) &&
			(is_undead(mtmp->data) || is_demon(mtmp->data)) &&
			!resist(mtmp, '\0', 0, TELL)) {
		    if (canseemon(mtmp))
			pline("%s burns in the radiance!", Monnam(mtmp));
		    else
			unseen++;
		    /* damage depends on distance, divisor ranges from 10 to 2 */
		    mtmp->mhp /= (10 - (distu(mtmp->mx, mtmp->my) / 10));
		    if (mtmp->mhp < 1) mtmp->mhp = 1;
		}
	    }
	    if (unseen)
		You_hear("%s of intense pain!", unseen > 1 ? "cries" : "a cry");
	    break;
	case DEATH_GAZE:
	    if (u.uluck < -9) {
		u.youaredead = 1;
		pline_The("Eye turns on you!");
		u.uhp = 0;
		killer_format = KILLED_BY;
		killer = "the Eye of the Beholder";
		done(DIED);
		u.youaredead = 0;
	    }
	    pline_The("Eye looks around with its icy gaze!");
	    for (mtmp = fmon; mtmp; mtmp = mtmp->nmon) {
		if (DEADMONSTER(mtmp)) continue;
		/* The eye is never blind ... */
		if (couldsee(mtmp->mx, mtmp->my) && !is_undead(mtmp->data)) {
		    pline("%s screams in agony!", Monnam(mtmp));
		    mtmp->mhp -= (mtmp->mhp / 3); /* nerf by Amy :P */
		    if (mtmp->mhp < 1) mtmp->mhp = 1;
		}
	    }
	    /* Tsk,tsk.. */
	    adjalign(-3);
	    u.uluck -= 3;
	    break;
	case BOSS_NUKE:
	    if (!Role_if(PM_PREVERSIONER)) {
		pline("Since you're not a preversioner, you cannot use the power of this artifact. So sorry.");
		break;
	    }
	    pline("Downsizing nuke initiated.");
	    for (mtmp = fmon; mtmp; mtmp = mtmp->nmon) {
		if (DEADMONSTER(mtmp)) continue;
		if (mtmp->data->geno & G_UNIQ) {
		    pline("%s's health is cut down by the nuke!", Monnam(mtmp));
		    mtmp->mhp -= (mtmp->mhp / 2); /* nerf by Amy :P */
		    if (mtmp->mhp < 1) mtmp->mhp = 1;
		}
	    }
	    break;
	case SPECIAL_INVOKE:

		/* dummy entry for Amy's copypasting
		if (obj->oartifact == ART_) {
			break;
		}

		*/

		if (obj->oartifact == ART_IN_SEPARATION) {

			int madepool = 0;
			do_clear_areaX(u.ux, u.uy, 8, do_lockfloodP, (void *)&madepool);
			pline(FunnyHallu ? "It's getting a little bit tight in here!" : "Walls and obstacles shoot up from the ground!");

			break;
		}

		if (obj->oartifact == ART_ELIF_S_BEAUTY) {
			You("can select karate or kung-fu as your martial arts style. Choose a style; the prompt will loop until you make a choice.");
			boolean madechoice = 0;

			while (madechoice == 0) {
				if (yn("Switch to the 'karate' style (higher unarmed to-hit, kick cannot be clumsy and not be dodged, can occasionally avoid bad effects, aggravates monsters, reduces your ability to use weapons)?")=='y') {
					madechoice = 1; u.martialstyle = MARTIALSTYLE_KARATE;
				} else if (yn("Switch to the 'kung fu' style (slightly improves your unarmed and kick damage and boosts unarmed to-hit, kick hits enemies more often, your weapons are less effective)?")=='y') {
					madechoice = 1; u.martialstyle = MARTIALSTYLE_KUNGFU;
				}
			}

			pline("Your new martial arts style is %s.", currentmartialstyle());

			break;
		}

		if (obj->oartifact == ART_MI_AKUS_NEEEEEE) {
			verbalize("Mi akus neeeeee!");
			if (!Teleport_control) HTeleport_control = 2;
			tele();
			break;
		}

		if (obj->oartifact == ART_WOE_AKUET_AAAAAAA) {
			if (u.ualign.record < 0) {
				if (rn2(2)) {
					verbalize("Woe akuet aaaaaa!");
					pline("Uh-oh, you said one 'a' too little...");
					badeffect();
				} else {
					verbalize("Woe akuet aaaaaaaa!");
					pline("Uh-oh, you said one 'a' too many...");
					badeffect();
				}
			} else {
				verbalize("Woe akuet aaaaaaa!");
				goodeffect();
			}
			break;
		}

		if (obj->oartifact == ART_NADJA_S_LONG_WALK) {
			incr_itimeout(&HFast, 100);
			You("feel faster.");
			break;
		}

		if (obj->oartifact == ART_WHAT_A_BEAUTIFUL_MORNING) {
			pline("The sun comes out!");
			u.currentweather = WEATHER_SUNNY;
			tell_main_weather();
			break;
		}

		if (obj->oartifact == ART_STABILIZER_DETONATION) {
			useupall(obj);
			pline("KAABLAMM!!! Your explosive boots detonate!");
			explode(u.ux, u.uy, ZT_SPELL(ZT_FIRE), rnd(u.ulevel * 2), 0, EXPL_FIERY);
			losehp(rnz(u.ulevel * 2), "exploding TNT boots", KILLED_BY); /* your fault for invoking them, so the rnz will stay --Amy */
			set_wounded_legs(LEFT_SIDE, HWounded_legs + 1000);
			set_wounded_legs(RIGHT_SIDE, HWounded_legs + 1000);
			break;
		}

		if (obj->oartifact == ART_REWIND_PEBBLE) {
			obj->invoketimer += rnz(10000);
			u.uhp = u.uhpmax;
			if (Upolyd) u.mh = u.mhmax;
			flags.botl = TRUE;
			use_temporary_tech(T_PHASE_DOOR);
			break;
		}

		if (obj->oartifact == ART_JESSICA_S_NUTSMASHERS) {
			use_temporary_tech(T_ASIAN_KICK);
			break;
		}

		if (obj->oartifact == ART_JASIEEN_S_MESSING) {
			if (flags.female) use_temporary_tech(T_EXTRA_LONG_SQUEAK);
			else {
				You_feel("healthy for the time being.");
				incr_itimeout(&HPoison_resistance, rnz(4000));
			}
			break;
		}

		if (obj->oartifact == ART_DICECARVED_SHALE_OF_IMPULS) {
			switch (rnd(6)) {
				case 1:
				default:
					tele();
					break;
				case 2:
					u.uhp = u.uhpmax;
					if (Upolyd) u.mh = u.mhmax;
					You_feel("restored to health!");
					flags.botl = TRUE;
					break;
				case 3:
					castspecificspell(SPE_TRACKER);
					break;
				case 4:
					(void) make_familiar((struct obj *)0, u.ux, u.uy, FALSE, FALSE);
					break;
				case 5:
					(void) makemon((struct permonst *)0, u.ux, u.uy, 0);
					break;
				case 6:
					castspecificspell(SPE_FIRE);
					break;
			}

			break;
		}

		if (obj->oartifact == ART_CATASTROPHE_SEED_OF_THE_AM) {
			switch (rnd(6)) {
				case 1:
				default:
					{
						register struct monst *nexusmon;
						for(nexusmon = fmon; nexusmon; nexusmon = nexusmon->nmon) {
							if (nexusmon) break;
						}

						if (!nexusmon) {
							pline("Apparently, the effect fizzled.");
							break;
						}

						You_hear("an explosion!");
						explode(nexusmon->mx, nexusmon->my, ZT_SPELL(ZT_FIRE), 5, SCROLL_CLASS, EXPL_FIERY);
					}

					break;
				case 2:
					castspecificspell(SPE_FIRE);
					break;
				case 3:
					u.ugold += rn1(500,500);
					pline(FunnyHallu ? "Bribe money! Yay!" : "Your budget is extended!");
					flags.botl = TRUE;
					break;
				case 4:
					(void) makemon((struct permonst *)0, u.ux, u.uy, MM_XFRENZIED);
					(void) makemon((struct permonst *)0, u.ux, u.uy, MM_XFRENZIED);
					(void) makemon((struct permonst *)0, u.ux, u.uy, MM_XFRENZIED);
					if (rn2(3)) (void) makemon((struct permonst *)0, u.ux, u.uy, MM_XFRENZIED);
					if (!rn2(4)) (void) makemon((struct permonst *)0, u.ux, u.uy, MM_XFRENZIED);
					break;
				case 5:
					pline((Role_if(PM_SAMURAI) || Role_if(PM_NINJA)) ? "Jikan ga teishi shimashita." : "Time has stopped.");
					TimeStopped += (1 + rnd(4));
					break;
				case 6:
					{
						register int ct = 0;
						register struct monst *mtmp;

						for(mtmp = fmon; mtmp; mtmp = mtmp->nmon) {
						    if (DEADMONSTER(mtmp)) continue;
						    if (distu(mtmp->mx,mtmp->my) > 100) continue;
						    if(cansee(mtmp->mx,mtmp->my)) {
							monflee(mtmp, rnd(10), FALSE, FALSE, FALSE);
							if(!mtmp->mtame) ct++;	/* pets don't laugh at you */
						    }
						}
						if(!ct)
						      You_hear("maniacal laughter in the distance.");
						else 
							You_hear("maniacal laughter close by.");

					}
					break;

			}
			break;
		}

		if (obj->oartifact == ART_YOUR_BLACK_HAND) {
			use_temporary_tech(T_DRAINING_PUNCH);
			break;
		}

		if (obj->oartifact == ART_PEARL_OF_SERENE_BEAUTY) {
			use_temporary_tech(T_PACIFY);
			break;
		}

		if (obj->oartifact == ART_MERCYSHARD) {
			use_temporary_tech(T_PACIFY);
			break;
		}

		if (obj->oartifact == ART_IT_S_HER_DISEASE) {
			use_temporary_tech(T_SHOPPING_QUEEN);
			break;
		}

		if (obj->oartifact == ART_TOPAZ_OF_LINGERING_WARMTH) {
			You_feel("a soothing warmth.");
			make_frozen(0L,TRUE);
			u.inertia = 0;
			break;
		}

		if (obj->oartifact == ART_ROSE_QUARTZ_OF_TENDER_BOND) {
			use_temporary_tech(T_PRIMAL_ROAR);
			break;
		}

		if (obj->oartifact == ART_UE___UE___UE) {
			use_temporary_tech(T_TIME_STOP);
			break;
		}

		if (obj->oartifact == ART_DIAMOND_OF_POISED_RADIANCE) {
			u.metalguard = TRUE;
			You("activated your metal guard!");
			break;
		}

		if (obj->oartifact == ART_FULL_VOLUME___) {
			u.boosttimer += rn1(100,100);
			You("gain massive power.");
			break;
		}

		if (obj->oartifact == ART_GONNA_KICK_YOUR_ASS) {
			randommartialstyle();
			break;
		}

		if (obj->oartifact == ART_CASHAGO) {
			u.ugold += rnz(100);
			pline(FunnyHallu ? "Bribe money! Yay!" : "Your budget is extended!");
			flags.botl = TRUE;
			break;
		}

		if (obj->oartifact == ART_BLUEDAYPAPER_BECOMES_SHITT) {
			change_luck(1);
			You_feel("lucky.");
			break;
		}

		if (obj->oartifact == ART_GOLD_FOR_EVERYONE) {
			do_vanquished('y', FALSE, FALSE, TRUE);
			break;
		}

		if (obj->oartifact == ART_US_STAYS_NO_SELECTION) {
			polyself(FALSE);
			break;
		}

		if (obj->oartifact == ART_TEASELING_) {
			tech_metronome();
			break;
		}

		if (obj->oartifact == ART_HUGKICK) {

			if (obj->spe < 0) {
				pline("%s", nothing_happens);
				if (FailureEffects || u.uprops[FAILURE_EFFECTS].extrinsic || have_failurestone()) {
					pline("Oh wait, actually something bad happens...");
					badeffect();
				}
				break;
			}
			obj->spe = -1;

			register struct obj *hugboots;
			hugboots = mksobj(find_appearance_armor(APP_HUGGING_BOOTS), TRUE, FALSE, FALSE);

			if (hugboots) {
				(void) pickup_object(hugboots, hugboots->quan, TRUE, TRUE);

				if (is_boots(hugboots)) {
					if (uarmf) remove_worn_item(uarmf, TRUE);
					setworn(hugboots, W_ARMF);
					Boots_on();
					if (hugboots) {
						curse(hugboots);
						hugboots->hvycurse = TRUE;
					}
				} else {
					impossible("hugkick made non-boot item");
					return 1;
				}
			}

			break;
		}

		if (obj->oartifact == ART_DECOUD_IT) {
			useupall(obj);
			give_code_number();
			break;
		}

		if (obj->oartifact == ART_RARITYPROGRAM) {
			useupall(obj);
			You("feel very skillful, and gain an extra skill slot!");
			u.weapon_slots++;
			break;
		}

		if (obj->oartifact == ART_NASTY_LAD) {

			u.youaredead = 1;
			You("die.");

			killer = "performing genital surgery";
			killer_format = KILLED_BY;
			done(DIED);
			u.youaredead = 0;

			if (flags.female) u.genitalhealth_f = 100;
			else u.genitalhealth_m = 100;
			Your("%s is healed!", flags.female ? "genital area" : "foreskin");

			break;
		}

		if (obj->oartifact == ART_PARASITIC_GROWTH) {
			useupall(obj);
			FastMetabolismEffect += rnz(50000);

			if (P_MAX_SKILL(P_SYMBIOSIS) == P_ISRESTRICTED) {
				unrestrict_weapon_skill(P_SYMBIOSIS);
				pline("You can now learn the symbiosis skill!");
			} else if (P_MAX_SKILL(P_SYMBIOSIS) == P_UNSKILLED) {
				unrestrict_weapon_skill(P_SYMBIOSIS);
				pline("You can now learn the symbiosis skill!");
				P_MAX_SKILL(P_SYMBIOSIS) = P_BASIC;
			} else if (P_MAX_SKILL(P_SYMBIOSIS) == P_BASIC) {
				P_MAX_SKILL(P_SYMBIOSIS) = P_SKILLED;
				pline("You can now become skilled in symbiosis!");
			} else if (P_MAX_SKILL(P_SYMBIOSIS) == P_SKILLED) {
				P_MAX_SKILL(P_SYMBIOSIS) = P_EXPERT;
				pline("You can now become expert in symbiosis!");
			} else if (P_MAX_SKILL(P_SYMBIOSIS) == P_EXPERT) {
				P_MAX_SKILL(P_SYMBIOSIS) = P_MASTER;
				pline("You can now become master in symbiosis!");
			} else if (P_MAX_SKILL(P_SYMBIOSIS) == P_MASTER) {
				P_MAX_SKILL(P_SYMBIOSIS) = P_GRAND_MASTER;
				pline("You can now become grand master in symbiosis!");
			} else if (P_MAX_SKILL(P_SYMBIOSIS) == P_GRAND_MASTER) {
				P_MAX_SKILL(P_SYMBIOSIS) = P_SUPREME_MASTER;
				pline("You can now become supreme master in symbiosis!");
			} else pline("Sadly your knowledge of the symbiosis skill is already maxed.");

			break;
		}

		if (obj->oartifact == ART_CURVEDRATCH) {
			register struct obj *radcig;
			radcig = mksobj(rnd_class(SCIMITAR, HIGH_ELVEN_WARSWORD), TRUE, FALSE, FALSE);
			if (radcig) {
				(void) pickup_object(radcig, radcig->quan, TRUE, TRUE);

				if (uwep) setnotworn(uwep);
				if (bimanual(radcig)) {
					if (uswapwep) uswapwepgone();
					if (uarms) remove_worn_item(uarms, TRUE);
				}
				if (!uwep) setuwep(radcig, FALSE, TRUE);
				if (radcig) curse(radcig);
				pline("You're suddenly wielding a scimitar!");
			}

			break;
		}

		if (obj->oartifact == ART_JAN_S_GRUMBLEBUMBLE) {
			if (uwep && (uwep == obj)) {
				setnotworn(uwep);
				pline("You're not wielding the stone anymore.");
			} else {
				pline("%s", nothing_happens);
				if (FailureEffects || u.uprops[FAILURE_EFFECTS].extrinsic || have_failurestone()) {
					pline("Oh wait, actually something bad happens...");
					badeffect();
				}
			}
			break;
		}

		if (obj->oartifact == ART_CLIMXIAN_WORSHIP) {
			if (u.ragnaroktimer) {
				pline("Hmm, that didn't do anything.");
				break;
			}

			u.ragnaroktimer = rnz(100000);

			if (P_MAX_SKILL(P_GUN_CONTROL) == P_ISRESTRICTED) {
				unrestrict_weapon_skill(P_GUN_CONTROL);
				pline("You can now learn the gun control skill!");
			} else if (P_MAX_SKILL(P_GUN_CONTROL) == P_UNSKILLED) {
				unrestrict_weapon_skill(P_GUN_CONTROL);
				pline("You can now learn the gun control skill!");
				P_MAX_SKILL(P_GUN_CONTROL) = P_BASIC;
			} else if (P_MAX_SKILL(P_GUN_CONTROL) == P_BASIC) {
				P_MAX_SKILL(P_GUN_CONTROL) = P_SKILLED;
				pline("You can now become skilled in gun control!");
			} else if (P_MAX_SKILL(P_GUN_CONTROL) == P_SKILLED) {
				P_MAX_SKILL(P_GUN_CONTROL) = P_EXPERT;
				pline("You can now become expert in gun control!");
			} else if (P_MAX_SKILL(P_GUN_CONTROL) == P_EXPERT) {
				P_MAX_SKILL(P_GUN_CONTROL) = P_MASTER;
				pline("You can now become master in gun control!");
			} else if (P_MAX_SKILL(P_GUN_CONTROL) == P_MASTER) {
				P_MAX_SKILL(P_GUN_CONTROL) = P_GRAND_MASTER;
				pline("You can now become grand master in gun control!");
			} else if (P_MAX_SKILL(P_GUN_CONTROL) == P_GRAND_MASTER) {
				P_MAX_SKILL(P_GUN_CONTROL) = P_SUPREME_MASTER;
				pline("You can now become supreme master in gun control!");
			} else {
				pline("Sadly your gun control skill is already maxxed.");
			}

			break;
		}

		if (obj->oartifact == ART_GORTHRAK_S_SHACKLEBANE) {
			if (Punished) {
				unpunish();
			}
			break;
		}

		if (obj->oartifact == ART_TILL_S_EXCEPTION) {

			register struct monst *mtmp;

			You("briefly take off your glasses and glare at everyone nearby!"); /* but you don't actually unwear them --Amy */

			for(mtmp = fmon; mtmp; mtmp = mtmp->nmon) {
			    if (DEADMONSTER(mtmp)) continue;
			    if (distu(mtmp->mx,mtmp->my) > 100) continue;
			    if(cansee(mtmp->mx,mtmp->my)) {
				    if (!resist(mtmp, SCROLL_CLASS, 0, NOTELL))
					monflee(mtmp, rnd(25), FALSE, FALSE, FALSE);
			    }
			}

			break;
		}

		if (obj->oartifact == ART_NAMED_NUKA_COLA) {

			if (u.uhunger > 2500) {
				pline("Well, you're pretty full already.");
				break;
			}
			u.uhunger = 2500;
			flags.botl = TRUE;

			pline_The("bottle of Nuka Cola is named %s today!", feminismtrapname(u.nukafemeffect) );

			break;
		}

		if (obj->oartifact == ART_ELLA_S_VENGEANCE) {

			if (levl[u.ux][u.uy].typ != ROOM && levl[u.ux][u.uy].typ != CORR) {
				You_feel("claustrophobic!");
				break;
			}

			curse(obj);
			obj->hvycurse = obj->prmcurse = obj->stckcurse = TRUE;
			if (obj->bbrcurse) {
				if (obj->evilcurse) obj->morgcurse = TRUE;
				else obj->evilcurse = TRUE;
			}
			obj->bbrcurse = TRUE;
			pline("A terrible black aura surrounds your sandals.");

			if (rn2(2)) {
				pline("Suddenly a pentagram is inscribed on the floor!");
				if (FunnyHallu) pline("USEITUSEITUSEITUSEITUSEIT!"); /* thanks Antichthon :D */
				levl[u.ux][u.uy].typ = PENTAGRAM;
			} else {
				pline("You build a throne.");
				levl[u.ux][u.uy].typ = THRONE;
			}

			break;
		}

		if (obj->oartifact == ART_SAPPHIRE_OF_CLEAR_THOUGHTS) {
			Your("mind feels sound and hale again!");
			make_confused(0L,TRUE);
			reducesanity(rnz(100));
			if (u.usanity < 0) u.usanity = 0;
			break;
		}

		if (obj->oartifact == ART_WORLDHEART_FRAGMENT_OF_RAG) {
			obj->invoketimer += rnz(10000);
			ragnarok(TRUE);
			if (evilfriday) evilragnarok(TRUE,level_difficulty());
			u.currentweather = WEATHER_ECLIPSE;
			tell_main_weather();
			u.boosttimer += 500;
			You("gain massive power.");
			incr_itimeout(&HDeath_resistance, rnz(2000));
			You("no longer fear death.");
			break;
		}

		if (obj->oartifact == ART_STONE_OF_BORROWED_TIME) {

			int inertiatimer = rnz(50);

		      u_slow_down();
			u.uprops[DEAC_FAST].intrinsic += inertiatimer;
			pline(u.inertia ? "You feel even slower." : "You slow down to a crawl.");
			u.inertia += inertiatimer;

			register struct monst *frostmon, *nxtmon;

			for(frostmon = fmon; frostmon; frostmon = nxtmon) {
			    nxtmon = frostmon->nmon; /* trap might kill mon */
			    if (DEADMONSTER(frostmon)) continue;
			    mon_adjust_speed(frostmon, 2, (struct obj *)0);
			}

			struct monst *mtmp3;
			int k, l;
			for (k = -3; k <= 3; k++) for(l = -3; l <= 3; l++) {
				if (!isok(u.ux + k, u.uy + l)) continue;

				if ( (mtmp3 = m_at(u.ux + k, u.uy + l)) != 0) {

					if (mtmp3->mpeaceful && !mtmp3->mtame) {
						pline("%s gets angry.", Monnam(mtmp3) );
						mtmp3->mpeaceful = 0; /* monster becomes hostile */
					}

					if (canseemon(mtmp3) ) {
						pline("%s is paralyzed!", Monnam(mtmp3) );
					}
					if (!(dmgtype(mtmp3->data, AD_PLYS))) {
						mtmp3->mcanmove = 0;
						mtmp3->mfrozen = 10;
						mtmp3->mstrategy &= ~STRAT_WAITFORU;
					}

				}
			}

			break;
		}

		if (obj->oartifact == ART_SOULGLASS_FRAGMENT_OF_ITHR) {
			u.tempithranel = 15;
			You("gain massive power, but beware the price you'll have to pay...");
			break;
		}

		if (obj->oartifact == ART_RUNEBOUND_CATACLYSM_PEBBLE) {
			Deafness += rnz(2000);
			flags.soundok = 0;
			make_blinded(Blinded+rnz(2000),FALSE);
			set_itimeout(&HeavyBlind, Blinded);
			u.uprops[DEAC_FIRE_RES].intrinsic += rnz(2000);
			u.uprops[DEAC_COLD_RES].intrinsic += rnz(2000);

			pline("Kaboooooooom!");

			int i, j, bd = 3;
			struct monst *mtmp;

			for(i = -bd; i <= bd; i++) for(j = -bd; j <= bd; j++) {
				if (!isok(u.ux + i, u.uy + j)) continue;
				if ((mtmp = m_at(u.ux + i, u.uy + j)) != 0) {
					mtmp->mhp -= rnz(75);
					pline("%s is hit by the explosion!", Monnam(mtmp));
					if (mtmp->mhp <= 0) {
						pline("%s is killed!", Monnam(mtmp));
						xkilled(mtmp, 0);
					} else wakeup(mtmp); /* monster becomes hostile */
				}
			}

			break;
		}

		if (obj->oartifact == ART_CATASTROPHE_PRISM) {
			ReallyBadTrapEffect += rnz(2000);
			incr_itimeout(&HMagicFindBonus, rnz(500));
			incr_itimeout(&HSpellboost, rnz(500));
			u.temptohitmeleed20 += rnz(500);
			You("feel that the RNG is helping you.");
			break;
		}

		if (obj->oartifact == ART_WITCHSTONE_OF_MORIENNA) {

			struct obj *morienobj;
			int curseattempts = 500;
morienagain:

			if (!rn2(10)) {
				switch (rnd(5)) {
					case 1:
						morienobj = uleft;
						break;
					case 2:
						morienobj = uright;
						break;
					case 3:
						morienobj = uamul;
						break;
					case 4:
						morienobj = ublindf;
						break;
					case 5:
						morienobj = uimplant;
						break;
				}
			} else if (!rn2(4)) {
				morienobj = uwep;
			} else {
				morienobj = some_armor(&youmonst);
			}

			if (curseattempts > 0) {
				curseattempts--;

				if (!morienobj) goto morienagain;
				if (morienobj && (morienobj->prmcurse)) goto morienagain;

				if (morienobj) {
					curse(morienobj);
					morienobj->hvycurse = morienobj->prmcurse = TRUE;
				}
			} else {
				if (!obj->morgcurse) {
					curse(obj);
					obj->hvycurse = obj->prmcurse = obj->morgcurse = obj->stckcurse = TRUE;
				} else {
					u.usanity += 50000;
				}
			}
			pline("The stone radiates dark light...");

			You_feel("revitalized.");
			if (Stoned) fix_petrification();
			if (Slimed) {
				pline("The slime disappears.");
				Slimed = 0;
			}
			make_sick(0L, (char *) 0, FALSE, SICK_ALL);
			make_blinded(0L,FALSE);
			make_stunned(0L,TRUE);
			make_confused(0L,TRUE);
			(void) make_hallucinated(0L,FALSE,0L);
			make_numbed(0L,TRUE);
			make_feared(0L,TRUE);
			make_frozen(0L,TRUE);
			make_burned(0L,TRUE);
			make_dimmed(0L,TRUE);
			Glib = 0;

			reducesanity(rnz(250));
			decontaminate(rnz(500));

			break;
		}

		if (obj->oartifact == ART_OBLATION_STONE_OF_THE_CRIM) {
			u.uhpmax *= 3;
			u.uhpmax /= 4;
			if (u.uhpmax < 1) u.uhpmax = 1;
			if (u.uhp > u.uhpmax) u.uhp = u.uhpmax;
			if (Upolyd) {
				u.mhmax *= 3;
				u.mhmax /= 4;
				if (u.mhmax < 1) u.mhmax = 1;
				if (u.mh > u.mhmax) u.mh = u.mhmax;
			}
			flags.botl = TRUE;
			You("sacrifice some of your %s...", body_part(BLOOD));

			u.aggravation = 1;
			u.heavyaggravation = 1;
			reset_rndmonst(NON_PM);

			register struct monst *oblationghost;

			pline("Powerful ghosts appear to help you out in battle!");

			oblationghost = makemon(mkclass(S_GHOST,0), u.ux, u.uy, MM_NOSPECIALS);
			if (oblationghost) tamedog(oblationghost, (struct obj *) 0, FALSE);

			oblationghost = makemon(mkclass(S_GHOST,0), u.ux, u.uy, MM_NOSPECIALS);
			if (oblationghost) tamedog(oblationghost, (struct obj *) 0, FALSE);

			oblationghost = makemon(mkclass(S_GHOST,0), u.ux, u.uy, MM_NOSPECIALS);
			if (oblationghost) tamedog(oblationghost, (struct obj *) 0, FALSE);

			oblationghost = makemon(mkclass(S_GHOST,0), u.ux, u.uy, MM_NOSPECIALS);
			if (oblationghost) tamedog(oblationghost, (struct obj *) 0, FALSE);

			u.aggravation = 0;
			u.heavyaggravation = 0;

			break;
		}

		if (obj->oartifact == ART_STONE_OF_THE_FINAL_MERCY) {

			struct monst *finalmon;

			obj->invoketimer += rnz(10000);

			if (!u.finalmercy1) {
				u.finalmercy1 = 1;
				You("can no longer land critical hits. Ever.");
			} else if (u.finalmercy2 < 20) {
				u.finalmercy2++;
				You("feel permanently unlucky.");
			} else {
				u.usanity += rnz(50000);
				u.contamination += rnz(5000);
				You_feel("contaminated, and your mind is throbbing...");
			}

		    	if (!getdir((char *)0)) {
				pline("Bruh, why on earth didn't you specify a direction??? Now you wasted the effect entirely!");
				break;
			}
			if (!u.dx && !u.dy) {
				pline("Are you completely mad? Oh well, you wasted the effect. Well done.");
				break;
			}
			if (!isok(u.ux + u.dx, u.uy + u.dy)) {
				pline("Why did you waste the effect on an invalid target location? Some genius you are!");
				break;
			}
			finalmon = m_at(u.ux + u.dx, u.uy + u.dy);
			if (!finalmon) {
				pline("That was a waste, man. The target square didn't contain a monster!");
				break;
			} else {
				if (!(finalmon->data->geno & G_UNIQ)) {
					xkilled(finalmon, 0);
				} else {
					pline("Why are you so super weird and try to use that on a boss monster? Now it failed and you wasted the effect!");
				}
			}

			break;
		}

		if (obj->oartifact == ART_HEARTSTONE_OF_VHALZOR_THE_) {

			u.uhpmax *= 9;
			u.uhpmax /= 10;
			if (u.uhpmax < 1) u.uhpmax = 1;
			if (u.uhp > u.uhpmax) u.uhp = u.uhpmax;
			if (Upolyd) {
				u.mhmax *= 9;
				u.mhmax /= 10;
				if (u.mhmax < 1) u.mhmax = 1;
				if (u.mh > u.mhmax) u.mh = u.mhmax;
			}
			flags.botl = TRUE;
			You("sacrifice some of your %s...", body_part(BLOOD));

			makemon(mkclass(S_DEMON,0), 0, 0, MM_ANGRY);

			You_feel("healthier!");
			u.uhp = u.uhpmax;
			if (Upolyd) u.mh = u.mhmax;

			You_feel("revitalized.");
			if (Stoned) fix_petrification();
			if (Slimed) {
				pline("The slime disappears.");
				Slimed = 0;
			}
			make_sick(0L, (char *) 0, FALSE, SICK_ALL);
			make_blinded(0L,FALSE);
			make_stunned(0L,TRUE);
			make_confused(0L,TRUE);
			(void) make_hallucinated(0L,FALSE,0L);
			make_numbed(0L,TRUE);
			make_feared(0L,TRUE);
			make_frozen(0L,TRUE);
			make_burned(0L,TRUE);
			make_dimmed(0L,TRUE);
			Glib = 0;

			break;
		}

		if (obj->oartifact == ART_NIGHTCORE_OF_THE_ABYSSAL_P) {

			struct monst *finalmon;

			obj->invoketimer += rnz(10000);

		    	if (!getdir((char *)0)) {
				pline("Bruh, why on earth didn't you specify a direction??? Now you wasted the effect entirely!");
				break;
			}
			if (!u.dx && !u.dy) {
				pline("Are you completely mad? Oh well, you wasted the effect. Well done.");
				break;
			}
			if (!isok(u.ux + u.dx, u.uy + u.dy)) {
				pline("Why did you waste the effect on an invalid target location? Some genius you are!");
				break;
			}
			finalmon = m_at(u.ux + u.dx, u.uy + u.dy);
			if (!finalmon) {
				pline("That was a waste, man. The target square didn't contain a monster!");
				break;
			} else {

				if (finalmon->m_lev < 49) {
					finalmon->m_lev += 10;
					if (finalmon->m_lev > 49) finalmon->m_lev = 49;
				}
				if (finalmon->mhpmax < 10000) finalmon->mhpmax += 100;
				finalmon->mtame = finalmon->mpeaceful = FALSE;
				finalmon->mfrenzied = TRUE;
				mon_adjust_speed(finalmon, 2, (struct obj *)0);
				finalmon->egotype_amberite = TRUE;

				u_teleport_monD(finalmon, TRUE);
			}


			break;
		}

		if (obj->oartifact == ART_SHARD_OF_THE_ECLIPSE_RITE) {
			u.tempeclipseritegd += 20;
			You("feel super-powerful!");
			break;
		}

		if (obj->oartifact == ART_GLOAMHEART_OF_THE_VEILED_Q) {

			u.gloamheartuses++;

			int k, l;
			struct monst *mtmp3;
			pline("You try to pacify monsters!");

			for (k = -4; k <= 4; k++) for(l = -4; l <= 4; l++) {
				if (!isok(u.ux + k, u.uy + l)) continue;
				if ( ((mtmp3 = m_at(u.ux + k, u.uy + l)) != 0) && !is_infrastructure_monster(mtmp3) && mtmp3->mfrenzied == 0 && mtmp3->mtame == 0 && mtmp3->isminion == 0 && mtmp3->isgyp == 0
				&& mtmp3->mnum != quest_info(MS_NEMESIS) && !(mtmp3->data->geno & G_UNIQ) )

				{

					if (!resist(mtmp3, RING_CLASS, 0, NOTELL)) {
						pline("%s is successfully pacified!", mon_nam(mtmp3));
						mtmp3->mpeaceful = TRUE;
					} else {
						pline("%s resists the pacifying attempt!", mon_nam(mtmp3));
					}

				} /* monster is catchable loop */

			} /* for loop */

			break;
		}

		if (obj->oartifact == ART_FLAMMATO_DAEDRA_AUTOMATOSU) {
			castspecificspell(SPE_FIRE_GOLEM);
			break;
		}

		if (obj->oartifact == ART_AMETHYST_OF_FAINT_PREMONIT) {
			castspecificspell(SPE_DETECT_UNSEEN);
			break;
		}

		if (obj->oartifact == ART_ONYX_OF_VEILED_GRACE) {
			castspecificspell(SPE_INVISIBILITY);
			break;
		}

		if (obj->oartifact == ART_RUBY_OF_GENTLE_EMBERS) {
			castspecificspell(SPE_FIRE);
			break;
		}

		if (obj->oartifact == ART_FIBREFIX) {
			heal_legs();
			break;
		}

		if (obj->oartifact == ART_LENNY_S_MUSIC_MAKER) {
			objects[obj->otyp].oc_material = rn2(LASTMATERIAL + 1); /* allow every material, including 0 (mysterious) */
			pline_The("guitar's material has changed.");
			break;
		}

		if (obj->oartifact == ART_SABRINA_S_UTILITY_GLOVES) {
			register struct obj *sabrinaitem;

			if (CannotSelectItemsInPrompts) break;

			pline("You may repair a damaged item.");
repairitemchoiceSAB:
			sabrinaitem = getobj(allnoncount, "magically repair");
			if (!sabrinaitem) {
				if (yn("Really exit with no object selected?") == 'y')
					pline("You just wasted the opportunity to repair your items.");
				else goto repairitemchoiceSAB;
				pline("A feeling of loss comes over you.");
				break;
			}
			if (sabrinaitem && stack_too_big(sabrinaitem)) {
				pline("The stack was too big and therefore didn't get repaired!");
			} else if (sabrinaitem && greatest_erosion(sabrinaitem) > 0) {
				if (!Blind) {
					pline("Your %s looks better!",xname(sabrinaitem));
				}
				if (sabrinaitem->oeroded > 0) sabrinaitem->oeroded--;
				if (sabrinaitem->oeroded2 > 0) sabrinaitem->oeroded2--;
				if (sabrinaitem && objects[(sabrinaitem)->otyp].oc_material == MT_CELESTIUM && !stack_too_big(sabrinaitem)) {
					if (!sabrinaitem->cursed) bless(sabrinaitem);
					else uncurse(sabrinaitem, FALSE);
				}

			} else pline("Your %s is still as undamaged as ever.",xname(sabrinaitem));

			break;
		}

		if (obj->oartifact == ART_AVELINE_S_ROBE_OF_THE_FIRS) {

			You_feel("restored to health!");
			u.uhp = u.uhpmax;
			if (Upolyd) u.mh = u.mhmax;
			flags.botl = TRUE;

			buzz(21, 10, u.ux, u.uy, -1, 0);
			buzz(21, 10, u.ux, u.uy, 1, 0);
			buzz(21, 10, u.ux, u.uy, -1, 1);
			buzz(21, 10, u.ux, u.uy, 1, 1);
			buzz(21, 10, u.ux, u.uy, 0, 1);
			buzz(21, 10, u.ux, u.uy, -1, -1);
			buzz(21, 10, u.ux, u.uy, 1, -1);
			buzz(21, 10, u.ux, u.uy, 0, -1);

			break;
		}

		if (obj->oartifact == ART_LIVE_LONG__IF_YOU_CAN) {
			use_temporary_tech(T_TELEKINESIS);

			if (powerfulimplants()) {
				register struct obj *otmp3;

				if (CannotSelectItemsInPrompts) break;
				pline("Select an item to charge.");
chargingchoiceTT:
				otmp3 = getobj(allnoncount, "charge");
				if (!otmp3) {
					if (yn("Really exit with no object selected?") == 'y')
						pline("You just wasted the opportunity to charge your items.");
					else goto chargingchoiceTT;
					break;
				}

				recharge(otmp3, 0);
			}

			break;
		}

		if (obj->oartifact == ART_ROBE_OF_ELARION__THE_DREAM) {

			if (!rn2(3)) {
				u.aggravation = 1;
				u.heavyaggravation = 1;

				(void) makemon(mkclass(S_GHOST,0), 0, 0, NO_MM_FLAGS);

				u.aggravation = 0;
				u.heavyaggravation = 0;
			}

			incr_itimeout(&Invulnerable, 5);
			You_feel(FunnyHallu ? "like a super-duper hero!" : "invulnerable!");

			break;
		}

		if (obj->oartifact == ART_LIORA_S_BOOTS_OF_MIRAGE_ST) {
			tele();
			break;
		}

		if (obj->oartifact == ART_LYCIA_S_WUSH) {
			if (!obj->cursed) bless(obj);
			else uncurse(obj, TRUE);
			Your("cloak is surrounded by a bright aura!");
			break;
		}

		if (obj->oartifact == ART_LAST_THING_WE_NEED) {
			int maderoomX = 0;

			do_clear_areaX(u.ux, u.uy, 1, terraincleanupY, (void *)&maderoomX);

			if (maderoomX) pline("Some annoying terrain was cleaned up!");
			else pline("There was nothing to clean up...");

			break;
		}

		if (obj->oartifact == ART_NADIA_S_GLOVES_OF_SHIFTING) {

			register struct obj *objX;

			if (u.uhpmax < 2) break;
			if (Upolyd && u.mhmax < 2) break;

			u.uhpmax--;
			if (u.uhp > u.uhpmax) u.uhp = u.uhpmax;

			if (Upolyd) {
				u.mhmax--;
				if (u.mh > u.mhmax) u.mh = u.mhmax;
			}

			flags.botl = TRUE;

			You_feel("like someone is helping you!");
			if (PlayerHearsSoundEffects) pline(issoviet ? "Ba, tip bloka l'da budet proklinat' svoye der'mo snova tak ili inache." : "Daedeldaedimm!");

			for(objX = invent; objX ; objX = objX->nobj) {

				long wornmask;
				if (objX->oclass == COIN_CLASS) continue;
				wornmask = (objX->owornmask & ~(W_BALL|W_ART|W_ARTI));
				if (wornmask) {
				    /* handle a couple of special cases; we don't
				       allow auxiliary weapon slots to be used to
				       artificially increase number of worn items */
				    if (objX == uswapwep) {
					if (!u.twoweap) wornmask = 0L;
				    } else if (objX == uquiver) {
					if (objX->oclass == WEAPON_CLASS) {
					    /* mergeable weapon test covers ammo,
					       missiles, spears, daggers & knives */
					    if (!objects[objX->otyp].oc_merge) 
						wornmask = 0L;
					} else if (objX->oclass == GEM_CLASS) {
					    /* possibly ought to check whether
					       alternate weapon is a sling... */
					    if (!uslinging()) wornmask = 0L;
					} else {
					    /* weptools don't merge and aren't
					       reasonable quivered weapons */
					    wornmask = 0L;
					}
				    }
				}

				if ( (!rn2(5) || wornmask) && objX->cursed && !stack_too_big(objX)) {
					uncurse(objX, FALSE);
				}
			}

			break;
		}

		if (obj->oartifact == ART_BEATRIX_S_SHADOWGRASP) {

			if (u.ualign.type == A_CHAOTIC) {
				phase_door(0);
			} else {
				make_confused(HConfusion + rnz(20), FALSE);
				You_feel("confused!");
			}

			break;
		}

		if (obj->oartifact == ART_RENEE_S_FEATHERED_HOOD) {

			incr_itimeout(&HLevitation, 200);
			HLevitation |= I_SPECIAL;
			flags.botl = TRUE;

			You("float into the air!");

			break;
		}

		if (obj->oartifact == ART_FREDERIK_S_COMBAT_HELMET) {
			if (FunnyHallu)
				You_feel("like a tough motherfucker!");
			else
				You("are resistant to normal damage.");
			incr_itimeout(&HHalf_physical_damage, 100);

			break;
		}

		if (obj->oartifact == ART_HENRIETTA_S_BOMB_SUIT) {
			if (!(uarmf && uarmf->otyp == HENRIETTA_COMBAT_BOOTS)) break;

			register struct obj *prcstone;
findmorestones:
			prcstone = carrying(ROCK);
			if (prcstone) {
				u.henriettahydracount += prcstone->quan;
				useupall(prcstone);

				goto findmorestones;
			}
			if (u.henriettahydracount > 2499) {
				u.henriettahydracount -= 2500;

				register struct monst *hydramon;
				hydramon = makemon(&mons[PM_HYDRA], u.ux, u.uy, 0);
				if (hydramon) {
					tamedog(hydramon, (struct obj *) 0, FALSE);
					You("built a hydra!");
				}
			}

			break;
		}

		if (obj->oartifact == ART_CURSED_APACHE) {
			if (!(uarmf && uarmf->otyp == HENRIETTA_COMBAT_BOOTS)) break;

			register struct obj *prcstone;
findmorestonesX:
			prcstone = carrying(ROCK);
			if (prcstone) {
				u.henriettahydracount += prcstone->quan;
				useupall(prcstone);

				goto findmorestonesX;
			}
			if (u.henriettahydracount > 1999) {
				u.henriettahydracount -= 2000;

				register struct monst *hydramon;
				hydramon = makemon(&mons[PM_HYDRA], u.ux, u.uy, 0);
				if (hydramon) {
					tamedog(hydramon, (struct obj *) 0, FALSE);
					You("built a hydra!");
				}
			}

			break;
		}

		if (obj->oartifact == ART_KING_SAYS_WHERE_IT_GOES) {
			object_detect((struct obj *)0, 0, FALSE);
			break;
		}

		if (obj->oartifact == ART_EARRING_STOLEN) {
			u.uprops[DEAC_POLYMORPH_CONTROL].intrinsic += 10000;
			pline("You are prevented from having polymorph control!");
			object_detect((struct obj *)0, 0, FALSE);
			break;
		}

		if (obj->oartifact == ART_END_OF_LIST) {
			pline("A voice echoes:");
			verbalize("By thy Imperious order, %s...", flags.female ? "Dame" : "Sire");
			do_genocide(5);	/* REALLY|ONTHRONE, see do_genocide() */
			break;
		}

		if (obj->oartifact == ART_UP_UP_UP_AD_NAUSEAM) {
			if (obj->spe < 25) {
				obj->spe++;
				Your("gloves gain a point of enchantment!");
			} else pline("Sadly, your gloves cannot be enchanted further.");
			break;
		}

		if ((obj->oartifact == ART_BRAVO_HELMET) || (obj->oartifact == ART_FLORICE_S_PEACE_POWER)) {

			int k, l;
			struct monst *mtmp3;
			pline("You try to pacify monsters!");

			 for (k = -1; k <= 1; k++) for(l = -1; l <= 1; l++) {
				if (!isok(u.ux + k, u.uy + l)) continue;
				if ( ((mtmp3 = m_at(u.ux + k, u.uy + l)) != 0) && !is_infrastructure_monster(mtmp3) && mtmp3->mfrenzied == 0 && mtmp3->mtame == 0 && mtmp3->isminion == 0 && mtmp3->isgyp == 0
				&& mtmp3->mnum != quest_info(MS_NEMESIS) && !(mtmp3->data->geno & G_UNIQ) )

				{

					if (!resist(mtmp3, RING_CLASS, 0, NOTELL)) {
						pline("%s is successfully pacified!", mon_nam(mtmp3));
						mtmp3->mpeaceful = TRUE;
					} else {
						pline("%s resists the pacifying attempt!", mon_nam(mtmp3));
					}

				} /* monster is catchable loop */

			} /* for loop */

			break;
		}

		if (obj->oartifact == ART_EYESIGHT_OF_THE__E_) {
			if (powerfulimplants()) {
				if (level.flags.nommap) {
				    Your("mind is filled with crazy lines!");
				    if (FunnyHallu)
					pline("Wow!  Modern art.");
				    else
					Your("%s spins in bewilderment.", body_part(HEAD));
				    make_confused(HConfusion + rnd(30), FALSE);
				    if (!rn2(3)) badeffect();
				    break;
				}
				do_mapping();
			} else pline("Sadly, your current form doesn't allow you to tap into this artifact's power!");
			break;
		}

		if (obj->oartifact == ART_MINDFRAME_OF_NYSSARA_THE_T) {
			if (powerfulimplants()) {
				struct monst *mirrormon;

				mirrormon = makemon(&mons[urole.malenum], u.ux, u.uy, NO_MM_FLAGS);
				if (mirrormon) (void) tamedog(mirrormon, (struct obj *) 0, TRUE);
				You("summon a clone of yourself!");
			} else pline("Sadly, your current form doesn't allow you to tap into this artifact's power!");
			break;
		}

		if (obj->oartifact == ART_GIULY_AH) {
			if (powerfulimplants()) {
				use_temporary_tech(T_BLINK);
			} else pline("Sadly, your current form doesn't allow you to tap into this artifact's power!");
			break;
		}

		if (obj->oartifact == ART_PHOENIX_S_CLEAN_STREAK) {
			struct monst *mtmp3;
			int k, l;

			if (!powerfulimplants()) {
				for (k = -4; k <= 4; k++) for(l = -4; l <= 4; l++) {
					if (!isok(u.ux + k, u.uy + l)) continue;

					if ( (mtmp3 = m_at(u.ux + k, u.uy + l)) != 0) {

						if (!mtmp3->mpeaceful) {
							mtmp3->mhpmax -= 2;
							if (mtmp3->mhpmax < 1) mtmp3->mhpmax = 1;
							if (mtmp3->mhp > mtmp3->mhpmax) mtmp3->mhp = mtmp3->mhpmax;
						}
					}

				}
			} else {
				register struct monst *nexusmon, *nextmon;

				for(nexusmon = fmon; nexusmon; nexusmon = nextmon) {
					nextmon = nexusmon->nmon; /* trap might kill mon */
					if (DEADMONSTER(nexusmon)) continue;
					if (nexusmon->mpeaceful) continue;

					nexusmon->mhpmax -= 5;
					if (nexusmon->mhpmax < 1) nexusmon->mhpmax = 1;
					if (nexusmon->mhp > nexusmon->mhpmax) nexusmon->mhp = nexusmon->mhpmax;
				}
			}
			You("object to the presence of all those hostile creatures!");
		}

		if (obj->oartifact == ART_NOT_MUCH_BATTERY_REMAINING) {
			if (obj->recharged > 3) {
				pline_The("book has been recharged often enough already!");
				break;
			}
			obj->recharged++;
			obj->spe = 3;
			pline_The("book was recharged.");
			break;
		}

		if (obj->oartifact == ART_MARIAN_S_PURPLE_LIKENESS) {
			getdir(NULL);
			buzz(26,12,u.ux,u.uy,u.dx,u.dy); /* 26 = poison */

			if (powerfulimplants()) {
				buzz(26, 12, u.ux, u.uy, -1, 0);
				buzz(26, 12, u.ux, u.uy, 1, 0);
				buzz(26, 12, u.ux, u.uy, -1, 1);
				buzz(26, 12, u.ux, u.uy, 1, 1);
				buzz(26, 12, u.ux, u.uy, 0, 1);
				buzz(26, 12, u.ux, u.uy, -1, -1);
				buzz(26, 12, u.ux, u.uy, 1, -1);
				buzz(26, 12, u.ux, u.uy, 0, -1);
			}

			break;
		}

		if (obj->oartifact == ART_NOT_A_VERY_STRONG_POISON) {

			buzz(26, 6, u.ux, u.uy, -1, 0);
			buzz(26, 6, u.ux, u.uy, 1, 0);
			buzz(26, 6, u.ux, u.uy, -1, 1);
			buzz(26, 6, u.ux, u.uy, 1, 1);
			buzz(26, 6, u.ux, u.uy, 0, 1);
			buzz(26, 6, u.ux, u.uy, -1, -1);
			buzz(26, 6, u.ux, u.uy, 1, -1);
			buzz(26, 6, u.ux, u.uy, 0, -1);

			break;
		}

		if (obj->oartifact == ART_NINJUTSU) {
			u.martialstyle = MARTIALSTYLE_MARSHALARTS;
			You("changed your martial arts style to 'marshal arts'.");
			break;
		}

		if (obj->oartifact == ART_SIGRUN_S_WEDDING_SHOES) {
			u.martialstyle = MARTIALSTYLE_KARATE;
			You("changed your martial arts style to 'karate'.");
			break;
		}

		if (obj->oartifact == ART_CLASSRACE_INVITATION) {
			use_temporary_tech(T_MARATHON);
			break;
		}

		if (obj->oartifact == ART_SEXEHSQUIRT) {

			use_temporary_tech(T_MELTEE);

			break;
		}

		if (obj->oartifact == ART_ARABELLA_S_LEVERAGE) {

			use_temporary_tech(T_STAR_DIGGING);

			break;
		}

		if (obj->oartifact == ART_EMGESHOT) {

			use_temporary_tech(T_STAR_DIGGING);

			break;
		}

		if (obj->oartifact == ART_RUE_SCENT) {

			use_temporary_tech(T_INLAY_WARFARE);

			break;
		}

		if (obj->oartifact == ART_FOLLOWBSSSSS) {

			if (flags.female) {
				You_feel("kinda guilty...");
				rndcurse();
			}

			use_temporary_tech(T_MELTEE);

			break;
		}

		if (obj->oartifact == ART_MATTHIAS_S_GAUNTLETS_OF_FA) {
			use_temporary_tech(T_TURN_UNDEAD);
			break;
		}

		if (obj->oartifact == ART_LAMEZA_S_EQUALITY) {
			use_temporary_tech(T_EXTRA_LONG_SQUEAK);
			break;
		}

		if (obj->oartifact == ART_NALI_THE_BNALI) {
			use_temporary_tech(T_EVISCERATE);
			break;
		}

		if (obj->oartifact == ART_CLARA_S_WINDCLOAK) {
			use_temporary_tech(T_DASH);

			break;

		}

		if (obj->oartifact == ART_ROLAND_S_TEMPEST_CLOAK) {
			use_temporary_tech(T_CHAIN_THUNDERBOLT);

			break;

		}

		if (obj->oartifact == ART_BUGGEDNESS_OF_THE_COMPANY) {
			use_temporary_tech(T_BUGGARD);

			break;
		}

		if (obj->oartifact == ART_LUKE_S_GOOD_VOW) {
			use_temporary_tech(T_USE_THE_FORCE_LUKE);

			break;
		}

		if (obj->oartifact == ART_SING_AND_JULIETTA_S_JOINT_) {

			use_temporary_tech(T_GLOWHORN);

			break;
		}

		if (obj->oartifact == ART_SPINGERBLOEPP) {
			if (!(uball && (uball == obj)) ) {
				adjalign(-50);
				You("don't feel too good...");
				break;
			} else {
				long savewornmask;

				savewornmask = obj->owornmask;
				setworn((struct obj *)0, obj->owornmask);

				obj->otyp = randartball();
				obj->owt = weight(obj);

				setworn(obj, savewornmask);

				Your("ball morphs...");

				break;

			}
			break;
		}

		if (obj->oartifact == ART_PRICKENWICK) {

			int madepool = 0;

			if (!uball || (uball != obj)) {
				adjalign(-50);
				u.alignlim -= 10;
			}

			do_clear_areaX(u.ux, u.uy, 8, do_lockfloodP, (void *)&madepool);

			pline(FunnyHallu ? "It's getting a little bit tight in here!" : "Walls and obstacles shoot up from the ground!");

			if (uball && (uball == obj)) {
				int k, l;

				for (k = -1; k <= 1; k++) for(l = -1; l <= 1; l++) {
					if (!isok(u.ux + k, u.uy + l)) continue;
					if (k == 0 && l == 0) continue; /* don't place wall on your own position --Amy */

					if (isok(u.ux + k, u.uy + l) && ((levl[u.ux + k][u.uy + l].wall_info & W_NONDIGGABLE) == 0) && (levl[u.ux + k][u.uy + l].typ == ROOM || levl[u.ux + k][u.uy + l].typ == CORR) ) {

						levl[u.ux + k][u.uy + l].typ = STONE;
						blockorunblock_point(u.ux + k, u.uy + l);
						newsym(u.ux + k, u.uy + l);

					}

				}

			}

			break;
		}

		if (obj->oartifact == ART_CAMISHA_THE_INCONSPICUOUS) {
			incr_itimeout(&HFast, 500);
			You("feel faster.");
			break;
		}

		if (obj->oartifact == ART_ARABELLA_S_FEAR) {

			randomnastytrapeffect(rnz(10000), 1000); /* no message, and only a very vague hint in the item description --Amy */

			trap_detect((struct obj *)0);

			break;
		}

		if (obj->oartifact == ART_IRIS_S_SUPER_STEALTH) {

			register struct obj *melating;
			pline("You may change the material of an item to silver.");
melatechoice:
			melating = getobj(allowall, "change the material of");
			if(!melating) {
				if (yn("Really exit with no object selected?") == 'y') {
					pline("You just wasted the opportunity to change an item's material.");
				}
				else goto melatechoice;
			} else if ((melating->otyp == GOLD_PIECE) || (melating->otyp == STRANGE_OBJECT) || (melating->otyp == AMULET_OF_YENDOR) || (melating->otyp == CANDELABRUM_OF_INVOCATION) || (melating->otyp == BELL_OF_OPENING) || (melating->otyp == SPE_BOOK_OF_THE_DEAD) || (objects[melating->otyp].oc_prob < 1)) {
				pline("The material of that item cannot be changed!");
			} else if (melating) {

				curse(obj);
				obj->stckcurse = obj->hvycurse = obj->prmcurse = TRUE;
				if (!rn2(3)) obj->bbrcurse = TRUE;
				else if (!rn2(2)) obj->morgcurse = TRUE;
				else obj->evilcurse = TRUE;
				Your("gloves are surrounded by a terrible black aura...");

				objects[melating->otyp].oc_material = MT_SILVER;
				pline_The("target item is made of silver now.");
			}

			break;
		}

		if (obj->oartifact == ART_GEODENE_CAVE) {

			int i, j;
			for (i = -1; i <= 1; i++) for(j = -1; j <= 1; j++) {
				if (!isok(u.ux + i, u.uy + j)) continue;
				if (levl[u.ux + i][u.uy + j].typ == STALACTITE) {
					levl[u.ux + i][u.uy + j].typ = CORR;

					if (!rn2(3)) { /* 80% chance of glass, 20% of precious gems */
						if (rn2(5)) mksobj_at(rnd_class(JADE+1, LUCKSTONE-1), u.ux + i, u.uy + j, TRUE, FALSE, FALSE);
						else mksobj_at(rnd_class(DILITHIUM_CRYSTAL, JADE), u.ux + i, u.uy + j, TRUE, FALSE, FALSE);
						pline("A stalactite turns into gems!");

						if (practicantterror && !u.pract_oremining) {
							pline("%s booms: 'Didn't you hear? Mining my ore is forbidden! That's 1000 zorkmids, and you still have one minute to get away from my ore, got it?'", noroelaname());
							fineforpracticant(1000, 0, 0);
							u.pract_oremining = TRUE;
						}
					} else {
						pline("A stalactite shatters!");
					}
					newsym(u.ux + i, u.uy + j);

				}

			}

			break;
		}

		if (obj->oartifact == ART_VINTO_MOBILE) {
			youmonst.movement += 36;
			You("activate the turbo boost!");
			break;
		}

		if (obj->oartifact == ART_EXCHANGE_SOUL_FOR_SKILL) {
			if (u.alla < 201) {
				break;
			}
			u.alla -= 200; /* can't resist */
			You("only have %d alla remaining!", u.alla);
			u.weapon_slots++;
			You("feel very skillful, and gain an extra skill slot!");
			break;
		}

		if (obj->oartifact == ART_HOW_LONG_LASTS_IT_) {
			if (TurbodullBug & FROMOUTSIDE) {
				pline_The("invoke failed because the conditions are not met.");
				break;
			}
			TurbodullBug |= FROMOUTSIDE;
			if (uarm && uarm->spe < 7) uarm->spe++;
			if (uarmc && uarmc->spe < 7) uarm->spe++;
			if (uarms && uarms->spe < 7) uarm->spe++;
			if (uarmf && uarmf->spe < 7) uarm->spe++;
			if (uarmu && uarmu->spe < 7) uarm->spe++;
			if (uarmg && uarmg->spe < 7) uarm->spe++;
			if (uarmh && uarmh->spe < 7) uarm->spe++;
			Your("armor pieces have been enchanted, but now your equipment will dull quickly.");

			break;
		}

		if (obj->oartifact == ART_VENTER_GUT_SAP) {

			healup(0, 0, TRUE, FALSE);

			break;
		}

		if (obj->oartifact == ART_CATALIN_S_ROBBERY) {

			if (uinsymbiosis) {
				pline("Because you already have a symbiote, nothing happens.");
				break;
			}

			u.usymbiote.active = 1;
			u.usymbiote.mnum = (u.ulevel < 10) ? PM_SUCKER_FUNGUS : PM_TAKER_FUNGUS;
			u.usymbiote.mhpmax = (u.ulevel < 10) ? 16 : 128;
			u.usymbiote.mhp = (u.ulevel < 10) ? 16 : 128;
			u.usymbiote.cursed = u.usymbiote.hvycurse = u.usymbiote.prmcurse = u.usymbiote.bbcurse = u.usymbiote.morgcurse = u.usymbiote.evilcurse = u.usymbiote.stckcurse = 0;

			pline("Suddenly you have a symbiote!");
			pline("Use #monster to manage your symbiote.");
			if (flags.showsymbiotehp) flags.botl = TRUE;

			break;
		}

		if (obj->oartifact == ART_PLANTAR_NO) {
			heal_legs();
			break;
		}

		if (obj->oartifact == ART_KIM_S_COLOR) {

			int objtomodify;
			objtomodify = -1;
	/* we roll until we get an item that can be randomly generated and is not a gold piece or other weird thing --Amy */
			while ( (objtomodify == -1) || (objtomodify == GOLD_PIECE) || (objtomodify == STRANGE_OBJECT) || (objtomodify == AMULET_OF_YENDOR) || (objtomodify == CANDELABRUM_OF_INVOCATION) || (objtomodify == BELL_OF_OPENING) || (objtomodify == SPE_BOOK_OF_THE_DEAD) || (objects[objtomodify].oc_prob < 1) ) objtomodify = rn2(NUM_OBJECTS);
			objects[objtomodify].oc_material = MT_SILVER;
			pline("%s (%s) is made of silver now.", obj_descr[objtomodify].oc_name, objtypenames[objects[objtomodify].oc_class]);

			break;
		}

		if (obj->oartifact == ART_EVIL_HAIRTEAR) {
			curse(obj);
			obj->hvycurse = TRUE;

			make_familiar((struct obj *)0, u.ux, u.uy, FALSE, FALSE);

			break;
		}

		if (obj->oartifact == ART_ENIRHS_MOD) {

			char aliasbuf[2048];	/* Buffer for alias name */

			if (u.uhp < 2) {
				You("lack the health required to do that.");
				break;
			}
			u.uhp /= 2;
			if (Upolyd) {
				u.mh /= 2;
				if (u.mh < 1) u.mh = 1;
			}
			flags.botl = TRUE;

			(void) strncpy(aliasbuf, playeraliasname, sizeof(aliasbuf));
			reversestring(aliasbuf);
			strcpy(plalias, aliasbuf);
			(void) strncpy(u.aliasname, aliasbuf, sizeof(u.aliasname));

			make_inverted((HInvertedState & TIMEOUT) + 10000);

			You("don't feel like yourself.");

			for (mtmp = fmon; mtmp; mtmp = mtmp->nmon) {
				if (DEADMONSTER(mtmp)) continue;
				/* The eye is never blind ... */
				if (couldsee(mtmp->mx, mtmp->my) && !is_undead(mtmp->data)) {
				    pline("%s screams in agony!", Monnam(mtmp));
				    mtmp->mhp -= (mtmp->mhp / 2);
				    if (mtmp->mhp < 1) mtmp->mhp = 1;
				}
			}

			break;
		}

		if (obj->oartifact == ART_SCUDDER) {

			struct obj *dynamite;
			coord cc;
			int tunguskas = 8;

			pline_The("multi-round missiles have been launched.");

tunguskaagain:
			cc.x = rn1(COLNO-3,2);
			cc.y = rn2(ROWNO);
			dynamite = mksobj_at(STICK_OF_DYNAMITE, cc.x, cc.y, TRUE, FALSE, FALSE);

			if (dynamite) {
				if (dynamite->otyp != STICK_OF_DYNAMITE) delobj(dynamite);
				else {
					dynamite->dynamitekaboom = 1;
					dynamite->quan = 1;
					dynamite->owt = weight(dynamite);
					attach_bomb_blow_timeout(dynamite, 0, 0);
					run_timers();
				}
			}
			if (tunguskas > 0) {
				tunguskas--;
				goto tunguskaagain;
			}


			break;
		}

		if (obj->oartifact == ART_HELLFORGE_METEOR) {

			curse(obj);
			obj->hvycurse = TRUE;

			struct obj *dynamite;
			coord cc;

			cc.x = rn1(COLNO-3,2);
			cc.y = rn2(ROWNO);
			dynamite = mksobj_at(STICK_OF_DYNAMITE, cc.x, cc.y, TRUE, FALSE, FALSE);

			if (dynamite) {
				if (dynamite->otyp != STICK_OF_DYNAMITE) delobj(dynamite);
				else {
					You("hear a sound that reminds you of fireworks.");

					u.dynamitehack = TRUE;
					dynamite->dynamitekaboom = 1;
					dynamite->quan = 1;
					dynamite->owt = weight(dynamite);
					attach_bomb_blow_timeout(dynamite, 0, 0);
					run_timers();
					u.dynamitehack = FALSE;
				}
			}

			break;
		}

		if (obj->oartifact == ART_WEAVING_WARD) {

			incr_itimeout(&Invulnerable, rn1(3,3));
			You_feel(FunnyHallu ? "like a super-duper hero!" : "invulnerable!");
			break;
		}

		if (obj->oartifact == ART_SYLVIE_S_HARMONY) {

			incr_itimeout(&Invulnerable, 10);
			You_feel(FunnyHallu ? "like a super-duper hero!" : "invulnerable!");
			break;
		}

		if (obj->oartifact == ART_HERACLES_PRIZE) {

			incr_itimeout(&Invulnerable, rn1(3,3));
			You_feel(FunnyHallu ? "like a super-duper hero!" : "invulnerable!");
			break;
		}

		if (obj->oartifact == ART_MARLEEN_S_SOFTNESS) {

			choosemartialstyle();

			break;
		}

		if (obj->oartifact == ART_FANNY_S_ANNOYANCE) {

			randommartialstyle();

			break;
		}

		if (obj->oartifact == ART_TSUNAMI_FISTS) {

			randommartialstyle();

			break;
		}

		if (obj->oartifact == ART_IRIS_S_THUNDER) {

			getdir(NULL);
			buzz(15,10,u.ux,u.uy,u.dx,u.dy); /* 15 = lightning */

			break;
		}

		if (obj->oartifact == ART_THUNDER_) {

			getdir(NULL);
			buzz(15,24,u.ux,u.uy,u.dx,u.dy); /* 15 = lightning */

			break;
		}

		if (obj->oartifact == ART__K_FCJZ_OEAL_I_NE___P_OAMB) {

			if (u.alla < 101) {
				break;
			}

			u.alla -= 100; /* not "drain_alla" */
			You("only have %d alla remaining!", u.alla);

			getdir(NULL);
			buzz(24,6,u.ux,u.uy,u.dx,u.dy); /* 24 = disintegration beam */

			break;
		}

		if (obj->oartifact == ART_TURN_INTO_LEATHER) {

			if (find_appearance_armor(APP_LEATHER_GLOVES) == -1) {
				pline("Oops, something went wrong! Sorry!");
				break;
			}

			long savewornmask;

			savewornmask = obj->owornmask;
			setworn((struct obj *)0, obj->owornmask);

			obj->otyp = find_appearance_armor(APP_LEATHER_GLOVES);
			obj->owt = weight(obj);

			setworn(obj, savewornmask);

			Your("gloves turned into leather!");

			break;
		}

		if (obj->oartifact == ART_MINIMAL_MINI_ME) {

			u.enchantrecskill++;
			if (u.enchantrecskill > 250) u.enchantrecskill = 250;
			u.weapchantrecskill++;
			if (u.weapchantrecskill > 250) u.weapchantrecskill = 250;
			u.bucskill++;
			if (u.bucskill > 250) u.bucskill = 250;
			You_feel("more knowledgable about equipment!");

			break;
		}

		if (obj->oartifact == ART_EYES_OF_THE_ORACLE) {
			You("gain a bit of the Oracle's secret knowledge...");
			wiz_timeout_queue(); /* yes, this is a wizard mode command, I know --Amy */
			break;
		}

		if (obj->oartifact == ART_RITA_S_DIAMOGIGGLING) {
			stardigging(u.ux, u.uy);
			break;
		}

		if (obj->oartifact == ART_____SUICIDE) {

			int i, j, bd = 5;
			struct monst *mtmp;

			u.youaredead = 1;
			pline("%s used EXPLOSION!", playeraliasname);

			for(i = -bd; i <= bd; i++) for(j = -bd; j <= bd; j++) {
				if (!isok(u.ux + i, u.uy + j)) continue;
				if ((mtmp = m_at(u.ux + i, u.uy + j)) != 0) {
					mtmp->mhp -= rnd(u.uhpmax * 10);
					pline("%s is hit by the explosion!", Monnam(mtmp));
					if (mtmp->mhp <= 0) {
						pline("%s is killed!", Monnam(mtmp));
						xkilled(mtmp, 0);
					} else wakeup(mtmp); /* monster becomes hostile */
				}

			}

			killer = "exploding";
			killer_format = KILLED_BY;
			done(DIED);
			u.youaredead = 0;
			/* No, being polymorphed does not save you. If it did, this arti would be rendered overpowered. --Amy */

			break;
		}

		if (obj->oartifact == ART_GLAE) {

			long savewornmask;

			savewornmask = obj->owornmask;
			setworn((struct obj *)0, obj->owornmask);

			obj->otyp = randartmeleeweapon();
			obj->owt = weight(obj);

			setworn(obj, savewornmask);

			Your("weapon morphs...");

			break;
		}

		if (obj->oartifact == ART_NEXTMISSION) {

			if (u.returntimer) {
				u.returntimer = 0;
				pline_The("air around you gradually loses power.");
			} else {
				setupreturn(0);
			}

			break;

		}

		if (obj->oartifact == ART_SUPER_SQUEAK_NOISE) {
			useupall(obj);

			if (P_MAX_SKILL(P_SQUEAKING) == P_ISRESTRICTED) {
				unrestrict_weapon_skill(P_SQUEAKING);
				P_MAX_SKILL(P_SQUEAKING) = rn2(2) ? P_BASIC : P_SKILLED;
				pline("You can now learn the squeaking skill!");
			} else if (P_MAX_SKILL(P_SQUEAKING) <= P_BASIC) {
				P_MAX_SKILL(P_SQUEAKING) = rn2(2) ? P_SKILLED : P_EXPERT;
				pline("You can now become more skilled in squeaking!");
			} else if (P_MAX_SKILL(P_SQUEAKING) == P_SKILLED) {
				P_MAX_SKILL(P_SQUEAKING) = rn2(2) ? P_MASTER : P_EXPERT;
				pline("You can now become more skilled in squeaking!");
			} else if (P_MAX_SKILL(P_SQUEAKING) == P_EXPERT) {
				P_MAX_SKILL(P_SQUEAKING) = rn2(2) ? P_GRAND_MASTER : P_MASTER;
				pline("You can now become more skilled in squeaking!");
			} else if (P_MAX_SKILL(P_SQUEAKING) == P_MASTER) {
				P_MAX_SKILL(P_SQUEAKING) = rn2(2) ? P_SUPREME_MASTER : P_GRAND_MASTER;
				pline("You can now become more skilled in squeaking!");
			} else if (P_MAX_SKILL(P_SQUEAKING) == P_GRAND_MASTER) {
				P_MAX_SKILL(P_SQUEAKING) = P_SUPREME_MASTER;
				pline("You can now become more skilled in squeaking!");
			} else pline("Sadly your knowledge of the squeaking skill is already maxed.");

			break;
		}

		if (obj->oartifact == ART_RANOFRIT) {

			if (!rn2(10)) useupall(obj);

			if (u.returntimer) {
				u.returntimer = 0;
				pline_The("air around you gradually loses power.");
			} else {
				setupreturn(0);
			}

			break;
		}

		if (obj->oartifact == ART_SYKES_S_MULTIUSE) {

			useupall(obj);

			register struct obj *acqo;

			acqo = mksobj_at(MEDICAL_KIT, u.ux, u.uy, TRUE, FALSE, FALSE);

			if (acqo) {
				register struct obj *ocont;

				ocont = mksobj(BANDAGE, TRUE, FALSE, FALSE);
				if (ocont) {
					ocont = onameX(ocont, artiname(ART_SYKES_S_MULTIUSE));
					ocont->owt = weight(ocont);
					(void) add_to_container(acqo, ocont, TRUE);
				}
				pline("A medical kit was spawned on the ground.");
			}

			break;
		}

		if (obj->oartifact == ART_THICK_RED_SAP) {

			useupall(obj);

			register struct obj *acqo;

			acqo = mksobj_at(MEDICAL_KIT, u.ux, u.uy, TRUE, FALSE, FALSE);

			if (acqo) {
				register struct obj *ocont;

				ocont = mksobj(PHIAL, TRUE, FALSE, FALSE);
				if (ocont) {
					ocont = onameX(ocont, artiname(ART_THICK_RED_SAP));
					ocont->owt = weight(ocont);
					(void) add_to_container(acqo, ocont, TRUE);
				}
				pline("A medical kit was spawned on the ground.");
			}

			break;
		}

		if (obj->oartifact == ART_DO_STAY_A_WHILE_) {

			if (!rn2(10)) {
				useupall(obj);
			} else {
				curse(obj);
				obj->hvycurse = TRUE;
				if (obj->spe < 20) obj->spe++;
			}

			if (u.returntimer) {
				u.returntimer = 0;
				pline_The("air around you gradually loses power.");
			} else {
				setupreturn(0);
			}

			break;
		}

		if (obj->oartifact == ART_HAMMA_HAMMA) {
			register struct obj *otmp;
			if (obj->cursed || obj->spe < 0) {
				pline("Nothing happens, probably because this hammer isn't good enough.");
				break;
			}

			artilist[ART_HAVING_HAMMA].otyp = randarthammerX();
			curse(obj);
			obj->hvycurse = TRUE;
			obj->spe = -5;

			otmp = mksobj(artilist[ART_HAVING_HAMMA].otyp, TRUE, FALSE, FALSE);

			if (otmp) {

				otmp = oname(otmp, artiname(ART_HAVING_HAMMA));

				otmp->quan = 1;
				otmp->owt = weight(otmp);
				dropy(otmp);
				stackobj(otmp);
				You("created a new hammer.");

			}

			break;
		}

		if (obj->oartifact == ART_UTE_S_GREENCHANGE) {
			long savewornmask;

			savewornmask = obj->owornmask;
			setworn((struct obj *)0, obj->owornmask);

			obj->enchantment = randenchantment();

			setworn(obj, savewornmask);

			Your("peep-toes' enchantment was randomized.");

			break;
		}

		if (obj->oartifact == ART_REAL_FORCE) {

			coord cc;
			struct monst *psychmonst;
			pline("Select a monster to use psycho force");
			cc.x = u.ux;
			cc.y = u.uy;
			getpos(&cc, TRUE, "the spot to attack");
			if (cc.x == -10) return (0); /* user pressed esc */
			psychmonst = m_at(cc.x, cc.y);

			if (!psychmonst || (!canseemon(psychmonst) && !canspotmon(psychmonst))) {
				You("don't see a monster there!");
				return (0);
			}

			if (psychmonst) {
				psychmonst->mcanmove = 0;
				psychmonst->mstrategy &= ~STRAT_WAITFORU;
				psychmonst->mfrozen = rn1(3, 3);

				pline("%s sputters at the forced hold!", Monnam(psychmonst));
				psychmonst->mhp -= rnz(50);
				if (psychmonst->mhp < 1) {
					pline("%s dies!", Monnam(psychmonst));
					xkilled(psychmonst,0);
				} else wakeup(psychmonst); /* monster becomes hostile */
			}

			break;
		}

		if (obj->oartifact == ART_WIDEFORCE_GRIP) {
			coord cc;
			register struct obj *otmp;
			pline("Where do you want to pick up an item?");
			if (getpos(&cc, TRUE, "pick up item at which location") < 0) {
				return(0);
			}

			if ((otmp = level.objects[cc.x][cc.y]) != 0) {
			  if (costly_spot(cc.x, cc.y)) {
				pline("This item is inside a grip-proof shop. Your attempt to pick it up fails.");
				break;
			  }

			  You("pick up an object from the %s.", surface(cc.x,cc.y));
			  (void) pickup_object(otmp, otmp->quan, TRUE, FALSE);
			  newsym(cc.x, cc.y);

			} else {
				pline("Too bad! There's no item at that location.");
			}

			break;
		}

		if (obj->oartifact == ART_NOW_ASCEND_ALREADY) {

			enchantarmor_prompt();

			break;
		}

		if (obj->oartifact == ART_CRAWL_INTO_LIFE) {

			if (uinsymbiosis) {
				pline("Because you already have a symbiote, nothing happens.");
				break;
			}

			getrandomsymbiote(FALSE, FALSE);
			pline("Suddenly you have a symbiote!");

			break;
		}

		if (obj->oartifact == ART_A_MAGE_DID_IT) {
			if (obj->greased < 3) {
				pline("Applied a layer of grease.");
				obj->greased++;
			} else pline("There's already the maximum amount of grease on your bag.");
			break;
		}

		if (obj->oartifact == ART_LEO_IS_ALWAYS_HIGH) {
			u.copwantedlevel += 2000;
			gold_detect(obj);
			pline("Uh-oh, the kops must have gotten wind of your actions.");
			break;
		}

		if (obj->oartifact == ART_STRANGE_LILCHEN) {
			if (obj->obrittle || obj->obrittle2) {
				/* be lenient if you don't have the required cash out in the open --Amy */
				addplayerdebt(10000, TRUE); /* cannot resist, cannot get the money back */
				obj->obrittle = obj->obrittle2 = 0;
				Your("credit card is repaired, but that costs 10000 zorkmids.");
			}
			break;
		}

		if (obj->oartifact == ART_DOWNDRIVE) {

			if (!uinsymbiosis) {
				pline("%s", nothing_happens);
				if (FailureEffects || u.uprops[FAILURE_EFFECTS].extrinsic || have_failurestone()) {
					pline("Oh wait, actually something bad happens...");
					badeffect();
				}
				break;
			}

			if (powerfulimplants()) {
				char buf[BUFSZ];
				int sleeptime;
				do {
					getlin("How many moves do you wish to shutdown your symbiote for? [1-10000]", buf);
					sleeptime = (!*buf || *buf=='\033') ? 0 : atoi(buf);
				} while (sleeptime < 1 || sleeptime > 10000);
				u.shutdowntime += sleeptime;
			} else {
				u.shutdowntime += 1000;
			}
			pline("Shutdown initiated.");

			break;
		}

		if (obj->oartifact == ART_WELL_FUCK) {

			if (u.uspellprot < 4) {
				u.uspellprot = 4;
				u.uspmtime = 10;
				if (!u.usptime) u.usptime = u.uspmtime;
				find_ac();
			}
			flags.botl = TRUE;

			incr_itimeout(&HLevitation, rnz(250));
			HLevitation |= I_SPECIAL;
			flags.botl = TRUE;

			You_feel("protected!");
			You("float into the air!");

			break;
		}

		if (obj->oartifact == ART_RES_CIRCLE) {

			incr_itimeout(&HResistancePiercing, 1000);
			You("can pierce enemy resistances!");

			break;
		}

		if (obj->oartifact == ART_LARISSA_S_LAUGHTER) {
			objects[obj->otyp].oc_material = MT_INKA;
			pline_The("boot is made of inka leather now.");
			break;
		}

		if (obj->oartifact == ART_BOWN_MAKE) {
			objects[obj->otyp].oc_material = MT_BONE;
			pline_The("key is made of bone now.");
			break;
		}

		if (obj->oartifact == ART_MOIST_CHERRY) {

			if (!Role_if(PM_BLEEDER)) {
				increasesanity_noeffect(PlayerBleeds, TRUE);
				contaminate_noresist(PlayerBleeds, TRUE);
				flags.botl = TRUE;
			}

			if (PlayerBleeds) {
				PlayerBleeds = 0;
				Your("bleeding stops.");
			} else pline("There was no bleeding to cure.");

			break;
		}

		if (obj->oartifact == ART_EVERYTHING_PROOF) {

			register struct obj *steeling;
			if (CannotSelectItemsInPrompts) goto protectwhatdone;
			pline("You may erodeproof an item.");
protectwhatchoice:
			steeling = getobj(allowall, "erosionproof");
			if (!steeling) {
				if (yn("Really exit with no object selected?") == 'y')
					pline("You just wasted the opportunity to erosionproof an item.");
				else goto protectwhatchoice;
				pline("Oh well, if you don't wanna...");
			} else {
				if (!stack_too_big(steeling)) {
					steeling->oerodeproof = 1;
					pline("Item erosionproofed.");
					if (steeling && objects[(steeling)->otyp].oc_material == MT_CELESTIUM && !stack_too_big(steeling)) {
						if (!steeling->cursed) bless(steeling);
						else uncurse(steeling, FALSE);
					}
				} else pline("The stack was too big and therefore nothing happens...");
			}
protectwhatdone:
			break;
		}

		if (obj->oartifact == ART_OCTOPODDY) {
			if (powerfulimplants()) bad_equipment(1);
			else bad_equipment(0);
			break;
		}

		if (obj->oartifact == ART_REPAIR_YOUR_BRAIN) {
			if (obj->spe < -19) {
				pline_The("invocation failed.");
				break;
			}
			curse(obj);
			obj->spe -= rnd(5);

			if (ABASE(A_INT) < AMAX(A_INT)) {
				ABASE(A_INT) = AMAX(A_INT);
				flags.botl = TRUE;
				You_feel("smarter!");
			} else {
				pline("It seems that your intelligence has not been drained yet.");
			}

			break;
		}

		if (obj->oartifact == ART_UNBINDALL_CHEAT) {

			int pickskill;

			for (pickskill = 0; pickskill < P_NUM_SKILLS; pickskill++) {
				if (pickskill > P_NONE) {
					if (P_SKILL(pickskill) != P_ISRESTRICTED) continue;
					P_ADVANCE(pickskill) = 0;
				}
			}
			pline("Training in restricted skills nullified.");

			break;
		}

		if (obj->oartifact == ART_CHARGING_MADE_EASY) {
			deacrandomintrinsic(rnz(5000));
			AutomaticVulnerabilitiy += rnz(5000);
			obj->age += 500;
			pline("Lightsaber recharged.");
		}

		if (obj->oartifact == ART_BENNY_S_CHIP) {
			if (Role_if(PM_COURIER)) {
				int n;
				pline("BANG! Benny shoots you in the head with his pistol.");

				if (u.uhpmax < 21) {
				    u.youaredead = 1;
				    killer_format = KILLED_BY;
				    killer = "being shot in the head";
				    done(DIED);
				    u.youaredead = 0;

				} else {
					u.uhpmax -= 20;
					if (u.uhp > u.uhpmax) u.uhp = u.uhpmax;

					if(ABASE(A_INT) < 2) {
						u.youaredead = 1;
						u.youarereallydead = 1;
						Your("last thought fades away.");
						killer = "bullet to the brain";
						killer_format = KILLED_BY;
						done(DIED);
		
						/* player still alive somehow? kill them again :P */
		
						pline("Unfortunately your brain is still gone.");
						killer = "bullet to the brain";
						killer_format = KILLED_BY;
						done(DIED);

						if (!wizard) {
							pline("Unfortunately your brain is STILL gone. Your game ends here.");
							done(ESCAPED);
						}

						u.youaredead = 0;
						u.youarereallydead = 0;

						ABASE(A_INT) = ATTRABSMIN(A_INT);
						You_feel("like a scarecrow.");
						AMAX(A_INT) = ABASE(A_INT);

					} else {
						ABASE(A_INT) -= 1;
						AMAX(A_INT) -= 1;
					}


				}
				for (n = 0; n < MAXSPELL && spellid(n) != NO_SPELL; n++) {
					spellid(n) = NO_SPELL;
				}

				alter_reality(-1);

				flags.botl = 1;
			} else pline("Hmm... that didn't do anything.");
			break;
		}

		if (obj->oartifact == ART_TILLMANN_S_TARGET) {
			pline("Suddenly, you gain a new companion!");
			(void) make_familiar((struct obj *)0, u.ux, u.uy, FALSE, FALSE);
			break;
		}

		if (obj->oartifact == ART_INVUNI) {

			You("try to change the instrument.");

			if (obj->otyp == BUGLE) obj->otyp = UNICORN_HORN;
			else if (obj->otyp == UNICORN_HORN) obj->otyp = BUGLE;

			obj->owt = weight(obj);

			break;
		}

		if (obj->oartifact == ART_CHANGE_THE_TUNE) {

			You("try to change the instrument.");

			if (obj->otyp == WOODEN_HARP) obj->otyp = WOODEN_FLUTE;
			else if (obj->otyp == WOODEN_FLUTE) obj->otyp = WOODEN_HARP;

			obj->owt = weight(obj);

			break;
		}

		if (obj->oartifact == ART_THROUGH_THE_MOTIONS) {

			if (obj->otyp == PLATE_MAIL) {
				pline("This suit of armor can no longer be upgraded.");
				break;
			}

			You("try to upgrade your suit of armor.");

			if (obj->otyp == LEATHER_ARMOR) obj->otyp = STUDDED_LEATHER_ARMOR;
			else if (obj->otyp == STUDDED_LEATHER_ARMOR) obj->otyp = RING_MAIL;
			else if (obj->otyp == RING_MAIL) obj->otyp = SCALE_MAIL;
			else if (obj->otyp == SCALE_MAIL) obj->otyp = CHAIN_MAIL;
			else if (obj->otyp == CHAIN_MAIL) obj->otyp = SPLINT_MAIL;
			else if (obj->otyp == SPLINT_MAIL) obj->otyp = PLATE_MAIL;

			obj->owt = weight(obj);

			break;
		}

		if (obj->oartifact == ART_GIVE_IT_ME_YOUR_WILL) {
			curse(obj);
			obj->hvycurse = obj->prmcurse = obj->stckcurse = TRUE;

			if (!powerfulimplants()) {
				getnastytrapintrinsic();
			}

			acquireitem();

			break;
		}

		if (obj->oartifact == ART_VINTAGE_MEMORY) {
			if (!Teleport_control) HTeleport_control = 2;
			tele();
			break;
		}

		if (obj->oartifact == ART_FIVEFOLDSWITCH_) {

			if (obj->spe < 1) {
				pline("You can read, right? If you had looked at the description of this artifact, you'd have known that the invocation only works if its enchantment value is at least +1! Or did you think I was somehow stupid and forgot to actually code that part? Silly player!");
				break;
			}
			obj->spe = -20;
			obj->cursed = obj->hvycurse = obj->prmcurse = TRUE;
			cure_nasty_traps();
			pline("Switchswitchswitchswitchswitch!");
			break;
		}

		if (obj->oartifact == ART_WON_STESCHAN) {
			incr_itimeout(&HCold_resistance, 500);
			incr_itimeout(&HFire_resistance, 500);
			incr_itimeout(&HShock_resistance, 500);
			You("become resistant to the elements.");
			break;
		}

		if (obj->oartifact == ART_TSCHEINSCHFORM) {
			int tscheinschtype;
			long savewornmask;
			savewornmask = obj->owornmask;
			setworn((struct obj *)0, obj->owornmask);

tscheinschroll:
			tscheinschtype = HAWAIIAN_SHIRT + rn2((LEVITATION_BOOTS + 1) - HAWAIIAN_SHIRT);
			if (!(objects[tscheinschtype].oc_armcat == ARM_BOOTS)) goto tscheinschroll;

			obj->otyp = tscheinschtype;
			obj->owt = weight(obj);

			setworn(obj, savewornmask);

			pline("Okay, the boots have had their base type changed.");
			break;
		}

		if (obj->oartifact == ART_CREAMRES) {
			if (Glib) {
				pline("You clean your %s.", makeplural(body_part(HAND)));
				Glib = 0;
			}
			break;
		}

		if (obj->oartifact == ART_CANNOT_DO_IS_FROZEN) {
			make_frozen(0L,TRUE);
			break;
		}

		if (obj->oartifact == ART_POSSO_CONTINUARE_LATERALE) {

			struct obj *asseignobj;

			if (CannotSelectItemsInPrompts) break;
			if ( !(asseignobj = getobj(allowall, "unequip"))) break;

			if (asseignobj->owornmask) {
				setnotworn(asseignobj);
				pline("Successfully unwore the item!");
			}

			break;
		}

		if (obj->oartifact == ART_GALLOW_DIGS) {
			getdir(NULL);
			zap_dig(TRUE); /* dig several tiles, like the wand */

			break;
		}

		if (obj->oartifact == ART_BLASWON) {
			if (obj->spe < 1) {
				obj->spe++;
				pline("Plus one.");
			} else {
				pline("Limit has been reached already.");
			}
			break;
		}

		if (obj->oartifact == ART_IDEAL_BASE) {
			if (obj->spe < 3) {
				obj->spe++;
				pline("The ideal base has been put to good use.");
			} else {
				pline("You've maxxed out the ideal base already.");
			}
			break;
		}

		if (obj->oartifact == ART_WEAR_OFF_THE_DAMN_RNG) {
			if (obj->greased < 3) {
				obj->greased++;
				pline("Since the damn RNG always causes the grease to wear off, you applied another layer.");
			} else {
				pline("Currently, the amount of grease on this item is at the maximum.");
			}
			break;
		}

		if (obj->oartifact == ART_ASSEIGNMENT_CURSE_) {

			struct obj *asseignobj;

			if (CannotSelectItemsInPrompts) break;
			if ( !(asseignobj = getobj(allowall, "curse"))) break;
			asseignobj->bknown = TRUE;

			if (stack_too_big(asseignobj)) {
				pline("The stack was too big! Nothing happens.");
				break;
			}

			curse(asseignobj);
			pline("Okay, that object is cursed now.");

			break;
		}

		if (obj->oartifact == ART_ARABELLA_S_LIGHTSWITCH) {
			litroom(TRUE, obj);
			pline_The("light has been switched on!");
			break;
		}

		if (obj->oartifact == ART_ASS_ASS_IN_ASS) {
			trap_detect((struct obj *)0);
			break;
		}

		if (obj->oartifact == ART_WINNNNNG) {
			(void)object_detect(obj, 0, FALSE);
			trap_detect((struct obj *)0);
			incr_itimeout(&HDetect_monsters, 20);
			see_monsters();
			break;
		}

		if (obj->oartifact == ART_WHOA_LOOK_AT_THOSE) {
			intrinsicgainorloss(1);
			break;
		}

		if (obj->oartifact == ART_FARTDETECTION) {

			u.aggravation = 1;
			u.heavyaggravation = 1;

			(void) makemon(specialtensmon(40), u.ux, u.uy, MM_ANGRY|MM_FRENZIED|MM_XFRENZIED|MM_ADJACENTOK);
			trap_detect((struct obj *)0);

			u.aggravation = 0;
			u.heavyaggravation = 0;

			break;
		}

		if (obj->oartifact == ART_AJIHEI) {
			pline("An aura surrounds your weapon...");
			obj->oerodeproof = TRUE; /* doesn't repair damage */
			obj->rknown = TRUE;
			break;
		}

		if (obj->oartifact == ART_MUSICAL_SNORKEL) {

			int maderoom = 0;
			do_clear_areaX(u.ux, u.uy, 3,	undo_floodM, (void *)&maderoom);
			if (maderoom) {
				You("are suddenly very dry!");
			} else pline("It seems that there was no water nearby after all.");

			break;
		}

		if (obj->oartifact == ART_PENUMBRAL_LASSO) {
			uncurse(obj, TRUE);
			if (obj->spe < 7) {
				obj->spe++;
				Your("lance seems sharper!");
			}

			pline("Currently your steed has %d%% chance of being targetted by monsters.", u.steedhitchance);
			if (yn("Change it?") == 'y') {
				char buf[BUFSZ];
				long offer;

				getlin("Enter a percentage value between 0 and 100 (inclusive):", buf);
				if (sscanf(buf, "%ld", &offer) != 1) offer = 0L;
				if (offer < 0) {
					pline("Sorry, negative numbers are not allowed.");
				} else if (offer > 100) {
					pline("Sorry, the number can't exceed 100.");
				} else {
					u.steedhitchance = offer;
					pline("Your steed now has %d%% chance of being targetted by monsters.", u.steedhitchance);
				}

			}

			break;
		}

		if (obj->oartifact == ART_PRAEFAME) {
			morehungry(500);
			You("feel much more hungry than before.");
			break;
		}

		if (obj->oartifact == ART_SATELLITE_LINKER) {
			incr_itimeout(&HDetect_monsters, rn1(40, 40));
			see_monsters();
			You("can sense monsters.");
			break;
		}

		if (obj->oartifact == ART_KAZAANA) {
			forget(3, FALSE);
			Your("memory is deleted.");
			break;
		}

		if (obj->oartifact == ART_HOLYBASHER) {
			pline("An aura surrounds your weapon...");
			uncurse(obj, TRUE);
			break;
		}

		if (obj->oartifact == ART_ARK_OF_THE_COVENANT) {
			pline("An aura surrounds your weapon...");
			uncurse(obj, TRUE);
			if (!obj->cursed) bless(obj);
			break;
		}

		if (obj->oartifact == ART_KEEP_IT_WARM_INSIDE) {
			pline("An aura surrounds your sack...");
			if (!obj->cursed) bless(obj);
			else uncurse(obj, TRUE);
			break;
		}

		if (obj->oartifact == ART_INVOFEAR) {
			pline("An aura surrounds your scroll...");
			if (!obj->cursed) bless(obj);
			else uncurse(obj, TRUE);
			break;
		}

		if (obj->oartifact == ART_INCAPUTABLE) {
			obj->oeroded = obj->oeroded2 = 0;
			Your("armor looks shiny!");
			break;
		}
		if (obj->oartifact == ART_BRINGS_WHICH) {

			u.uen += (d(8,8));
			percentrestoremana(2);
			if (u.uen > u.uenmax) u.uen = u.uenmax;
			You_feel("full of mystic power!");
			flags.botl = TRUE;

			break;
		}

		if (obj->oartifact == ART_PAEAU_PAEAU_PAEAU_PAEAU_PA) {

			buzz(10, 1, u.ux, u.uy, -1, 0);
			buzz(10, 1, u.ux, u.uy, 1, 0);
			buzz(10, 1, u.ux, u.uy, -1, 1);
			buzz(10, 1, u.ux, u.uy, 1, 1);
			buzz(10, 1, u.ux, u.uy, 0, 1);
			buzz(10, 1, u.ux, u.uy, -1, -1);
			buzz(10, 1, u.ux, u.uy, 1, -1);
			buzz(10, 1, u.ux, u.uy, 0, -1);

			break;
		}

		if (obj->oartifact == ART_LIGHTNING_AURA) {

			int melteestrength = 4 + (GushLevel / 3);

			buzz(15, melteestrength, u.ux, u.uy, -1, 0);
			buzz(15, melteestrength, u.ux, u.uy, 1, 0);
			buzz(15, melteestrength, u.ux, u.uy, -1, 1);
			buzz(15, melteestrength, u.ux, u.uy, 1, 1);
			buzz(15, melteestrength, u.ux, u.uy, 0, 1);
			buzz(15, melteestrength, u.ux, u.uy, -1, -1);
			buzz(15, melteestrength, u.ux, u.uy, 1, -1);
			buzz(15, melteestrength, u.ux, u.uy, 0, -1);

			break;
		}

		if (obj->oartifact == ART_LONGSPIKE) {

			buzz(10, 4, u.ux, u.uy, -1, 0);
			buzz(10, 4, u.ux, u.uy, 1, 0);
			buzz(10, 4, u.ux, u.uy, -1, 1);
			buzz(10, 4, u.ux, u.uy, 1, 1);
			buzz(10, 4, u.ux, u.uy, 0, 1);
			buzz(10, 4, u.ux, u.uy, -1, -1);
			buzz(10, 4, u.ux, u.uy, 1, -1);
			buzz(10, 4, u.ux, u.uy, 0, -1);

			break;
		}

		if (obj->oartifact == ART_NOT_AT_ALL_SHOCK) {
			useupall(obj);

			HShock_resistance |= FROMOUTSIDE;
			You_feel("grounded.");

			break;
		}

		if (obj->oartifact == ART_OPERATOR_KNOWLEDGE) {
			useupall(obj);

			P_ADVANCE(P_DEVICES) *= 2;
			You_feel("more knowledgable about devices!");

			break;
		}

		if (obj->oartifact == ART_LEVELUP_YOUR_CHAR) {
			useupall(obj);

			more_experienced(10000000, 0);
			newexplevel();

			break;
		}

		if (obj->oartifact == ART_GO_UP_IN_FLAMESES) {
			useupall(obj);

			int flamexplosions = 10;
			while (flamexplosions > 0) {

				flamexplosions--;
				struct obj *dynamite;
				dynamite = mksobj_at(FRAG_GRENADE, u.ux, u.uy, TRUE, FALSE, FALSE);
				if (dynamite) {
					if (dynamite->otyp != FRAG_GRENADE) delobj(dynamite);
					else {
						dynamite->dynamitekaboom = 1;
						dynamite->quan = 1;
						dynamite->owt = weight(dynamite);
						attach_bomb_blow_timeout(dynamite, 0, 0);
						run_timers();
					}
				}
			}

			if (!(HProtection & INTRINSIC))  {
				HProtection |= FROMOUTSIDE;
			} 
			u.ublessed += 2;
			Your("%s feels harder.", body_part(BODY_SKIN));
			break;
		}

		if (obj->oartifact == ART_EROTIC_STAT_TRAIN) {

			You_feel("revitalized.");
			make_sick(0L, (char *) 0, FALSE, SICK_ALL);
			make_blinded(0L,FALSE);
			make_stunned(0L,TRUE);
			make_confused(0L,TRUE);
			(void) make_hallucinated(0L,FALSE,0L);
			make_numbed(0L,TRUE);
			make_feared(0L,TRUE);
			make_frozen(0L,TRUE);
			make_burned(0L,TRUE);
			make_dimmed(0L,TRUE);

			break;
		}

		if (obj->oartifact == ART_SPFLOTCH__HAHAHAHAHA_) {
			curse(obj);
			obj->hvycurse = TRUE;
			pline("Wow, a corona antidote!");
			upnivel(FALSE);
			break;
		}

		if (obj->oartifact == ART_BACKGROUND_HOLDING) {
			if (HAggravate_monster & INTRINSIC) {
				HAggravate_monster &= ~INTRINSIC;
				You_feel("more acceptable!");
			} else {
				pline("Nothing happens...");
				if (FailureEffects || u.uprops[FAILURE_EFFECTS].extrinsic || have_failurestone()) {
					pline("Oh wait, actually something bad happens...");
					badeffect();
				}
			}
			break;
		}

		if (obj->oartifact == ART_SPELLSPELLSPELL___) {
			if (!Role_if(PM_CELLAR_CHILD)) {
				u.usanity += 2000;
				You_feel("mesmerized...");
				flags.botl = TRUE;
			}
			if (HAggravate_monster & INTRINSIC) {
				HAggravate_monster &= ~INTRINSIC;
				You_feel("more acceptable!");
			}
			break;
		}

		if (obj->oartifact == ART_CRUEL_PARENTS) {
			if (flags.female) {
				int chaloss = rnd(5);

				strcpy(plalias, "Liselotte");
				(void) strncpy(u.aliasname, "Liselotte", sizeof(u.aliasname));
				pline("Ugh, did your parents really name you 'Liselotte'??? Why didn't they name you 'Ice-Angel Chantalle-Jacqueline' instead, that would have been similarly silly!");
				HCold_resistance |= FROMOUTSIDE;
				HShock_resistance |= FROMOUTSIDE;

				while (chaloss > 0) {
					if (ABASE(A_CHA) > 1) {
						ABASE(A_CHA) -= 1;
						AMAX(A_CHA) -= 1;
						u.cnd_permstatdamageamount++;
					} else {
						drain_alla(10);
					}
					chaloss--;
				}
				curse(obj);
				obj->hvycurse = TRUE;

			} else {
				make_confused(HConfusion + rn1(50, 50),FALSE);
				make_stunned(HStun + rn1(50, 50),FALSE);
				increasesanity(rnz(500));
				Your("mind spins as you realize what name your parents would have given to you if you had become female.");
			}
			break;
		}

		if (obj->oartifact == ART_SALLY_S_BAKING_MIXTURE) {

			struct obj *uchocitem;

			uchocitem = mksobj(FORTUNE_COOKIE, TRUE, FALSE, FALSE);
			if (uchocitem) {
				uchocitem->quan = 1;
				uchocitem->known = uchocitem->dknown = uchocitem->bknown = uchocitem->rknown = 1;
				uchocitem->owt = weight(uchocitem);
				dropy(uchocitem);
				stackobj(uchocitem);
				You("baked a fortune cookie.");
			} else pline("Somehow, your baking attempt failed.");

			break;
		}

		if (obj->oartifact == ART_ALL_THE_FRAGRANT_GIRLS) {

			struct obj *uchocitem;

			uchocitem = mksobj(POT_JOLT_COLA, TRUE, FALSE, FALSE);
			if (uchocitem) {
				uchocitem->quan = 1;
				uchocitem->known = uchocitem->dknown = uchocitem->bknown = uchocitem->rknown = 1;
				uchocitem->owt = weight(uchocitem);
				uncurse_completely(uchocitem, TRUE);
				uchocitem->blessed = TRUE;
				uchocitem->finalcancel = TRUE;
				dropy(uchocitem);
				stackobj(uchocitem);
				You("spawned a potion of jolt cola out of thin air!");
			} else pline("Somehow, no potion of jolt cola was created.");

			break;
		}

		if (obj->oartifact == ART_DIMENSION_FISHING) {

			register struct monst *nexusmon;
			int multiplegather = 0;

			You("start fishing.");
			for(nexusmon = fmon; nexusmon; nexusmon = nexusmon->nmon) {
				if (nexusmon && !nexusmon->mtame && !nexusmon->mpeaceful && !(u.usteed && (u.usteed == nexusmon)) ) {
					mnexto(nexusmon);
					pline("%s is drawn!", Monnam(nexusmon));
					multiplegather++;
					goto callingoutdone;
				}
			}
callingoutdone:
			if (!multiplegather) pline("A waste of time...");

			break;
		}

		if (obj->oartifact == ART_HOUZANHA) {

			int x, y;
			int houzanhaamount = 50;
			register struct rm *lev;
			while (houzanhaamount) {
				houzanhaamount--;
				if (houzanhaamount < 0) houzanhaamount = 0;
				x = rn1(COLNO-3,2);
				y = rn2(ROWNO);
				lev = &levl[x][y];
				if (isok(x,y) && !(lev->typ == ALTAR && (Is_astralevel(&u.uz) || Is_sanctum(&u.uz)) ) && !(lev->wall_info & W_NONDIGGABLE) && lev->typ != STAIRS && lev->typ != LADDER) {
					lev->typ = CORR;
				}
			}
			pline("Haaaaaaaa!");

			break;
		}

		if (obj->oartifact == ART_WRONG_RUNE) {
			if (((u.uhave.amulet) && !u.freeplaymode) || CannotTeleport || (u.usteed && mon_has_amulet(u.usteed))) {
				pline("The charge around you prevents you from using the rune!");
				break;
			}

			if (playerlevelportdisabled()) { 
				You("cannot levelport, and therefore the attempt fails!");
				break;
			}

			{
				d_level dtmp;
				dtmp.dnum = dname_to_dnum("Gehennom");
				dtmp.dlevel = 12; /* level 62, which is the 12th level of Gehennom */
				schedule_goto(&dtmp, FALSE, FALSE, 0, (char *)0, (char *)0);
				You_feel("yourself yanked in a direction you didn't know existed!");
			}
			break;
		}

		if (obj->oartifact == ART_MARK_AND_RECALL) {
			if (!u.levelmarked) {
				u.markedlevel.dnum = u.uz.dnum;
				u.markedlevel.dlevel = u.uz.dlevel;
				pline("The current level has been marked.");
				u.levelmarked = TRUE;
			} else {
				if (((u.uhave.amulet) && !u.freeplaymode) || CannotTeleport || (u.usteed && mon_has_amulet(u.usteed))) {
					pline("At this point, you're not capable of recalling!");
					break;
				}

				if (playerlevelportdisabled()) { 
					You("cannot levelport, and therefore the attempt fails!");
					break;
				}

				d_level dtmp;
				dtmp.dnum = u.markedlevel.dnum;
				dtmp.dlevel = u.markedlevel.dlevel;
				schedule_goto(&dtmp, FALSE, FALSE, 0, (char *)0, (char *)0);
				You("warp back to the marked level.");

				u.levelmarked = FALSE;
			}
			break;
		}

		if (obj->oartifact == ART_DO_NOT_DISPLAY_THE_CHARGES) {
			You_feel("full of mystic power!");
			if (!obj->obrittle) {
				u.uen = u.uenmax;
				flags.botl = TRUE;
				if (!rn2(5)) obj->obrittle++;
			}
			break;
		}

		if (obj->oartifact == ART_DINGDOENG_ || obj->oartifact == ART_KRISTA_S_CLEAR_MIND) {
			You_feel("healthier!");
			if (powerfulimplants() || !obj->obrittle) {
				u.uhp = u.uhpmax;
				if (Upolyd) u.mh = u.mhmax;
				flags.botl = TRUE;
				if (!obj->obrittle && !rn2(5)) obj->obrittle++;
			}
			break;
		}

		if (obj->oartifact == ART_AIRSTRIKE_) {
			coord cc;
			pline("Select the target area for your airstrike!");
			cc.x = u.ux;
			cc.y = u.uy;
			getpos(&cc, TRUE, "airstrike target");
			if (cc.x == -10) return (0); /* user pressed esc */

			if (isok(cc.x, cc.y)) {
				struct obj *dynamite;
				dynamite = mksobj_at(STICK_OF_DYNAMITE, cc.x, cc.y, TRUE, FALSE, FALSE);
				if (dynamite) {
					You_hear("a sound that reminds you of fireworks.");
					if (dynamite->otyp != STICK_OF_DYNAMITE) delobj(dynamite);
					else {
						dynamite->dynamitekaboom = 1;
						dynamite->quan = 1;
						dynamite->owt = weight(dynamite);
						attach_bomb_blow_timeout(dynamite, 0, 0);
						run_timers();
					}
				}
			}
			break;

		}

		if (obj->oartifact == ART_RANDART_REROLL) {
			init_randarts();
			pline("All randarts have been re-initialized!");
			break;
		}

		if (obj->oartifact == ART_SKILL_RESET) {
			int tryct, i;
			tryct = 50000;
			i = 0;

			while (u.skills_advanced && tryct) {
				lose_last_spent_skill();
				i++;
				tryct--;
			}

			while (i) {
				u.weapon_slots++;  /* because every skill up costs one slot --Amy */
				i--;
			}

			Your("skills have been resetted.");
			break;
		}

		if (obj->oartifact == ART_BUILD_A_WALL) {
			int x, y;
			for (x = 0; x < COLNO; x++)
			  for (y = 0; y < ROWNO; y++) {
				register struct rm *lev;
				lev = &levl[x][y];
				if (!(lev->typ == ALTAR && (Is_astralevel(&u.uz) || Is_sanctum(&u.uz)) ) && !(lev->wall_info & W_NONDIGGABLE) && lev->typ != STAIRS && lev->typ != LADDER && ((x == u.ux) || (y == u.uy)) ) lev->typ = ROCKWALL;
			}
			pline("Build a wall, build a wall...");
			break;
		}

		if (obj->oartifact == ART_BLANKIT_NOW) {
			struct obj *otmp;
			if (CannotSelectItemsInPrompts) break;
			pline("You may remove the egotype from a piece of armor.");
armorspecchoice:
			otmp = getobj(allnoncount, "de-egotype");
			if(!otmp) {
				if (yn("Really exit with no object selected?") == 'y')
					pline("You just wasted the opportunity to de-egotype your armor.");
				else goto armorspecchoice;
				pline("Oh well, if you don't wanna...");
				exercise(A_WIS, FALSE);
				break;
			}
			if (otmp->oclass != ARMOR_CLASS) {
				pline("That's not a piece of armor, and therefore the attempt fails.");
				break;
			}
			if (!otmp->enchantment) {
				pline("There was no enchantment on the item to begin with.");
				break;
			}
			if (otmp) {
				long savewornmask;
				if (otmp->owornmask) setnotworn(otmp);
				otmp->enchantment = 0;
				pline("The item's egotype is gone. Be aware that if you were wearing it, the item has now been unequipped.");
			}

			break;
		}

		if (obj->oartifact == ART_ENTERTAINING_CLEAR) {
			int multiplegather = 0;
			register struct monst *nexusmon;
			for(nexusmon = fmon; nexusmon; nexusmon = nexusmon->nmon) {
				if (nexusmon && !nexusmon->mtame && !nexusmon->mpeaceful && !(u.usteed && (u.usteed == nexusmon) ) ) {
					mnexto(nexusmon);
					multiplegather++;
				}
			}
			if (multiplegather) pline("%d monsters were teleported to you!", multiplegather);
			else pline("Weird, nothing seems to have happened.");

			break;
		}

		if (obj->oartifact == ART_FREE_SKILL_SLOTS) {

			useupall(obj);
			u.weapon_slots += rnd(5);
			You("feel very skillful, and now have %d skill slots!", u.weapon_slots);
			return 1;

			break;
		}

		if (obj->oartifact == ART_MONEYSACK) {

			u.ugold += rnd(1000);
			Your("budget is extended!");
			break;
		}

		if (obj->oartifact == ART_JYL__NOT_XLATED_CALL_KEN) {

			u.ugold += rnd(500);
			You("sold some jewels and gained money.");
			break;
		}

		if (obj->oartifact == ART_KEY_TO_THE_GOLDEN_ITEMS) {

			register struct obj *goldenitem;
			if (CannotSelectItemsInPrompts) return 0;
goldenchoice:
			goldenitem = getobj(allowall, "turn into an artifact");
			if (!goldenitem) {
				if (yn("Really exit with no object selected?") == 'y')
					pline("You just wasted the opportunity to turn an item into an artifact.");
				else goto goldenchoice;
				pline("Oh well, if you don't wanna...");
				break;
			} else {
				if (evades_destruction(goldenitem)) {
					pline("That item is unique, and therefore nothing happens!");
					break;
				}
				if (goldenitem->oartifact || goldenitem->fakeartifact) {
					pline("That item is already an artifact, and therefore nothing happens!");
					break;
				}
				long savewornmask;

				savewornmask = goldenitem->owornmask;
				setworn((struct obj *)0, goldenitem->owornmask);

				goldenitem = mk_artifact(goldenitem, (aligntyp)A_NONE, TRUE);
				if (goldenitem && goldenitem->oartifact) {
					useupall(obj);

					setworn(goldenitem, savewornmask);

					pline("Success!");
					return 1;
				} else if (goldenitem) {
					setworn(goldenitem, savewornmask);
				}
			}
			break;
		}
		if (obj->oartifact == ART_KEY_TO_THE_GREEN_ITEMS) {

			register struct obj *greenitem;
			if (CannotSelectItemsInPrompts) return 0;
greenchoice:
				greenitem = getobj(allowall, "turn into a fake artifact");
				if (!greenitem) {
					if (yn("Really exit with no object selected?") == 'y')
						pline("You just wasted the opportunity to turn an item into an artifact.");
					else goto greenchoice;
					pline("Oh well, if you don't wanna...");
					break;
				} else {
					if (evades_destruction(greenitem)) {
						pline("That item is unique, and therefore nothing happens!");
						break;
					}
					if (greenitem->oartifact || greenitem->fakeartifact) {
						pline("That item is already an artifact, and therefore nothing happens!");
						break;
					}
					greenitem = turnintofakeartifact(greenitem);
					if (greenitem && greenitem->fakeartifact) {
						useupall(obj);
						if (greenitem->oclass == WEAPON_CLASS || greenitem->oclass == ARMOR_CLASS || greenitem->oclass == BALL_CLASS || greenitem->oclass == GEM_CLASS || greenitem->oclass == CHAIN_CLASS || greenitem->oclass == VENOM_CLASS || is_weptool(greenitem)) {
							greenitem->spe = rne(2);
							if (!rn2(2)) greenitem->spe += rne(2);
						}
						pline("Success!");
						return 1;
					}
				}

			break;
		}

		if (obj->oartifact == ART_AUTOSWITCH) {
			useupall(obj);
			pline("You carefully pull the switch...");
			if (!Blind) pline("The red status light goes out while the green light starts shining brightly!");
			pline("The switcher dissolves in your hands...");
			cure_nasty_traps();
			return 1;
			break;
		}

		if (obj->oartifact == ART_DEATH_TO_TRAPS) {

			register struct trap *ttmp;

			useupall(obj);

			int i, j;

		      for (i = 0; i <= COLNO; i++) for(j = 0; j <= ROWNO; j++) {

				if (isok(i, j) && ((ttmp = t_at(i, j)) != 0) ) {
				    if (ttmp->ttyp == MAGIC_PORTAL) continue;
				    if (ttmp->ttyp == ONE_WAY_PORTAL) continue;
					deltrap(ttmp);
				}

			}
			pline("Now the traps are dead.");

			return 1;
			break;
		}

		if (obj->oartifact == ART_GOING_DISPLAY) {
			DisplayLoss = 0L;
			Your("display goes again.");
			break;
		}

		if (obj->oartifact == ART_THIRD_NEXT_MISSION) {

			if (((u.uhave.amulet) && !u.freeplaymode) || CannotTeleport || (u.usteed && mon_has_amulet(u.usteed))) {
				pline("You shudder for a moment.");
				(void) safe_teleds_normalterrain(FALSE);
				break;
			}
			if (playerlevelportdisabled()) {
				pline("For some reason you resist the banishment!");
				break;
			}

			banishplayer();
			break;

		}

		if (obj->oartifact == ART_DEMO_CASE) {

			if (t_at(u.ux, u.uy)) {
				You("fail to lay the mine, because there's a trap already!");
				break;
			}
			{
				struct trap *ttrap;
				ttrap = maketrap(u.ux, u.uy, LANDMINE, 0, FALSE);
				if (ttrap && !ttrap->hiddentrap) {
					ttrap->tseen = 1;
					ttrap->madeby_u = 1;
				}
				You("drop something on the ground.");

				if (practicantterror) {
					pline("%s booms: 'Practicants are not allowed to lay mines! Now you pay 1000 zorkmids!'", noroelaname());
					fineforpracticant(1000, 0, 0);
				}

			}

			break;

		}

		if (obj->oartifact == ART_SEE_THE_ENTIRE_MAP) {
			boolean willdisappear = FALSE;
			if (!rn2(5)) {
				useupall(obj);
				willdisappear = TRUE;
			}
			if (level.flags.nommap) {
			    Your("mind is filled with crazy lines!");
			    if (FunnyHallu)
				pline("Wow!  Modern art.");
			    else
				Your("%s spins in bewilderment.", body_part(HEAD));
			    make_confused(HConfusion + rnd(30), FALSE);
			    if (!rn2(3)) badeffect();
			    if (willdisappear) return 1;
			    break;
			}
			do_mapping();

			if (willdisappear) return 1;
			break;

		}

		if (obj->oartifact == ART_OF_THE_ETHEREAL_EYE) {

			if (level.flags.nommap) {
			    Your("mind is filled with crazy lines!");
			    if (FunnyHallu)
				pline("Wow!  Modern art.");
			    else
				Your("%s spins in bewilderment.", body_part(HEAD));
			    make_confused(HConfusion + rnd(30), FALSE);
			    if (!rn2(3)) badeffect();
			    break;
			}
			do_mapping();

			break;

		}

		if (obj->oartifact == ART_BACKPACK_BOMBER) {
			struct obj *dynamite;
			dynamite = mksobj(STICK_OF_DYNAMITE, TRUE, FALSE, FALSE);
			if (dynamite) {
				if (dynamite->otyp != STICK_OF_DYNAMITE) delobj(dynamite);
				else {
					dynamite->dynamitekaboom = 1;
					dynamite->quan = 1;
					dynamite->owt = weight(dynamite);
					dropy(dynamite);
					attach_bomb_blow_timeout(dynamite, 0, 0);
					run_timers();
				}
			}

			break;

		}

		if (obj->oartifact == ART_DETONATIONS_MANTLE) {
			struct obj *dynamite;
			dynamite = mksobj(STICK_OF_DYNAMITE, TRUE, FALSE, FALSE);
			if (dynamite) {
				if (dynamite->otyp != STICK_OF_DYNAMITE) delobj(dynamite);
				else {
					u.detonationhack = TRUE;
					dynamite->dynamitekaboom = 1;
					dynamite->quan = 1;
					dynamite->owt = weight(dynamite);
					dropy(dynamite);
					attach_bomb_blow_timeout(dynamite, 0, 0);
					run_timers();
					u.detonationhack = FALSE;
				}
			}

			break;

		}

		if (obj->oartifact == ART_POPPY_S_STRIPED_TIGHTS) {
			struct obj *dynamite;
			dynamite = mksobj(STICK_OF_DYNAMITE, TRUE, FALSE, FALSE);
			if (dynamite) {
				if (dynamite->otyp != STICK_OF_DYNAMITE) delobj(dynamite);
				else {
					dynamite->dynamitekaboom = 1;
					dynamite->quan = 1;
					dynamite->owt = weight(dynamite);
					dropy(dynamite);
					attach_bomb_blow_timeout(dynamite, 0, 0);
					run_timers();
				}
			}

			break;

		}

		if (obj->oartifact == ART_LASERSHIT) {

			if (t_at(u.ux, u.uy)) {
				pline("There is a trap at your location, and therefore the attempt fails!");
				break;
			}
			{
				struct trap *ttrap;
				ttrap = maketrap(u.ux, u.uy, S_PRESSING_TRAP, 0, FALSE);
				if (ttrap && !ttrap->hiddentrap) {
					ttrap->tseen = 1;
					ttrap->madeby_u = 1;
				}
				You("laid a trap.");

				if (practicantterror) {
					pline("%s thunders: 'You shitty practicant lass! Your act of shitting up my laboratory will not be tolerated! Now you pay 5000 zorkmids and clean away your shit, got it?'", noroelaname());
					fineforpracticant(5000, 0, 0);
				}

			}

			break;

		}

		if (obj->oartifact == ART_ASSSLASHER_KATANA) {

			if (!flags.female) {
				change_sex();
				You("neuter yourself... but unfortunately playing as a neuter character isn't supported in this version, and therefore the area where you just cut off your penis grows into a neovagina instead.");
			}
			break;

		}

		if (obj->oartifact == ART_TZ__GLGG__AIV_FM__) {

			getdir(NULL);
			buzz(24,6,u.ux,u.uy,u.dx,u.dy); /* 24 = disintegration beam */

			break;

		}

		if (obj->oartifact == ART_MELUGAS_ROCKET) {

			getdir(NULL);
			buzz(20 + rn2(AD_SPC2),5,u.ux,u.uy,u.dx,u.dy); /* random breath */

			break;

		}

		if (obj->oartifact == ART_DOUBTLY_POISON) {

			getdir(NULL);
			buzz(26,10,u.ux,u.uy,u.dx,u.dy); /* 26 = poison blast */

			break;

		}

		if (obj->oartifact == ART_DENH_OBVIO) {

			getdir(NULL);
			buzz(16,6,u.ux,u.uy,u.dx,u.dy); /* 16 = poison gas */

			break;

		}

		if (obj->oartifact == ART_DWEEEEEEEAUWEAUW) {
			int dweaustrength = (GushLevel / 4);
			if (dweaustrength < 1) dweaustrength = 1;

			getdir(NULL);
			buzz(28,dweaustrength,u.ux,u.uy,u.dx,u.dy); /* 28 = solar beam */

			break;

		}

		if (obj->oartifact == ART_RAYSWANDIR) {

			getdir(NULL);
			buzz(20,6,u.ux,u.uy,u.dx,u.dy); /* 20 = magic missile */

			break;

		}

		if (obj->oartifact == ART_STREEEEEAM) {

			getdir(NULL);
			buzz(20,6,u.ux,u.uy,u.dx,u.dy); /* 20 = magic missile */

			break;

		}

		if (obj->oartifact == ART_VORPALITY_TEMPTATION) {

			register struct obj *acqo;

			useupall(obj);

			acqo = mksobj_at(POT_FULL_HEALING, u.ux, u.uy, TRUE, FALSE, FALSE);
			if (acqo) {
				acqo->bknown = acqo->known = TRUE;
				pline_The("artifact weapon dissolves, and a potion appeared at your %s!", makeplural(body_part(FOOT)));
			} else pline_The("artifact weapon dissolves, but somehow no potion appeared. Oh well.");

			break;
		}

		if (obj->oartifact == ART_GO_AWAY_TYPE_OF_ARMS) {
			register struct monst *typeofarms;

			useupall(obj);

		    	if (!getdir((char *)0)) break;
			if (!u.dx && !u.dy) {
				break;
			}
			if (!isok(u.ux + u.dx, u.uy + u.dy)) {
				pline("Invalid target location.");
				break;
			}
			typeofarms = m_at(u.ux + u.dx, u.uy + u.dy);
			if (typeofarms) {
				if (typeofarms->isshk) {
					useupall(obj);
					mongone(typeofarms);
					pline_The("shopkeeper was erased.");
					return 1;
				}
			}

			break;

		}

		if (obj->oartifact == ART_AVENGER_APPEARANCE) {

			int attempts = 0;
			register struct permonst *ptrZ;
			register struct monst *bossmon;

			useupall(obj);

newbossC:
			do {

				ptrZ = rndmonst();
				attempts++;
				if (attempts && (attempts % 10000 == 0)) u.mondiffhack++;
				if (!rn2(2000)) reset_rndmonst(NON_PM);

			} while ( (!ptrZ || (ptrZ && !( (ptrZ->geno & G_UNIQ) && (is_male(ptrZ)) ))) && attempts < 50000);

			if (ptrZ && ptrZ->geno & G_UNIQ && is_male(ptrZ)) {
				bossmon = makemon(ptrZ, u.ux, u.uy, NO_MM_FLAGS);
			}
			else if (rn2(50)) {
				attempts = 0;
				goto newbossC;
			}

			if (bossmon) {
				tamedog(bossmon, (struct obj *) 0, TRUE);
			}

			u.mondiffhack = 0;

newbossF:
			do {

				ptrZ = rndmonst();
				attempts++;
				if (attempts && (attempts % 10000 == 0)) u.mondiffhack++;
				if (!rn2(2000)) reset_rndmonst(NON_PM);

			} while ( (!ptrZ || (ptrZ && !( (ptrZ->geno & G_UNIQ) && (is_female(ptrZ)) ))) && attempts < 50000);

			if (ptrZ && ptrZ->geno & G_UNIQ && is_female(ptrZ)) {
				bossmon = makemon(ptrZ, u.ux, u.uy, NO_MM_FLAGS);
			}
			else if (rn2(50)) {
				attempts = 0;
				goto newbossF;
			}

			if (bossmon) {
				tamedog(bossmon, (struct obj *) 0, TRUE);
			}

			u.mondiffhack = 0;

			pline_The("avenger and his woman have appeared!");

			return 1;
			break;

		}

		if (obj->oartifact == ART_COMPLETE_RESET) {

			int wflvl = u.ulevel;
			if (wflvl < 1) wflvl = 1;
			register struct monst *mtmp, *mtmp2;
			int num = 0;
			int n;

			if (u.ulevel < 15) {
				pline("That doesn't work unless you're at least experience level 15.");
				break;
			}
			if (u.urexp < 2000000) {
				pline("That doesn't work unless you have at least 2 million score.");
				break;
			}
			/* uh-oh... */
			u.youaredead = 1;

			while (u.ulevel > 1) losexp("complete reset", TRUE, FALSE); /* set XL back to 1 */
			if (u.uhpmax < (urole.hpadv.infix + urace.hpadv.infix)) {
				u.uhpmax = urole.hpadv.infix + urace.hpadv.infix;
				if (Role_if(PM_DQ_SLIME) && Race_if(PM_PLAYER_SLIME)) u.uhpmax += 20;
				if (u.uhp < u.uhpmax) u.uhp = u.uhpmax;
			}
			if (!tech_known(T_RESTORE_LIFE_LEVELS)) {
			    	learntech(T_RESTORE_LIFE_LEVELS, FROMOUTSIDE, 1);
			}
			techdrainrll();
			dataskilldecrease(); /* set training of all skills back to 0 */
			for (n = 0; n < MAXSPELL && spellid(n) != NO_SPELL; n++) { /* lose all spells */
				spellid(n) = NO_SPELL;
			}
			resettechs(); /* +rnz(100k) timeout for all techs */
			u.urexp = 0; /* reset score to 0 */

			/* game over, unless you have life saving */
			killer = "a complete reset";
			killer_format = KILLED_BY;
			done(DIED);
			u.youaredead = 0;

			/* world fall, but bosses aren't immune and higher-level monsters only have 50% chance of surviving */
			for (mtmp = fmon; mtmp; mtmp = mtmp2) {
				mtmp2 = mtmp->nmon;
				if ( ((mtmp->m_lev < wflvl) || (!rn2(2) && mtmp->m_lev < (2 * wflvl))) ) {
					mondead(mtmp);
					num++;
					}
			}
			pline("Eliminated %d monster%s.", num, plur(num));

			break;

		}

		if (obj->oartifact == ART_CURSE_PURIFY) {

			useupall(obj);
			{
				register struct obj *tbunc;

				for (tbunc = invent; tbunc; tbunc = tbunc->nobj) {
#ifdef GOLDOBJ
					/* gold isn't subject to cursing and blessing */
					if (tbunc->oclass == COIN_CLASS) continue;
#endif
					uncurse(tbunc, TRUE);
				}
			}
			Your("inventory has been purged from curses.");

			return 1;
			break;

		}

		if (obj->oartifact == ART_ROTATE_ME) {
			play_blackjack(TRUE);
			break;

		}

		if (obj->oartifact == ART_CASSERINO) {
			play_blackjack(TRUE);
			break;

		}

		if (obj->oartifact == ART_YOHUALLI_TEZCATL) {
		    make_sick(0L, (char *) 0, FALSE, SICK_ALL);
		    make_blinded(0L,FALSE);
		    make_stunned(0L,TRUE);
		    make_confused(0L,TRUE);
		    (void) make_hallucinated(0L,FALSE,0L);
		    make_numbed(0L,TRUE);
		    make_feared(0L,TRUE);
		    make_frozen(0L,TRUE);
		    make_burned(0L,TRUE);
		    make_dimmed(0L,TRUE);
			break;

		}

		if (obj->oartifact == ART_LILLY_S_SECRET_AGENCY) {

			if (In_endgame(&u.uz)) {
				pline("The documents are unavailable on the planes!");
				break;
			}

			register struct monst *offmon;
			struct obj *rosafootwear;
			int mattries = 0;
			while (uarmf && mattries++ < 50000) {
				if ((offmon = makemon(&mons[PM_LILLY], 0, 0, NO_MM_FLAGS)) != 0) {
					offmon->mpeaceful = TRUE;
					offmon->mfrenzied = FALSE;
					rosafootwear = obj;
					setnotworn(rosafootwear);
					freeinv(rosafootwear);
					(void) mpickobj(offmon, rosafootwear, FALSE);
					u_teleport_monC(offmon, FALSE);
					mattries = 50001;
				}
			}
			rolerecursioneffect();

			pline("You've exchanged your documents with Lilly...");
			pline("...and apparently she was a %s, so that's what you are now!", (flags.female && urole.name.f) ? urole.name.f : urole.name.m);

			break;

		}

		if (obj->oartifact == ART_GOT_THAT_STARWARS_ENTRANCE) {
			if (!u.greencrossopen) {
				u.greencrossopen = TRUE;
				pline("The Green Cross subdungeon is now open!");
			} else pline("The Green Cross subdungeon was already open.");
			break;
		}

		if (obj->oartifact == ART_WAY_TOO_SOFT) {
			litroomlite(FALSE);

			int i, j, bd = 2;
			struct monst *mtmp;

			for(i = -bd; i <= bd; i++) for(j = -bd; j <= bd; j++) {
				if (!isok(u.ux + i, u.uy + j)) continue;
				if ((mtmp = m_at(u.ux + i, u.uy + j)) != 0) {
					wakeup(mtmp); /* monster becomes hostile */
					mtmp->mcansee = 0;
					mtmp->mblinded = rnd(20);
					pline("%s is blinded!", Monnam(mtmp));
				}

			}
			break;

		}

		if (obj->oartifact == ART_CALLGIRL) {
			struct permonst *shoe = 0;
			int attempts = 0;
			struct monst *shoemonst;

			do {
				shoe = rndmonst();
				attempts++;
				if (attempts && (attempts % 10000 == 0)) u.mondiffhack++;
				if (!rn2(2000)) reset_rndmonst(NON_PM);

			} while ( (!shoe || (shoe && !(shoe->msound == MS_SHOE))) && attempts < 50000);

			if (shoe && (shoe->msound == MS_SHOE) ) {
				pline("A shoe appears from nowhere!");
				shoemonst = makemon(shoe, u.ux, u.uy, NO_MM_FLAGS);
				if (shoemonst) (void) tamedog(shoemonst, (struct obj *) 0, TRUE);
			} else if (shoe) {
				pline("Hmm... you expected a shoe, but some other monster appeared instead!");
				shoemonst = makemon(shoe, u.ux, u.uy, NO_MM_FLAGS);
				if (shoemonst) (void) tamedog(shoemonst, (struct obj *) 0, TRUE);
			} else pline("Somehow, it failed... :(");

			u.mondiffhack = 0;

			break;
		}

		break;
	case CHOCOLATE_CREATION:

		{
			if (obj->oartifact == ART_QUADRATIC_PRACTIC_BANG_BAG) {
				register struct obj *bangbag;
				if (CannotSelectItemsInPrompts) return 0;
				pline("You need to pick a scroll to use as raw material.");
bangbagchoice:
				bangbag = getobj(allowall, "use as raw material");
				if (!bangbag) {
					if (yn("Really exit with no object selected?") == 'y')
						pline("You just wasted the opportunity to create chocolate.");
					else goto bangbagchoice;
					pline("Oh well, if you don't wanna...");
					break;
				} else {
					if (bangbag->oclass != SCROLL_CLASS) {
						pline("That isn't a scroll! The attempt fails.");
						break;
					}
#ifdef MAIL
					if (bangbag->otyp == SCR_MAIL) {
						pline("Cheater. Your mail goes up in flames.");
						delobj(bangbag);
						break;
					}
#endif
					if (evades_destruction(bangbag)) {
						pline("Yeah, you wish you could use a scroll that doesn't disappear.");
						break;
					}

					if (bangbag->oclass == SCROLL_CLASS) {
						if (bangbag->quan > 1) {
							bangbag->quan -= 1;
							bangbag->owt = weight(bangbag);
						} else {
							useupall(bangbag);
						}
					}

				}

			}

			struct obj *uchocitem;

			uchocitem = mksobj(CHOCOLATE, TRUE, FALSE, FALSE);
			if (uchocitem) {
				uchocitem->quan = 1;
				uchocitem->known = uchocitem->dknown = uchocitem->bknown = uchocitem->rknown = 1;
				uchocitem->owt = weight(uchocitem);
				dropy(uchocitem);
				stackobj(uchocitem);
			}
			uchocitem = mksobj(CHOCOEGG, TRUE, FALSE, FALSE);
			if (uchocitem) {
				uchocitem->quan = 1;
				uchocitem->known = uchocitem->dknown = uchocitem->bknown = uchocitem->rknown = 1;
				uchocitem->owt = weight(uchocitem);
				dropy(uchocitem);
				stackobj(uchocitem);
			}
			pline("A christmas present may be waiting for you on the floor!");
		}

	    break;
	case SUMMON_UNDEAD:
	{
		int sumundflags = 0; /* 0 = always try to tame it */
		if (obj && obj->oartifact == ART_MAYA_S_CHANNELING_COSTUME) sumundflags = 1;

	    if (u.uluck < -9) {
		u.uhp -= rn2(20) + 5;
		pline_The("Hand claws you with its icy nails!");
		if (u.uhp <= 0) {
		    u.youaredead = 1;
		    killer_format = KILLED_BY;
		    killer="the Hand of Vecna";
		    done(DIED);
		    u.youaredead = 0;
		}
	    }
	    summon_loop = rn2(4) + 4;
	    pline("Creatures from the grave surround you!");

		if (Aggravate_monster) {
			u.aggravation = 1;
			reset_rndmonst(NON_PM);
		}

	    do {
		switch (rn2(6) + 1) {
		    case 1:
			pm = mkclass(S_VAMPIRE, 0);
			break;
		    case 2:
		    case 3:
			pm = mkclass(S_ZOMBIE, 0);
			break;
		    case 4:
			pm = mkclass(S_MUMMY, 0);
			break;
		    case 5:
			pm = mkclass(S_GHOST, 0);
			break;
		    default:
			pm = mkclass(S_WRAITH, 0);
			break;
		}

		if (sumundflags == 1) {
			if (rn2(5)) mtmp = makemon(pm, u.ux, u.uy, MM_ANGRY);
			else {
				mtmp = makemon(pm, u.ux, u.uy, NO_MM_FLAGS);
				if (!rn2(20)) {
				      if ((mtmp2 = tamedog(mtmp, (struct obj *)0, FALSE)) != 0) {
						mtmp = mtmp2;
						mtmp->mtame = 30;
					}
				} else {
					if (!mtmp->mfrenzied) mtmp->mpeaceful = TRUE;
				}
			}
		} else {
			mtmp = makemon(pm, u.ux, u.uy, NO_MM_FLAGS);
		      if ((mtmp2 = tamedog(mtmp, (struct obj *)0, FALSE)) != 0) {
				mtmp = mtmp2;
				mtmp->mtame = 30;
			}
		}

		summon_loop--;
	    } while (summon_loop);

		u.aggravation = 0;

	    /* Tsk,tsk.. */
	    adjalign(-3);
	    u.uluck -= 3;
	}
	    break;
	case PROT_POLY:
	    You_feel("more observant.");
	    rescham();
	    break;
	case SUMMON_FIRE_ELEMENTAL:
	    pm = &mons[PM_FIRE_ELEMENTAL];
	    mtmp = makemon(pm, u.ux, u.uy, NO_MM_FLAGS);
   
	    pline("You summon an elemental.");
   
	    if ((mtmp2 = tamedog(mtmp, (struct obj *)0, FALSE) ) != 0)
			mtmp = mtmp2;
	    mtmp->mtame = 30;
	    break;
	case SUMMON_WATER_ELEMENTAL:
	    pm = &mons[PM_WATER_ELEMENTAL];
	    mtmp = makemon(pm, u.ux, u.uy, NO_MM_FLAGS);
   
	    pline("You summon an elemental.");
	    
	    if ((mtmp2 = tamedog(mtmp, (struct obj *)0, FALSE) ) != 0)
			mtmp = mtmp2;
	    mtmp->mtame = 30;
	    break;
	case OBJ_DETECTION:
		(void)object_detect(obj, 0, FALSE);
		break;
	case CREATE_PORTAL: 
		if (playerlevelportdisabled()) {
			You("can't branchport!");
			break;
		}
				{
	    int i, num_ok_dungeons, last_ok_dungeon = 0;
	    d_level newlev;
	    extern int n_dgns; /* from dungeon.c */
	    winid tmpwin = create_nhwindow(NHW_MENU);
	    anything any;

	    any.a_void = 0;	/* set all bits to zero */
	    if (Is_blackmarket(&u.uz) && *u.ushops) {
		You_feel("very disoriented for a moment.");
		destroy_nhwindow(tmpwin);
		break;
	    }
	    start_menu(tmpwin);
	    /* use index+1 (cant use 0) as identifier */
	    for (i = num_ok_dungeons = 0; i < n_dgns; i++) {
		if (!dungeons[i].dunlev_ureached) continue;

		/* prevent player from ch3ating past the invocation ritual in wonderland mode --Amy */
		if (flags.wonderland && !achieve.perform_invocation) {
			if (!strcmp(dungeons[i].dname, "Yendorian Tower")) continue;
			if (!strcmp(dungeons[i].dname, "Forging Chamber")) continue;
			if (!strcmp(dungeons[i].dname, "Dead Grounds")) continue;
			if (!strcmp(dungeons[i].dname, "Ordered Chaos")) continue;
			if (!strcmp(dungeons[i].dname, "Resting Zone TA")) continue;
			if (!strcmp(dungeons[i].dname, "Resting Zone TB")) continue;
			if (!strcmp(dungeons[i].dname, "Resting Zone TC")) continue;
			if (!strcmp(dungeons[i].dname, "Resting Zone TD")) continue;
			if (!strcmp(dungeons[i].dname, "Resting Zone TE")) continue;
			if (!strcmp(dungeons[i].dname, "Resting Zone TF")) continue;
			if (!strcmp(dungeons[i].dname, "Resting Zone TG")) continue;
			if (!strcmp(dungeons[i].dname, "Resting Zone TH")) continue;
			if (!strcmp(dungeons[i].dname, "Resting Zone TI")) continue;
			if (!strcmp(dungeons[i].dname, "Resting Zone TJ")) continue;
		}
		any.a_int = i+1;
		add_menu(tmpwin, NO_GLYPH, &any, 0, 0, ATR_NONE,
			 dungeons[i].dname, MENU_UNSELECTED);
		num_ok_dungeons++;
		last_ok_dungeon = i;
	    }
	    end_menu(tmpwin, "Open a portal to which dungeon?");
	    if (num_ok_dungeons > 1) {
		/* more than one entry; display menu for choices */
		menu_item *selected;
		int n;

		n = select_menu(tmpwin, PICK_ONE, &selected);
		if (n <= 0) {
		    destroy_nhwindow(tmpwin);
		    goto nothing_special;
		}
		i = selected[0].item.a_int - 1;
		free((void *)selected);
	    } else
		i = last_ok_dungeon;	/* also first & only OK dungeon */
	    destroy_nhwindow(tmpwin);

	    /*
	     * i is now index into dungeon structure for the new dungeon.
	     * Find the closest level in the given dungeon, open
	     * a use-once portal to that dungeon and go there.
	     * The closest level is either the entry or dunlev_ureached.
	     */
	    newlev.dnum = i;
	    if(dungeons[i].depth_start >= depth(&u.uz))
		newlev.dlevel = dungeons[i].entry_lev;
	    else
		newlev.dlevel = dungeons[i].dunlev_ureached;
	    if((u.uhave.amulet && !u.freeplaymode) || CannotTeleport || In_endgame(&u.uz) || (u.usteed && mon_has_amulet(u.usteed)) || In_endgame(&newlev) ||
	       newlev.dnum == u.uz.dnum) {
		You_feel("very disoriented for a moment.");
	    } else {
		if(!Blind) You("are surrounded by a shimmering sphere!");
		else You_feel("weightless for a moment.");
		if (practicantterror) {
			pline("%s thunders: 'That's not an allowed form of transportation! Are you really too lazy to take the elevator or the stairs? Well wait, I'll ground you for that offense. And additionally you also pay 10000 zorkmids to me!'", noroelaname());
			fineforpracticant(10000, 0, 0);
			NoReturnEffect += rnz(10000);

		}
		u.cnd_branchportcount++;
		goto_level(&newlev, FALSE, FALSE, FALSE);
	    }
	    if (obj && obj->oartifact == ART_BIZARRO_ORGASMATRON) {
		if ((u.bizarrotries > 2) && !inertiaprotection()) {
			u.uprops[DEAC_FAST].intrinsic += ((u.bizarrotries - 2) * 500);
			pline("Due to overexertion and too many orgasms, you feel very lethargic...");
			pline(u.inertia ? "You feel even slower." : "You slow down to a crawl.");
			u.inertia += ((u.bizarrotries - 2) * 500);

		}
		u.bizarrotries++;
	    }
	    break;
	  }
	case ENLIGHTENING:

	    if (!powerfulimplants() && obj && obj->oartifact == ART_SAATUSPLEASE) curse(obj);

	    enlightenment(0, 1);
	    break;
	case CREATE_AMMO: {
	    struct obj *otmp = mksobj(ARROW, TRUE, FALSE, FALSE);

	    if (!otmp) goto nothing_special;
	    otmp->blessed = obj->blessed;
	    otmp->cursed = obj->cursed;
	    otmp->bknown = obj->bknown;
	    if (obj->blessed) {
		if (otmp->spe < 0) otmp->spe = 0;
		otmp->quan += rnd(10);
	    } else if (obj->cursed) {
		if (otmp->spe > 0) otmp->spe = 0;
	    } else
		otmp->quan += rnd(5);
	    otmp->owt = weight(otmp);
	    otmp = hold_another_object(otmp, "Suddenly %s out.",
				       aobjnam(otmp, "fall"), (const char *)0);
	    break;
	case OBJECT_DET:
		object_detect(obj, 0, FALSE);
		artifact_detect(obj);
		break;
	case PHASING:   /* Walk through walls and stone like a xorn */
        if (Passes_walls) goto nothing_special;
	    if (oart == &artilist[ART_IRON_BALL_OF_LIBERATION]) {
		if (Punished && (obj != uball)) {
		    unpunish(); /* Remove a mundane heavy iron ball */
		}
		
		if (!Punished) {
		    setworn(mkobj(CHAIN_CLASS, TRUE, FALSE), W_CHAIN);
		    setworn(obj, W_BALL);
		    /*uball->spe = 1;*/
		    if (!u.uswallow) {
			placebc();
			if (Blind) set_bc(1);	/* set up ball and chain variables */
			newsym(u.ux,u.uy);		/* see ball&chain if can't see self */
		    }
		    Your("%s chains itself to you!", xname(obj));
		}
	    }
        if (!FunnyHallu) {    
            Your("body begins to feel less solid.");
        } else {
            You_feel("one with the spirit world.");
        }
        incr_itimeout(&Phasing, (50 + rnd(100)));
        obj->invoketimer += Phasing; /* Time begins after phasing ends */
        break;
	  }
	}
    } else {
	long eprop = (u.uprops[oart->inv_prop].extrinsic ^= W_ARTI),
	     iprop = u.uprops[oart->inv_prop].intrinsic;
	boolean on = (eprop & W_ARTI) != 0; /* true if invoked prop just set */

	if (obj->oartifact >= ART_ORB_OF_DETECTION && !is_quest_artifact(obj)) {
		pline("Tapping into the powers of artifacts that don't belong to you is dangerous.");
		contaminate(rnz(100), TRUE);
		increasesanity(rnz(100));
		adjalign(-rnz(100));
	}

	if(on && obj->invoketimer > monstermoves) {
	    /* the artifact is tired :-) */
	    u.uprops[oart->inv_prop].extrinsic ^= W_ARTI;
	    You_feel("that %s %s ignoring you.",
		     the(xname(obj)), otense(obj, "are"));
	    /* can't just keep repeatedly trying */
	    obj->invoketimer += (long) d(3,10);
	    if (!rn2(5)) obj->invoketimer += (long) rnz(100);
	    return 1;
	} else if(!on) {
	    /* when turning off property, determine downtime */
	    /* arbitrary for now until we can tune this -dlc */
	    obj->invoketimer = monstermoves + artitimeout;
	    use_skill(P_SQUEAKING, rnd(10));
	}

	if ((eprop & ~W_ARTI) || iprop) {
nothing_special:
	    /* you had the property from some other source too */
	    if (carried(obj))
		You_feel("a surge of power, but nothing seems to happen.");
	    return 1;
	}
	switch(oart->inv_prop) {
	case CONFLICT:
	    if(on) You_feel("like a rabble-rouser.");
	    else You_feel("the tension decrease around you.");
	    break;
	case LEVITATION:
	    if(on) {
		float_up();
		spoteffects(FALSE);
	    } else (void) float_down(I_SPECIAL|TIMEOUT, W_ARTI);
	    break;
	case INVIS:
	    if (BInvis || Blind) goto nothing_special;
	    newsym(u.ux, u.uy);
	    if (on)
		    Your("body takes on a %s transparency...",
			 FunnyHallu ? "normal" : "strange");
	    else
		    Your("body seems to unfade...");
	    break;
	}
    }

    return 1;
}

/*
 * Artifact is dipped into water
 * -1 not handled here (not used up here)
 *  0 no effect but used up
 *  else return
 *  AD_FIRE, etc.
 *  Note caller should handle what happens to the medium in these cases.
 *      This only prints messages about the actual artifact.
 */

int
artifact_wet(obj, silent)
struct obj *obj;
boolean silent;
{
	 if (!obj->oartifact) return (-1);
	 switch (artilist[(int) (obj)->oartifact].attk.adtyp) {
		 case AD_FIRE:
			 if (!silent) {
				pline("A cloud of steam rises.");
				pline("%s is untouched.", The(xname(obj)));
			 }
			 return (AD_FIRE);
		 case AD_COLD:
			 if (!silent) {
				pline("Icicles form and fall from the freezing %s.",
			             the(xname(obj)));
			 }
			 return (AD_COLD);
		 case AD_ELEC:
			 if (!silent) {
				pline_The("humid air crackles with electricity from %s.",
						the(xname(obj)));
			 }
			 return (AD_ELEC);
		 case AD_DRLI:
			 if (!silent) {
				pline("%s absorbs the water!", The(xname(obj)));
			 }
			 return (AD_DRLI);
		 default:
			 break;
	}
	return (-1);
}

/* WAC return TRUE if artifact is always lit
 * Amy note: if the weapon becomes lit when wielded, make sure to add code to wield.c!!! */
boolean
artifact_light(obj)
    struct obj *obj;
{
    return get_artifact(obj) && (obj->oartifact == ART_SUNSWORD ||
	    obj->oartifact == ART_SUNSPIKE ||
	    obj->oartifact == ART_HOLY_SPEAR_OF_LIGHT ||
	    obj->oartifact == ART_RADIANT_WARDEN ||
	    obj->oartifact == ART_SUNSCREEN ||
	    obj->oartifact == ART_SUNTINOPENER ||
	    obj->oartifact == ART_MORNINGSTAR_OF_DAWN ||
	    obj->oartifact == ART_SUNRUBBERHOSE ||
	    obj->oartifact == ART_CANDLE_OF_ETERNAL_FLAME);
}

/* KMH -- Talking artifacts are finally implemented */
void
arti_speak(obj)
    struct obj *obj;
{
	if (!obj) {
		impossible("arti_speak called with no valid object");
		return;
	}

	register const struct artifact *oart = get_artifact(obj);
	const char *line;
	char buf[BUFSZ];


	/* Is this a speaking artifact? */
	if (!oart || !(oart->spfx & SPFX_SPEAK))
		return;

	line = getrumor(bcsign(obj), buf, TRUE);
	if (!*line)
		line = "Slash'EM rumors file closed for renovation.";
	pline("%s:", Tobjnam(obj, "whisper"));
	verbalize("%s", line);
	return;
}

boolean
artifact_has_invprop(otmp, inv_prop)
struct obj *otmp;
/*uchar*/int inv_prop;
{
	const struct artifact *arti = get_artifact(otmp);

	return((boolean)(arti && (arti->inv_prop == inv_prop)));
}

/* Return the price sold to the hero of a given artifact or unique item */
long
arti_cost(otmp)
struct obj *otmp;
{
	if (!otmp->oartifact)
	    return ((long)objects[otmp->otyp].oc_cost);
	else if (artilist[(int) otmp->oartifact].cost)
	    return (artilist[(int) otmp->oartifact].cost);
	else
	    return (100L * (long)objects[otmp->otyp].oc_cost);
}

static const char *random_seasound[] = {
	"distant waves",
	"distant surf",
	"the distant sea",
	"the call of the ocean",
	"waves against the shore",
	"flowing water",
	"the sighing of waves",
	"quarrelling gulls",
	"the song of the deep",
	"rumbling in the deeps",
	"the singing of Eidothea",
	"the laughter of the protean nymphs",
	"rushing tides",
	"the elusive sea change",
	"the silence of the sea",
	"the passage of the albatross",
	"dancing raindrops",
	"coins rolling on the seabed",
	"treasure galleons crumbling in the depths",
	"waves lapping against a hull"
};

/* Polymorph obj contents */
void
arti_poly_contents(obj)
    struct obj *obj;
{
    struct obj *dobj = 0;  /*object to be deleted*/
    struct obj *otmp;
	You_hear("%s.",random_seasound[rn2(SIZE(random_seasound))]);
	for (otmp = obj->cobj; otmp; otmp = otmp->nobj){
		if (dobj) {
			delobj(dobj);
			dobj = 0;
		}
		if(!obj_resists(otmp, 5, 95) && !stack_too_big(otmp) ){
			/* KMH, conduct */
			u.uconduct.polypiles++;
			/* any saved lock context will be dangerously obsolete */
			if (Is_box(otmp)) (void) boxlock(otmp, obj);

			if (obj_shudders(otmp)) {
				dobj = otmp;
			}
			else otmp = poly_obj(otmp, STRANGE_OBJECT, TRUE);
		}
	}
	if (dobj) {
		delobj(dobj);
		dobj = 0;
	}
}

int
find_wildtalentartifact()
{
	int artifactnumber = artilist[ART_ELLI_S_PSEUDOBAND_OF_POS].otyp;
	return artifactnumber;
}

int
find_prostituteartifact()
{
	int artifactnumber = artilist[ART_HIGHEST_FEELING].otyp;
	return artifactnumber;
}

int
find_kurwaartifact()
{
	int artifactnumber = artilist[ART_LORSKEL_S_INTEGRITY].otyp;
	return artifactnumber;
}

/* Function that adds or removes a random intrinsic from the player. --Amy */
void
intrinsicgainorloss(inttype)
int inttype; /* 0 = random, 1 = always gain an intrinsic, 2 = always lose an intrinsic */
{
	register boolean intloss = rn2(2);

	boolean hasmadeachange = 0;
	int tryct = 0;

retrytrinsic:
	if (!rn2(5)) intloss = rn2(2);

	if (inttype == 1) intloss = FALSE;
	if (inttype == 2) intloss = TRUE;

	if (rn2(4)) { /* ones that can easily be gained by eating things */
		switch (rnd(16)) {

			case 1:
				if (intloss) {
					if (HFire_resistance & INTRINSIC) {
						HFire_resistance &= ~INTRINSIC;
						You_feel("warmer.");
						hasmadeachange = 1;
					}
					if (HFire_resistance & TIMEOUT) {
						HFire_resistance &= ~TIMEOUT;
						You_feel("warmer.");
						hasmadeachange = 1;
					}
				} else {
					if(!(HFire_resistance & FROMOUTSIDE)) {
						You(FunnyHallu ? "be chillin'." : "feel a momentary chill.");
						HFire_resistance |= FROMOUTSIDE;
						hasmadeachange = 1;
					}
				}
				break;
			case 2:
				if (intloss) {
					if (HTeleportation & INTRINSIC) {
						HTeleportation &= ~INTRINSIC;
						You_feel("less jumpy.");
						hasmadeachange = 1;
					}
					if (HTeleportation & TIMEOUT) {
						HTeleportation &= ~TIMEOUT;
						You_feel("less jumpy.");
						hasmadeachange = 1;
					}
				} else {
					if(!(HTeleportation & FROMOUTSIDE)) {
						You_feel(FunnyHallu ? "diffuse." : "very jumpy.");
						HTeleportation |= FROMOUTSIDE;
						hasmadeachange = 1;
					}
				}
				break;
			case 3:
				if (intloss) {
					if (HPoison_resistance & INTRINSIC) {
						HPoison_resistance &= ~INTRINSIC;
						You_feel("a little sick!");
						hasmadeachange = 1;
					}
					if (HPoison_resistance & TIMEOUT) {
						HPoison_resistance &= ~TIMEOUT;
						You_feel("a little sick!");
						hasmadeachange = 1;
					}
				} else {
					if(!(HPoison_resistance & FROMOUTSIDE)) {
						You_feel(Poison_resistance ? "especially healthy." : "healthy.");
						HPoison_resistance |= FROMOUTSIDE;
						hasmadeachange = 1;
					}
				}
				break;
			case 4:
				if (intloss) {
					if (HTelepat & INTRINSIC) {
						HTelepat &= ~INTRINSIC;
						Your("senses fail!");
						hasmadeachange = 1;
					}
					if (HTelepat & TIMEOUT) {
						HTelepat &= ~TIMEOUT;
						Your("senses fail!");
						hasmadeachange = 1;
					}
				} else {
					if(!(HTelepat & FROMOUTSIDE)) {
						You_feel(FunnyHallu ? "in touch with the cosmos." : "a strange mental acuity.");
						HTelepat |= FROMOUTSIDE;
						hasmadeachange = 1;
					}
				}
				break;
			case 5:
				if (intloss) {
					if (HCold_resistance & INTRINSIC) {
						HCold_resistance &= ~INTRINSIC;
						You_feel("cooler.");
						hasmadeachange = 1;
					}
					if (HCold_resistance & TIMEOUT) {
						HCold_resistance &= ~TIMEOUT;
						You_feel("cooler.");
						hasmadeachange = 1;
					}
				} else {
					if(!(HCold_resistance & FROMOUTSIDE)) {
						You_feel("full of hot air.");
						HCold_resistance |= FROMOUTSIDE;
						hasmadeachange = 1;
					}
				}
				break;
			case 6:
				if (intloss) {
					if (HInvis & INTRINSIC) {
						HInvis &= ~INTRINSIC;
						You_feel("paranoid.");
						hasmadeachange = 1;
					}
					if (HInvis & TIMEOUT) {
						HInvis &= ~TIMEOUT;
						You_feel("paranoid.");
						hasmadeachange = 1;
					}
				} else {
					if(!(HInvis & FROMOUTSIDE)) {
						You_feel("less visible.");
						HInvis |= FROMOUTSIDE;
						hasmadeachange = 1;
					}
				}
				break;
			case 7:
				if (intloss) {
					if (HSee_invisible & INTRINSIC) {
						HSee_invisible &= ~INTRINSIC;
						You("%s!", FunnyHallu ? "tawt you taw a puttie tat" : "thought you saw something");
						hasmadeachange = 1;
					}
					if (HSee_invisible & TIMEOUT) {
						HSee_invisible &= ~TIMEOUT;
						You("%s!", FunnyHallu ? "tawt you taw a puttie tat" : "thought you saw something");
						hasmadeachange = 1;
					}
				} else {
					if(!(HSee_invisible & FROMOUTSIDE)) {
						You_feel("your vision sharpen.");
						HSee_invisible |= FROMOUTSIDE;
						hasmadeachange = 1;
					}
				}
				break;
			case 8:
				if (intloss) {
					if (HFast & INTRINSIC) {
						HFast &= ~INTRINSIC;
						You_feel("slower.");
						hasmadeachange = 1;
					}
					if (HFast & TIMEOUT) {
						HFast &= ~TIMEOUT;
						You_feel("slower.");
						hasmadeachange = 1;
					}
				} else {
					if(!(HFast & FROMOUTSIDE)) {
						You_feel("faster.");
						HFast |= FROMOUTSIDE;
						hasmadeachange = 1;
					}
				}
				break;
			case 9:
				if (intloss) {
					if (HAggravate_monster & INTRINSIC) {
						HAggravate_monster &= ~INTRINSIC;
						You_feel("less attractive.");
						hasmadeachange = 1;
					}
					if (HAggravate_monster & TIMEOUT) {
						HAggravate_monster &= ~TIMEOUT;
						You_feel("less attractive.");
						hasmadeachange = 1;
					}
				} else {
					if(!(HAggravate_monster & FROMOUTSIDE)) {
						You_feel("monsters setting up portals.");
						HAggravate_monster |= FROMOUTSIDE;
						hasmadeachange = 1;
					}
				}
				break;
			case 10:
				if (intloss) {
					if (HSleep_resistance & INTRINSIC) {
						HSleep_resistance &= ~INTRINSIC;
						You_feel("tired all of a sudden.");
						hasmadeachange = 1;
					}
					if (HSleep_resistance & TIMEOUT) {
						HSleep_resistance &= ~TIMEOUT;
						You_feel("tired all of a sudden.");
						hasmadeachange = 1;
					}
				} else {
					if(!(HSleep_resistance & FROMOUTSIDE)) {
						You_feel("wide awake.");
						HSleep_resistance |= FROMOUTSIDE;
						hasmadeachange = 1;
					}
				}
				break;
			case 11:
				if (intloss) {
					if (HDisint_resistance & INTRINSIC) {
						HDisint_resistance &= ~INTRINSIC;
						You_feel("like you're going to break apart.");
						hasmadeachange = 1;
					}
					if (HDisint_resistance & TIMEOUT) {
						HDisint_resistance &= ~TIMEOUT;
						You_feel("like you're going to break apart.");
						hasmadeachange = 1;
					}
				} else {
					if(!(HDisint_resistance & FROMOUTSIDE)) {
						You_feel(FunnyHallu ? "totally together, man." : "very firm.");
						HDisint_resistance |= FROMOUTSIDE;
						hasmadeachange = 1;
					}
				}
				break;
			case 12:
				if (intloss) {
					if (HShock_resistance & INTRINSIC) {
						HShock_resistance &= ~INTRINSIC;
						You_feel("like someone has zapped you.");
						hasmadeachange = 1;
					}
					if (HShock_resistance & TIMEOUT) {
						HShock_resistance &= ~TIMEOUT;
						You_feel("like someone has zapped you.");
						hasmadeachange = 1;
					}
				} else {
					if(!(HShock_resistance & FROMOUTSIDE)) {
						if (FunnyHallu)
							You_feel("grounded in reality.");
						else
							Your("health currently feels amplified!");
						HShock_resistance |= FROMOUTSIDE;
						hasmadeachange = 1;
					}
				}
				break;
			case 13:
				if (intloss) {
					if (HTeleport_control & INTRINSIC) {
						HTeleport_control &= ~INTRINSIC;
						You_feel("unable to control where you're going.");
						hasmadeachange = 1;
					}
					if (HTeleport_control & TIMEOUT) {
						HTeleport_control &= ~TIMEOUT;
						You_feel("unable to control where you're going.");
						hasmadeachange = 1;
					}
				} else {
					if(!(HTeleport_control & FROMOUTSIDE)) {
						You_feel(FunnyHallu ? "centered in your personal space." : "in control of yourself.");
						HTeleport_control |= FROMOUTSIDE;
						hasmadeachange = 1;
					}
				}
				break;
			case 14:
				if (intloss) {
					if (HAcid_resistance & INTRINSIC) {
						HAcid_resistance &= ~INTRINSIC;
						You_feel("worried about corrosion!");
						hasmadeachange = 1;
					}
					if (HAcid_resistance & TIMEOUT) {
						HAcid_resistance &= ~TIMEOUT;
						You_feel("worried about corrosion!");
						hasmadeachange = 1;
					}
				} else {
					if(!(HAcid_resistance & FROMOUTSIDE)) {
						You(FunnyHallu ? "wanna do more acid!" : "feel less afraid of corrosives.");
						HAcid_resistance |= FROMOUTSIDE;
						hasmadeachange = 1;
					}
				}
				break;
			case 15:
				{
				int foopathynumber = rnd(13);
				switch (foopathynumber) {

					case 1:

						if (intloss) {
							if (HHallu_party & INTRINSIC) {
								HHallu_party &= ~INTRINSIC;
								You_feel("that the party is over!");
								hasmadeachange = 1;
							}
							if (HHallu_party & TIMEOUT) {
								HHallu_party &= ~TIMEOUT;
								You_feel("that the party is over!");
								hasmadeachange = 1;
							}
						} else {
							if(!(HHallu_party & FROMOUTSIDE)) {
								You_feel(FunnyHallu ?
								    "like throwing wild parties with lots of sexy girls! Yeah!" :
								    "a strange desire to celebrate.");
								HHallu_party |= FROMOUTSIDE;
								hasmadeachange = 1;
							}
						}
						break;
					case 2:

						if (intloss) {
							if (HDrunken_boxing & INTRINSIC) {
								HDrunken_boxing &= ~INTRINSIC;
								You_feel("a little drunk!");
								hasmadeachange = 1;
							}
							if (HDrunken_boxing & TIMEOUT) {
								HDrunken_boxing &= ~TIMEOUT;
								You_feel("a little drunk!");
								hasmadeachange = 1;
							}
						} else {
							if(!(HDrunken_boxing & FROMOUTSIDE)) {
								You_feel(FunnyHallu ? "like Mike Tyson!" : "ready for a good brawl.");
								HDrunken_boxing |= FROMOUTSIDE;
								hasmadeachange = 1;
							}
						}
						break;
					case 3:

						if (intloss) {
							if (HStunnopathy & INTRINSIC) {
								HStunnopathy &= ~INTRINSIC;
								You_feel("an uncontrolled stunning!");
								hasmadeachange = 1;
							}
							if (HStunnopathy & TIMEOUT) {
								HStunnopathy &= ~TIMEOUT;
								You_feel("an uncontrolled stunning!");
								hasmadeachange = 1;
							}
						} else {
							if(!(HStunnopathy & FROMOUTSIDE)) {
								You_feel(FunnyHallu ? "a controlled wobbling! Feels like being on a bouncy ship!" : "steadily observant.");
								HStunnopathy |= FROMOUTSIDE;
								hasmadeachange = 1;
							}
						}
						break;
					case 4:

						if (intloss) {
							if (HNumbopathy & INTRINSIC) {
								HNumbopathy &= ~INTRINSIC;
								You_feel("numbness spreading through your body!");
								hasmadeachange = 1;
							}
							if (HNumbopathy & TIMEOUT) {
								HNumbopathy &= ~TIMEOUT;
								You_feel("numbness spreading through your body!");
								hasmadeachange = 1;
							}
						} else {
							if(!(HNumbopathy & FROMOUTSIDE)) {
								You_feel(FunnyHallu ?
						    "as if a sweet woman were clamping your toes with a block-heeled combat boot!" :
					    "a numb feeling spreading through your body. Somehow, it doesn't feel bad at all...");
								HNumbopathy |= FROMOUTSIDE;
								hasmadeachange = 1;
							}
						}
						break;
					case 5:

						if (intloss) {
							if (HDimmopathy & INTRINSIC) {
								HDimmopathy &= ~INTRINSIC;
								You_feel(FunnyHallu ? "that your marriage is no longer safe..." : "worried about the future!");
								hasmadeachange = 1;
							}
							if (HDimmopathy & TIMEOUT) {
								HDimmopathy &= ~TIMEOUT;
								You_feel(FunnyHallu ? "that your marriage is no longer safe..." : "worried about the future!");
								hasmadeachange = 1;
							}
						} else {
							if(!(HDimmopathy & FROMOUTSIDE)) {
								HDimmopathy |= FROMOUTSIDE;
								You_feel(FunnyHallu ?
								    "like your wife was contemplating a breakup, but then you realize that she's gonna stay with you to the end of all time." :
								    "a little down. But then, good feelings overcome you.");
								hasmadeachange = 1;
							}
						}
						break;
					case 6:

						if (intloss) {
							if (HFreezopathy & INTRINSIC) {
								HFreezopathy &= ~INTRINSIC;
								You_feel("ice-cold!");
								hasmadeachange = 1;
							}
							if (HFreezopathy & TIMEOUT) {
								HFreezopathy &= ~TIMEOUT;
								You_feel("ice-cold!");
								hasmadeachange = 1;
							}
						} else {
							if(!(HFreezopathy & FROMOUTSIDE)) {
								You_feel(FunnyHallu ? "like eating a big cone of ice-cream - mmmmmmmm!" : "icy.");
								HFreezopathy |= FROMOUTSIDE;
								hasmadeachange = 1;
							}
						}
						break;
					case 7:

						if (intloss) {
							if (HStoned_chiller & INTRINSIC) {
								HStoned_chiller &= ~INTRINSIC;
								You_feel("that you ain't gonna get time for relaxing anymore!");
								hasmadeachange = 1;
							}
							if (HStoned_chiller & TIMEOUT) {
								HStoned_chiller &= ~TIMEOUT;
								You_feel("that you ain't gonna get time for relaxing anymore!");
								hasmadeachange = 1;
							}
						} else {
							if(!(HStoned_chiller & FROMOUTSIDE)) {
								You_feel(FunnyHallu ? "that you're simply the best - yeah, no shit, man!" :     "like relaxing on a couch.");
								HStoned_chiller |= FROMOUTSIDE;
								hasmadeachange = 1;
							}
						}
						break;
					case 8:

						if (intloss) {
							if (HCorrosivity & INTRINSIC) {
								HCorrosivity &= ~INTRINSIC;
								You_feel("the protective layer on your %s disappearing!", body_part(BODY_SKIN));
								hasmadeachange = 1;
							}
							if (HCorrosivity & TIMEOUT) {
								HCorrosivity &= ~TIMEOUT;
								You_feel("the protective layer on your %s disappearing!", body_part(BODY_SKIN));
								hasmadeachange = 1;
							}
						} else {
							if(!(HCorrosivity & FROMOUTSIDE)) {
								You_feel(FunnyHallu ? "like you just got splashed with gunks of acid!" : "an acidic burning.");
								HCorrosivity |= FROMOUTSIDE;
								hasmadeachange = 1;
							}
						}
						break;
					case 9:

						if (intloss) {
							if (HFear_factor & INTRINSIC) {
								HFear_factor &= ~INTRINSIC;
								You_feel("fearful!");
								hasmadeachange = 1;
							}
							if (HFear_factor & TIMEOUT) {
								HFear_factor &= ~TIMEOUT;
								You_feel("fearful!");
								hasmadeachange = 1;
							}
						} else {
							if(!(HFear_factor & FROMOUTSIDE)) {
								You_feel(FunnyHallu ? "like you're always running - from something! And the 'something' is a prostitute." : "ready to face your fears.");
								HFear_factor |= FROMOUTSIDE;
								hasmadeachange = 1;
							}
						}
						break;
					case 10:

						if (intloss) {
							if (HBurnopathy & INTRINSIC) {
								HBurnopathy &= ~INTRINSIC;
								You_feel("red-hot!");
								hasmadeachange = 1;
							}
							if (HBurnopathy & TIMEOUT) {
								HBurnopathy &= ~TIMEOUT;
								You_feel("red-hot!");
								hasmadeachange = 1;
							}
						} else {
							if(!(HBurnopathy & FROMOUTSIDE)) {
								You_feel(FunnyHallu ? "super burninated by enemy with very tired!" : "a burning inside. Strangely, it feels quite soothing.");
								HBurnopathy |= FROMOUTSIDE;
								hasmadeachange = 1;
							}
						}
						break;
					case 11:

						if (intloss) {
							if (HSickopathy & INTRINSIC) {
								HSickopathy &= ~INTRINSIC;
								You_feel("a loss of medical knowledge!");
								hasmadeachange = 1;
							}
							if (HSickopathy & TIMEOUT) {
								HSickopathy &= ~TIMEOUT;
								You_feel("a loss of medical knowledge!");
								hasmadeachange = 1;
							}
						} else {
							if(!(HSickopathy & FROMOUTSIDE)) {
								You_feel(FunnyHallu ?
							    "that you just smoked some really wacky stuff! What the heck was in there?" :
						    "ill for a moment, but get the feeling that you know more about diseases now.");
								HSickopathy |= FROMOUTSIDE;
								hasmadeachange = 1;
							}
						}
						break;
					case 12:

						if (intloss) {
							if (HWonderlegs & INTRINSIC) {
								HWonderlegs &= ~INTRINSIC;
								You_feel("that all girls and women will scratch bloody wounds on your legs with their high heels!");
								hasmadeachange = 1;
							}
							if (HWonderlegs & TIMEOUT) {
								HWonderlegs &= ~TIMEOUT;
								You_feel("that all girls and women will scratch bloody wounds on your legs with their high heels!");
								hasmadeachange = 1;
							}
						} else {
							if(!(HWonderlegs & FROMOUTSIDE)) {
								You_feel(FunnyHallu ?
								    "a wonderful sensation in your shins, like they were just kicked by female hugging boots! How lovely!" :
							    "like having your legs scratched up and down by sexy leather pumps.");
								HWonderlegs |= FROMOUTSIDE;
								hasmadeachange = 1;
							}
						}
						break;
					case 13:

						if (intloss) {
							if (HGlib_combat & INTRINSIC) {
								HGlib_combat &= ~INTRINSIC;
								You_feel("fliction in your %s!", makeplural(body_part(HAND)));
								hasmadeachange = 1;
							}
							if (HGlib_combat & TIMEOUT) {
								HGlib_combat &= ~TIMEOUT;
								You_feel("fliction in your %s!", makeplural(body_part(HAND)));
								hasmadeachange = 1;
							}
						} else {
							if(!(HGlib_combat & FROMOUTSIDE)) {
								You_feel(FunnyHallu ?
					    "like an absolute marital arts champion, so you can start fighting off your spouse!" :
								    "the fliction in your hands disappearing.");
								HGlib_combat |= FROMOUTSIDE;
								hasmadeachange = 1;
							}
						}
						break;
					}
				}
				break;
			case 16:
				if (intloss) {
					if (HStone_resistance & INTRINSIC) {
						HStone_resistance &= ~INTRINSIC;
						You_feel("less solid!");
						hasmadeachange = 1;
					}
					if (HStone_resistance & TIMEOUT) {
						HStone_resistance &= ~TIMEOUT;
						You_feel("less solid!");
						hasmadeachange = 1;
					}
				} else {
					if(!(HStone_resistance & FROMOUTSIDE)) {
						You(FunnyHallu ? "feel stony and groovy, man." : "feel rock solid.");
						HStone_resistance |= FROMOUTSIDE;
						hasmadeachange = 1;
					}
				}
				break;
			default: /* shouldn't happen */
				break;

		}
	} else switch (rnd(57)) { /* ones that require eating jewelry or other weird actions */

			case 1:
				if (intloss) {
					if (HStealth & INTRINSIC) {
						HStealth &= ~INTRINSIC;
						You_feel("clumsy.");
						hasmadeachange = 1;
					}
					if (HStealth & TIMEOUT) {
						HStealth &= ~TIMEOUT;
						You_feel("clumsy.");
						hasmadeachange = 1;
					}
				} else {
					if(!(HStealth & FROMOUTSIDE)) {
						HStealth |= FROMOUTSIDE;
						You_feel("stealthy.");
						hasmadeachange = 1;
					}
				}

				break;
			case 2:
				if (intloss) {
					if (HProtection & INTRINSIC) {
						HProtection &= ~INTRINSIC;
						You_feel("vulnerable.");
						hasmadeachange = 1;
					}
					if (HProtection & TIMEOUT) {
						HProtection &= ~TIMEOUT;
						You_feel("vulnerable.");
						hasmadeachange = 1;
					}
				} else {
					if(!(HProtection & FROMOUTSIDE)) {
						HProtection |= FROMOUTSIDE;
						You_feel("protected.");
						hasmadeachange = 1;
					}
				}
				break;
			case 3:
				if (intloss) {
					if (HDrain_resistance & INTRINSIC) {
						HDrain_resistance &= ~INTRINSIC;
						You_feel("like someone is sucking out your life-force.");
						hasmadeachange = 1;
					}
					if (HDrain_resistance & TIMEOUT) {
						HDrain_resistance &= ~TIMEOUT;
						You_feel("like someone is sucking out your life-force.");
						hasmadeachange = 1;
					}
				} else {
					if(!(HDrain_resistance & FROMOUTSIDE)) {
						You_feel("that your life force is safe now.");
						HDrain_resistance |= FROMOUTSIDE;
						hasmadeachange = 1;
					}
				}
				break;
			case 4:
				if (intloss) {
					if (HSick_resistance & INTRINSIC) {
						HSick_resistance &= ~INTRINSIC;
						You_feel("no longer immune to diseases!");
						hasmadeachange = 1;
					}
					if (HSick_resistance & TIMEOUT) {
						HSick_resistance &= ~TIMEOUT;
						You_feel("no longer immune to diseases!");
						hasmadeachange = 1;
					}
				} else {
					if(!(HSick_resistance & FROMOUTSIDE)) {
						You_feel("immune to diseases.");
						HSick_resistance |= FROMOUTSIDE;
						hasmadeachange = 1;
					}
				}
				break;
			case 5:
				if (intloss) {
					if (HWarning & INTRINSIC) {
						HWarning &= ~INTRINSIC;
						You_feel("that your radar has just stopped working!");
						hasmadeachange = 1;
					}
					if (HWarning & TIMEOUT) {
						HWarning &= ~TIMEOUT;
						You_feel("that your radar has just stopped working!");
						hasmadeachange = 1;
					}
				} else {
					if(!(HWarning & FROMOUTSIDE)) {
						You_feel("that your radar was turned on.");
						HWarning |= FROMOUTSIDE;
						hasmadeachange = 1;
					}
				}
				break;
			case 6:
				if (intloss) {
					if (HSearching & INTRINSIC) {
						HSearching &= ~INTRINSIC;
						You_feel("unable to find something you lost!");
						hasmadeachange = 1;
					}
					if (HSearching & TIMEOUT) {
						HSearching &= ~TIMEOUT;
						You_feel("unable to find something you lost!");
						hasmadeachange = 1;
					}
				} else {
					if(!(HSearching & FROMOUTSIDE)) {
						You_feel("capable of finding hidden secrets.");
						HSearching |= FROMOUTSIDE;
						hasmadeachange = 1;
					}
				}
				break;
			case 7:
				if (intloss) {
					if (HClairvoyant & INTRINSIC) {
						HClairvoyant &= ~INTRINSIC;
						You_feel("a loss of mental capabilities!");
						hasmadeachange = 1;
					}
					if (HClairvoyant & TIMEOUT) {
						HClairvoyant &= ~TIMEOUT;
						You_feel("a loss of mental capabilities!");
						hasmadeachange = 1;
					}
				} else {
					if(!(HClairvoyant & FROMOUTSIDE)) {
						You_feel("your consciousness expand!");
						HClairvoyant |= FROMOUTSIDE;
						hasmadeachange = 1;
					}
				}
				break;
			case 8:
				if (intloss) {
					if (HInfravision & INTRINSIC) {
						HInfravision &= ~INTRINSIC;
						You_feel("shrouded in darkness.");
						hasmadeachange = 1;
					}
					if (HInfravision & TIMEOUT) {
						HInfravision &= ~TIMEOUT;
						You_feel("shrouded in darkness.");
						hasmadeachange = 1;
					}
				} else {
					if(!(HInfravision & FROMOUTSIDE)) {
						You_feel("capable of seeing in the dark.");
						HInfravision |= FROMOUTSIDE;
						hasmadeachange = 1;
					}
				}
				break;
			case 9:
				if (!rn2(200)) { /* detect monsters is the grand daddy and thus very rare --Amy */

					if (intloss) {
						if (HDetect_monsters & INTRINSIC) {
							HDetect_monsters &= ~INTRINSIC;
							You_feel("that you can no longer sense monsters.");
							hasmadeachange = 1;
						}
						if (HDetect_monsters & TIMEOUT) {
							HDetect_monsters &= ~TIMEOUT;
							You_feel("that you can no longer sense monsters.");
							hasmadeachange = 1;
						}
					} else {
						if(!(HDetect_monsters & FROMOUTSIDE)) {
							HDetect_monsters |= FROMOUTSIDE;
							You("sense monsters.");
							hasmadeachange = 1;
						}
					}

				} else {

					if (intloss) {
						if (HJumping & INTRINSIC) {
							HJumping &= ~INTRINSIC;
							You_feel("your legs shrinking.");
							hasmadeachange = 1;
						}
						if (HJumping & TIMEOUT) {
							HJumping &= ~TIMEOUT;
							You_feel("your legs shrinking.");
							hasmadeachange = 1;
						}
					} else {
						if(!(HJumping & FROMOUTSIDE)) {
							HJumping |= FROMOUTSIDE;
							You_feel("a sudden ability to jump.");
							hasmadeachange = 1;
						}
					}
				}
				break;
			case 10:
				if (intloss) {
					if (HMagical_breathing & INTRINSIC) {
						HMagical_breathing &= ~INTRINSIC;
						You_feel("you suddenly need to breathe!");
						hasmadeachange = 1;
					}
					if (HMagical_breathing & TIMEOUT) {
						HMagical_breathing &= ~TIMEOUT;
						You_feel("you suddenly need to breathe!");
						hasmadeachange = 1;
					}
				} else {
					if(!(HMagical_breathing & FROMOUTSIDE)) {
						You_feel("that you don't need to breathe any longer.");
						HMagical_breathing |= FROMOUTSIDE;
						hasmadeachange = 1;
					}
				}
				break;
			case 11:
				if (intloss) {
					if (HRegeneration & INTRINSIC) {
						HRegeneration &= ~INTRINSIC;
						You_feel("your wounds are healing slower!");
						hasmadeachange = 1;
					}
					if (HRegeneration & TIMEOUT) {
						HRegeneration &= ~TIMEOUT;
						You_feel("your wounds are healing slower!");
						hasmadeachange = 1;
					}
				} else {
					if(!(HRegeneration & FROMOUTSIDE)) {
						You_feel("your wounds healing more quickly.");
						HRegeneration |= FROMOUTSIDE;
						hasmadeachange = 1;
					}
				}
				break;
			case 12:
				if (intloss) {
					if (HEnergy_regeneration & INTRINSIC) {
						HEnergy_regeneration &= ~INTRINSIC;
						You_feel("a loss of mystic power!");
						hasmadeachange = 1;
					}
					if (HEnergy_regeneration & TIMEOUT) {
						HEnergy_regeneration &= ~TIMEOUT;
						You_feel("a loss of mystic power!");
						hasmadeachange = 1;
					}
				} else {
					if(!(HEnergy_regeneration & FROMOUTSIDE)) {
						HEnergy_regeneration |= FROMOUTSIDE;
						You_feel("a surge of mystic power.");
						hasmadeachange = 1;
					}
				}
				break;
			case 13:
				if (intloss) {
					if (HPolymorph & INTRINSIC) {
						HPolymorph &= ~INTRINSIC;
						You_feel("unable to change form!");
						hasmadeachange = 1;
					}
					if (HPolymorph & TIMEOUT) {
						HPolymorph &= ~TIMEOUT;
						You_feel("unable to change form!");
						hasmadeachange = 1;
					}
				} else {
					if(!(HPolymorph & FROMOUTSIDE)) {
						HPolymorph |= FROMOUTSIDE;
						You_feel("unstable.");
						hasmadeachange = 1;
					}
				}
				break;
			case 14:
				if (intloss) {
					if (HPolymorph_control & INTRINSIC) {
						HPolymorph_control &= ~INTRINSIC;
						You_feel("less control over your own body.");
						hasmadeachange = 1;
					}
					if (HPolymorph_control & TIMEOUT) {
						HPolymorph_control &= ~TIMEOUT;
						You_feel("less control over your own body.");
						hasmadeachange = 1;
					}
				} else {
					if(!(HPolymorph_control & FROMOUTSIDE)) {
						HPolymorph_control |= FROMOUTSIDE;
						You_feel("more control over your own body.");
						hasmadeachange = 1;
					}
				}
				break;
			case 15:
				if (intloss) {
					if (HHunger & INTRINSIC) {
						HHunger &= ~INTRINSIC;
						You_feel("like you just ate a chunk of meat.");
						hasmadeachange = 1;
					}
					if (HHunger & TIMEOUT) {
						HHunger &= ~TIMEOUT;
						You_feel("like you just ate a chunk of meat.");
						hasmadeachange = 1;
					}
				} else {
					if(!(HHunger & FROMOUTSIDE)) {
						HHunger |= FROMOUTSIDE;
						You_feel("very hungry.");
						hasmadeachange = 1;
					}
				}
				break;
			case 16:
				if (intloss) {
					if (HConflict & INTRINSIC) {
						HConflict &= ~INTRINSIC;
						You_feel("more acceptable.");
						hasmadeachange = 1;
					}
					if (HConflict & TIMEOUT) {
						HConflict &= ~TIMEOUT;
						You_feel("more acceptable.");
						hasmadeachange = 1;
					}
				} else {
					if(!(HConflict & FROMOUTSIDE)) {
						HConflict |= FROMOUTSIDE;
						You_feel("like a rabble-rouser.");
						hasmadeachange = 1;
					}
				}
				break;
			case 17:
				if (intloss) {
					if (HSlow_digestion & INTRINSIC) {
						HSlow_digestion &= ~INTRINSIC;
						You_feel("like you're burning calories faster.");
						hasmadeachange = 1;
					}
					if (HSlow_digestion & TIMEOUT) {
						HSlow_digestion &= ~TIMEOUT;
						You_feel("like you're burning calories faster.");
						hasmadeachange = 1;
					}
				} else {
					if(!(HSlow_digestion & FROMOUTSIDE)) {
						You_feel("constipated.");
						HSlow_digestion |= FROMOUTSIDE;
						hasmadeachange = 1;
					}
				}
				break;
			case 18:
				if (intloss) {
					if (HFlying & INTRINSIC) {
						HFlying &= ~INTRINSIC;
						You_feel("like you just lost your wings!");
						hasmadeachange = 1;
					}
					if (HFlying & TIMEOUT) {
						HFlying &= ~TIMEOUT;
						You_feel("like you just lost your wings!");
						hasmadeachange = 1;
					}
				} else {
					if(!(HFlying & FROMOUTSIDE)) {
						You_feel("airborne.");
						HFlying |= FROMOUTSIDE;
						hasmadeachange = 1;
					}
				}
				break;
			case 19:

				if (!rn2(200)) { /* passwall is teh uber pwnz0r and therefore rare */

					if (intloss) {
						if (HPasses_walls & INTRINSIC) {
							HPasses_walls &= ~INTRINSIC;
							You_feel("less ethereal!");
							hasmadeachange = 1;
						}
						if (HPasses_walls & TIMEOUT) {
							HPasses_walls &= ~TIMEOUT;
							You_feel("less ethereal!");
							hasmadeachange = 1;
						}
					} else {
						if(!(HPasses_walls & FROMOUTSIDE)) {
							You_feel("ethereal.");
							HPasses_walls |= FROMOUTSIDE;
							hasmadeachange = 1;
						}
					}
				} else {

					if (intloss) {
						if (HAntimagic & INTRINSIC) {
							HAntimagic &= ~INTRINSIC;
							You_feel("less protected from magic!");
							hasmadeachange = 1;
						}
						if (HAntimagic & TIMEOUT) {
							HAntimagic &= ~TIMEOUT;
							You_feel("less protected from magic!");
							hasmadeachange = 1;
						}
					} else {
						if(!(HAntimagic & FROMOUTSIDE)) {
							You_feel("magic-protected.");
							HAntimagic |= FROMOUTSIDE;
							hasmadeachange = 1;
						}
					}

				}

				break;
			case 20:
				if (intloss) {
					if (HReflecting & INTRINSIC) {
						HReflecting &= ~INTRINSIC;
						You_feel("less reflexive!");
						hasmadeachange = 1;
					}
					if (HReflecting & TIMEOUT) {
						HReflecting &= ~TIMEOUT;
						You_feel("less reflexive!");
						hasmadeachange = 1;
					}
				} else {
					if(!(HReflecting & FROMOUTSIDE)) {
						You_feel("reflexive.");
						HReflecting |= FROMOUTSIDE;
						hasmadeachange = 1;
					}
				}
				break;
			case 21:
				if (intloss) {
					if (HSwimming & INTRINSIC) {
						HSwimming &= ~INTRINSIC;
						You_feel("less aquatic!");
						hasmadeachange = 1;
					}
					if (HSwimming & TIMEOUT) {
						HSwimming &= ~TIMEOUT;
						You_feel("less aquatic!");
						hasmadeachange = 1;
					}
				} else {
					if(!(HSwimming & FROMOUTSIDE)) {
						You_feel("aquatic.");
						HSwimming |= FROMOUTSIDE;
						hasmadeachange = 1;
					}
				}
				break;
			case 22:
				if (intloss) {
					if (HFree_action & INTRINSIC) {
						HFree_action &= ~INTRINSIC;
						You_feel("a loss of freedom!");
						hasmadeachange = 1;
					}
					if (HFree_action & TIMEOUT) {
						HFree_action &= ~TIMEOUT;
						You_feel("a loss of freedom!");
						hasmadeachange = 1;
					}
				} else {
					if(!(HFree_action & FROMOUTSIDE)) {
						You_feel("free.");
						HFree_action |= FROMOUTSIDE;
						hasmadeachange = 1;
					}
				}
				break;
			case 23:
				if (intloss) {
					if (HFear_resistance & INTRINSIC) {
						HFear_resistance &= ~INTRINSIC;
						You_feel("a little anxious!");
						hasmadeachange = 1;
					}
					if (HFear_resistance & TIMEOUT) {
						HFear_resistance &= ~TIMEOUT;
						You_feel("a little anxious!");
						hasmadeachange = 1;
					}
				} else {
					if(!(HFear_resistance & FROMOUTSIDE)) {
						You_feel("unafraid.");
						HFear_resistance |= FROMOUTSIDE;
						hasmadeachange = 1;
					}
				}
				break;
			case 24:
				if (intloss) {
					if (HKeen_memory & INTRINSIC) {
						HKeen_memory &= ~INTRINSIC;
						You_feel("a case of selective amnesia...");
						hasmadeachange = 1;
					}
					if (HKeen_memory & TIMEOUT) {
						HKeen_memory &= ~TIMEOUT;
						You_feel("a case of selective amnesia...");
						hasmadeachange = 1;
					}
				} else {
					if(!(HKeen_memory & FROMOUTSIDE)) {
						You_feel("capable of remembering everything.");
						HKeen_memory |= FROMOUTSIDE;
						hasmadeachange = 1;
					}
				}
				break;
			case 25:
				if (intloss) {
					if (HVersus_curses & INTRINSIC) {
						HVersus_curses &= ~INTRINSIC;
						You_feel("cursed!");
						hasmadeachange = 1;
					}
					if (HVersus_curses & TIMEOUT) {
						HVersus_curses &= ~TIMEOUT;
						You_feel("cursed!");
						hasmadeachange = 1;
					}
				} else {
					if(!(HVersus_curses & FROMOUTSIDE)) {
						You_feel("protected from curse words.");
						HVersus_curses |= FROMOUTSIDE;
						hasmadeachange = 1;
					}
				}
				break;
			case 26:
				if (intloss) {
					if (HStun_resist & INTRINSIC) {
						HStun_resist &= ~INTRINSIC;
						You_feel("a little stunned!");
						hasmadeachange = 1;
					}
					if (HStun_resist & TIMEOUT) {
						HStun_resist &= ~TIMEOUT;
						You_feel("a little stunned!");
						hasmadeachange = 1;
					}
				} else {
					if(!(HStun_resist & FROMOUTSIDE)) {
						You_feel("the ability to control stunning.");
						HStun_resist |= FROMOUTSIDE;
						hasmadeachange = 1;
					}
				}
				break;
			case 27:
				if (intloss) {
					if (HConf_resist & INTRINSIC) {
						HConf_resist &= ~INTRINSIC;
						You_feel("a little confused!");
						hasmadeachange = 1;
					}
					if (HConf_resist & TIMEOUT) {
						HConf_resist &= ~TIMEOUT;
						You_feel("a little confused!");
						hasmadeachange = 1;
					}
				} else {
					if(!(HConf_resist & FROMOUTSIDE)) {
						You_feel("capable of concentrating even while confused.");
						HConf_resist |= FROMOUTSIDE;
						hasmadeachange = 1;
					}
				}
				break;
			case 28:
				if (intloss) {
					if (HExtra_wpn_practice & INTRINSIC) {
						HExtra_wpn_practice &= ~INTRINSIC;
						You_feel("less able to learn new stuff!");
						hasmadeachange = 1;
					}
					if (HExtra_wpn_practice & TIMEOUT) {
						HExtra_wpn_practice &= ~TIMEOUT;
						You_feel("less able to learn new stuff!");
						hasmadeachange = 1;
					}
				} else {
					if(!(HExtra_wpn_practice & FROMOUTSIDE)) {
						You_feel("like a quick learner.");
						HExtra_wpn_practice |= FROMOUTSIDE;
						hasmadeachange = 1;
					}
				}
				break;
			case 29:
				if (intloss) {
					if (HDisplaced & INTRINSIC) {
						HDisplaced &= ~INTRINSIC;
						You_feel("a little exposed!");
						hasmadeachange = 1;
					}
					if (HDisplaced & TIMEOUT) {
						HDisplaced &= ~TIMEOUT;
						You_feel("a little exposed!");
						hasmadeachange = 1;
					}
				} else {
					if(!(HDisplaced & FROMOUTSIDE)) {
						You_feel("less exposed.");
						HDisplaced |= FROMOUTSIDE;
						hasmadeachange = 1;
					}
				}
				break;
			case 30:
				if (intloss) {
					if (HPsi_resist & INTRINSIC) {
						HPsi_resist &= ~INTRINSIC;
						You_feel("empty-minded!");
						hasmadeachange = 1;
					}
					if (HPsi_resist & TIMEOUT) {
						HPsi_resist &= ~TIMEOUT;
						You_feel("empty-minded!");
						hasmadeachange = 1;
					}
				} else {
					if(!(HPsi_resist & FROMOUTSIDE)) {
						You_feel("mentally strong.");
						HPsi_resist |= FROMOUTSIDE;
						hasmadeachange = 1;
					}
				}
				break;
			case 31:
				if (intloss) {
					if (HSight_bonus & INTRINSIC) {
						HSight_bonus &= ~INTRINSIC;
						You_feel("less perceptive!");
						hasmadeachange = 1;
					}
					if (HSight_bonus & TIMEOUT) {
						HSight_bonus &= ~TIMEOUT;
						You_feel("less perceptive!");
						hasmadeachange = 1;
					}
				} else {
					if(!(HSight_bonus & FROMOUTSIDE)) {
						You_feel("the presence of a globe of light.");
						HSight_bonus |= FROMOUTSIDE;
						hasmadeachange = 1;
					}
				}
				break;
			case 32:
				if (intloss) {
					if (HManaleech & INTRINSIC) {
						HManaleech &= ~INTRINSIC;
						You_feel("less magically attuned!");
						hasmadeachange = 1;
					}
					if (HManaleech & TIMEOUT) {
						HManaleech &= ~TIMEOUT;
						You_feel("less magically attuned!");
						hasmadeachange = 1;
					}
				} else {
					if(!(HManaleech & FROMOUTSIDE)) {
						You_feel("magically attuned.");
						HManaleech |= FROMOUTSIDE;
						hasmadeachange = 1;
					}
				}
				break;
			case 33:
				if (intloss) {
					if (HMap_amnesia & INTRINSIC) {
						HMap_amnesia &= ~INTRINSIC;
						You_feel("less forgetful!");
						hasmadeachange = 1;
					}
					if (HMap_amnesia & TIMEOUT) {
						HMap_amnesia &= ~TIMEOUT;
						You_feel("less forgetful!");
						hasmadeachange = 1;
					}
				} else {
					if(!(HMap_amnesia & FROMOUTSIDE)) {
						You_feel("very forgetful!");
						HMap_amnesia |= FROMOUTSIDE;
						hasmadeachange = 1;
					}
				}
				break;
			case 34:
				if (intloss) {
					if (HPeacevision & INTRINSIC) {
						HPeacevision &= ~INTRINSIC;
						You_feel("less peaceful!");
						hasmadeachange = 1;
					}
					if (HPeacevision & TIMEOUT) {
						HPeacevision &= ~TIMEOUT;
						You_feel("less peaceful!");
						hasmadeachange = 1;
					}
				} else {
					if(!(HPeacevision & FROMOUTSIDE)) {
						You_feel("a sense of peace.");
						HPeacevision |= FROMOUTSIDE;
						hasmadeachange = 1;
					}
				}
				break;
			case 35:
				if (intloss) {
					if (HCont_resist & INTRINSIC) {
						HCont_resist &= ~INTRINSIC;
						You_feel("less resistant to contamination!");
						hasmadeachange = 1;
					}
					if (HCont_resist & TIMEOUT) {
						HCont_resist &= ~TIMEOUT;
						You_feel("less resistant to contamination!");
						hasmadeachange = 1;
					}
				} else {
					if(!(HCont_resist & FROMOUTSIDE)) {
						You_feel("protected from contamination.");
						HCont_resist |= FROMOUTSIDE;
						hasmadeachange = 1;
					}
				}
				break;
			case 36:
				if (intloss) {
					if (HDiscount_action & INTRINSIC) {
						HDiscount_action &= ~INTRINSIC;
						You_feel("less resistant to paralysis!");
						hasmadeachange = 1;
					}
					if (HDiscount_action & TIMEOUT) {
						HDiscount_action &= ~TIMEOUT;
						You_feel("less resistant to paralysis!");
						hasmadeachange = 1;
					}
				} else {
					if(!(HDiscount_action & FROMOUTSIDE)) {
						You_feel("more resistant to paralysis!");
						HDiscount_action |= FROMOUTSIDE;
						hasmadeachange = 1;
					}
				}
				break;
			case 37:
				if (intloss) {
					if (HFull_nutrient & INTRINSIC) {
						HFull_nutrient &= ~INTRINSIC;
						You_feel("a hole in your %s!", body_part(STOMACH));
						hasmadeachange = 1;
					}
					if (HFull_nutrient & TIMEOUT) {
						HFull_nutrient &= ~TIMEOUT;
						You_feel("a hole in your %s!", body_part(STOMACH));
						hasmadeachange = 1;
					}
				} else {
					if(!(HFull_nutrient & FROMOUTSIDE)) {
						You_feel("that your %s is now rather full.", body_part(STOMACH));
						HFull_nutrient |= FROMOUTSIDE;
						hasmadeachange = 1;
					}
				}
				break;
			case 38:
				if (intloss) {
					if (HTechnicality & INTRINSIC) {
						HTechnicality &= ~INTRINSIC;
						You_feel("less capable of using your techniques...");
						hasmadeachange = 1;
					}
					if (HTechnicality & TIMEOUT) {
						HTechnicality &= ~TIMEOUT;
						You_feel("less capable of using your techniques...");
						hasmadeachange = 1;
					}
				} else {
					if(!(HTechnicality & FROMOUTSIDE)) {
						You_feel("that your techniques are more powerful now!");
						HTechnicality |= FROMOUTSIDE;
						hasmadeachange = 1;
					}
				}
				break;
			case 39:
				if (intloss) {
					if (HHalf_spell_damage & INTRINSIC) {
						HHalf_spell_damage &= ~INTRINSIC;
						You_feel("vulnerable to spells!");
						hasmadeachange = 1;
					}
					if (HHalf_spell_damage & TIMEOUT) {
						HHalf_spell_damage &= ~TIMEOUT;
						You_feel("vulnerable to spells!");
						hasmadeachange = 1;
					}
				} else {
					if(!(HHalf_spell_damage & FROMOUTSIDE)) {
						You_feel("protected from spells.");
						HHalf_spell_damage |= FROMOUTSIDE;
						hasmadeachange = 1;
					}
				}
				break;
			case 40:
				if (intloss) {
					if (HHalf_physical_damage & INTRINSIC) {
						HHalf_physical_damage &= ~INTRINSIC;
						You_feel("vulnerable to damage!");
						hasmadeachange = 1;
					}
					if (HHalf_physical_damage & TIMEOUT) {
						HHalf_physical_damage &= ~TIMEOUT;
						You_feel("vulnerable to damage!");
						hasmadeachange = 1;
					}
				} else {
					if(!(HHalf_physical_damage & FROMOUTSIDE)) {
						You_feel("protected from damage.");
						HHalf_physical_damage |= FROMOUTSIDE;
						hasmadeachange = 1;
					}
				}
				break;
			case 41:
				if (intloss) {
					if (HUseTheForce & INTRINSIC) {
						HUseTheForce &= ~INTRINSIC;
						You_feel("that you lost your jedi powers!");
						hasmadeachange = 1;
					}
					if (HUseTheForce & TIMEOUT) {
						HUseTheForce &= ~TIMEOUT;
						You_feel("that you lost your jedi powers!");
						hasmadeachange = 1;
					}
				} else {
					if(!(HUseTheForce & FROMOUTSIDE)) {
						You_feel("able to use the force like a true jedi!");
						HUseTheForce |= FROMOUTSIDE;
						hasmadeachange = 1;
					}
				}
				break;
			case 42:
				if (intloss) {
					if (HScentView & INTRINSIC) {
						HScentView &= ~INTRINSIC;
						You_feel("unable to smell things!");
						hasmadeachange = 1;
					}
					if (HScentView & TIMEOUT) {
						HScentView &= ~TIMEOUT;
						You_feel("unable to smell things!");
						hasmadeachange = 1;
					}
				} else {
					if(!(HScentView & FROMOUTSIDE)) {
						You_feel("a tingling in your %s!", body_part(NOSE));
						HScentView |= FROMOUTSIDE;
						hasmadeachange = 1;
					}
				}
				break;
			case 43:
				if (intloss) {
					if (HDiminishedBleeding & INTRINSIC) {
						HDiminishedBleeding &= ~INTRINSIC;
						You_feel("your %s coagulants failing!", body_part(BLOOD));
						hasmadeachange = 1;
					}
					if (HDiminishedBleeding & TIMEOUT) {
						HDiminishedBleeding &= ~TIMEOUT;
						You_feel("your %s coagulants failing!", body_part(BLOOD));
						hasmadeachange = 1;
					}
				} else {
					if(!(HDiminishedBleeding & FROMOUTSIDE)) {
						You_feel("a %s coagulation factor being injected into your body!", body_part(BLOOD));
						HDiminishedBleeding |= FROMOUTSIDE;
						hasmadeachange = 1;
					}
				}
				break;
			case 44:
				if (intloss) {
					if (HControlMagic & INTRINSIC) {
						HControlMagic &= ~INTRINSIC;
						You_feel("unable to control your magic!");
						hasmadeachange = 1;
					}
					if (HControlMagic & TIMEOUT) {
						HControlMagic &= ~TIMEOUT;
						You_feel("unable to control your magic!");
						hasmadeachange = 1;
					}
				} else {
					if(!(HControlMagic & FROMOUTSIDE)) {
						You_feel("magic-controlled!");
						HControlMagic |= FROMOUTSIDE;
						hasmadeachange = 1;
					}
				}
				break;
			case 45:
				if (intloss) {
					if (HExpBoost & INTRINSIC) {
						HExpBoost &= ~INTRINSIC;
						You_feel("a loss of experience!");
						hasmadeachange = 1;
					}
					if (HExpBoost & TIMEOUT) {
						HExpBoost &= ~TIMEOUT;
						You_feel("a loss of experience!");
						hasmadeachange = 1;
					}
				} else {
					if(!(HExpBoost & FROMOUTSIDE)) {
						You_feel("a surge of experience!");
						HExpBoost |= FROMOUTSIDE;
						hasmadeachange = 1;
					}
				}
				break;
			case 46:
				if (intloss) {
					if (HPainSense & INTRINSIC) {
						HPainSense &= ~INTRINSIC;
						You_feel("unable to sense pain!");
						hasmadeachange = 1;
					}
					if (HPainSense & TIMEOUT) {
						HPainSense &= ~TIMEOUT;
						You_feel("unable to sense pain!");
						hasmadeachange = 1;
					}
				} else {
					if(!(HPainSense & FROMOUTSIDE)) {
						You_feel("empathic!");
						HPainSense |= FROMOUTSIDE;
						hasmadeachange = 1;
					}
				}
				break;
			case 47:
				if (intloss) {
					if (HInvertedState & INTRINSIC) {
						HInvertedState &= ~INTRINSIC;
						You_feel("back on your %s!", makeplural(body_part(FOOT)));
						hasmadeachange = 1;
					}
					if (HInvertedState & TIMEOUT) {
						HInvertedState &= ~TIMEOUT;
						You_feel("back on your %s!", makeplural(body_part(FOOT)));
						hasmadeachange = 1;
					}
				} else {
					if(!(HInvertedState & FROMOUTSIDE)) {
						You_feel("inverted!");
						HInvertedState |= FROMOUTSIDE;
						hasmadeachange = 1;
					}
				}
				break;
			case 48:
				if (intloss) {
					if (HWinceState & INTRINSIC) {
						HWinceState &= ~INTRINSIC;
						You_feel("relieved!");
						hasmadeachange = 1;
					}
					if (HWinceState & TIMEOUT) {
						HWinceState &= ~TIMEOUT;
						You_feel("relieved!");
						hasmadeachange = 1;
					}
				} else {
					if(!(HWinceState & FROMOUTSIDE)) {
						You_feel("wimpy!");
						HWinceState |= FROMOUTSIDE;
						hasmadeachange = 1;
					}
				}
				break;
			case 49:
				if (intloss) {
					if (HDefusing & INTRINSIC) {
						HDefusing &= ~INTRINSIC;
						You_feel("unable to defuse traps!");
						hasmadeachange = 1;
					}
					if (HDefusing & TIMEOUT) {
						HDefusing &= ~TIMEOUT;
						You_feel("unable to defuse traps!");
						hasmadeachange = 1;
					}
				} else {
					if(!(HDefusing & FROMOUTSIDE)) {
						You_feel("knowledgable about the art of defusing traps!");
						HDefusing |= FROMOUTSIDE;
						hasmadeachange = 1;
					}
				}
				break;
			case 50:
				if (intloss) {
					if (HBurdenedState & INTRINSIC) {
						HBurdenedState &= ~INTRINSIC;
						You_feel("lighter");
						hasmadeachange = 1;
					}
					if (HBurdenedState & TIMEOUT) {
						HBurdenedState &= ~TIMEOUT;
						You_feel("lighter");
						hasmadeachange = 1;
					}
				} else {
					if(!(HBurdenedState & FROMOUTSIDE)) {
						You_feel("burdened");
						HBurdenedState |= FROMOUTSIDE;
						hasmadeachange = 1;
					}
				}
				break;
			case 51:
				if (intloss) {
					if (HMagicVacuum & INTRINSIC) {
						HMagicVacuum &= ~INTRINSIC;
						You_feel("capable of casting magic effectively again!");
						hasmadeachange = 1;
					}
					if (HMagicVacuum & TIMEOUT) {
						HMagicVacuum &= ~TIMEOUT;
						You_feel("capable of casting magic effectively again!");
						hasmadeachange = 1;
					}
				} else {
					if(!(HMagicVacuum & FROMOUTSIDE)) {
						You_feel("less capable of casting magic!");
						HMagicVacuum |= FROMOUTSIDE;
						hasmadeachange = 1;
					}
				}
				break;
			case 52:
				if (intloss) {
					if (HResistancePiercing & INTRINSIC) {
						HResistancePiercing &= ~INTRINSIC;
						You_feel("unable to damage immune opponents!");
						hasmadeachange = 1;
					}
					if (HResistancePiercing & TIMEOUT) {
						HResistancePiercing &= ~TIMEOUT;
						You_feel("unable to damage immune opponents!");
						hasmadeachange = 1;
					}
				} else {
					if(!(HResistancePiercing & FROMOUTSIDE)) {
						You_feel("capable of damaging immune opponents!");
						HResistancePiercing |= FROMOUTSIDE;
						hasmadeachange = 1;
					}
				}
				break;
			case 53:
				if (intloss) {
					if (HFuckOverEffect & INTRINSIC) {
						HFuckOverEffect &= ~INTRINSIC;
						You_feel("that you're no longer being fucked over!");
						hasmadeachange = 1;
					}
					if (HFuckOverEffect & TIMEOUT) {
						HFuckOverEffect &= ~TIMEOUT;
						You_feel("that you're no longer being fucked over!");
						hasmadeachange = 1;
					}
				} else {
					if(!(HFuckOverEffect & FROMOUTSIDE)) {
						You_feel("that you're being fucked over.");
						HFuckOverEffect |= FROMOUTSIDE;
						hasmadeachange = 1;
					}
				}
				break;
			case 54:
				if (intloss) {
					if (HMysteryResist & INTRINSIC) {
						HMysteryResist &= ~INTRINSIC;
						You_feel("less resistant to mystery attacks!");
						hasmadeachange = 1;
					}
					if (HMysteryResist & TIMEOUT) {
						HMysteryResist &= ~TIMEOUT;
						You_feel("less resistant to mystery attacks!");
						hasmadeachange = 1;
					}
				} else {
					if(!(HMysteryResist & FROMOUTSIDE)) {
						You_feel("resistant to mystery attacks!");
						HMysteryResist |= FROMOUTSIDE;
						hasmadeachange = 1;
					}
				}
				break;
			case 55:
				if (intloss) {
					if (HMagicFindBonus & INTRINSIC) {
						HMagicFindBonus &= ~INTRINSIC;
						You_feel("less likely to find magical items!");
						hasmadeachange = 1;
					}
					if (HMagicFindBonus & TIMEOUT) {
						HMagicFindBonus &= ~TIMEOUT;
						You_feel("less likely to find magical items!");
						hasmadeachange = 1;
					}
				} else {
					if(!(HMagicFindBonus & FROMOUTSIDE)) {
						You_feel("more likely to find magical items!");
						HMagicFindBonus |= FROMOUTSIDE;
						hasmadeachange = 1;
					}
				}
				break;
			case 56:
				if (intloss) {
					if (HSpellboost & INTRINSIC) {
						HSpellboost &= ~INTRINSIC;
						You_feel("your spell power waning!");
						hasmadeachange = 1;
					}
					if (HSpellboost & TIMEOUT) {
						HSpellboost &= ~TIMEOUT;
						You_feel("your spell power waning!");
						hasmadeachange = 1;
					}
				} else {
					if(!(HSpellboost & FROMOUTSIDE)) {
						You_feel("able to cast spells more powerfully!");
						HSpellboost |= FROMOUTSIDE;
						hasmadeachange = 1;
					}
				}
				break;
			case 57:
				if (intloss) {
					if (HWildWeatherEffect & INTRINSIC) {
						HWildWeatherEffect &= ~INTRINSIC;
						You_feel("the weather becoming very random!");
						hasmadeachange = 1;
					}
					if (HWildWeatherEffect & TIMEOUT) {
						HWildWeatherEffect &= ~TIMEOUT;
						You_feel("the weather becoming very random!");
						hasmadeachange = 1;
					}
				} else {
					if(!(HWildWeatherEffect & FROMOUTSIDE)) {
						You_feel("the weather becoming normal again.");
						HWildWeatherEffect |= FROMOUTSIDE;
						hasmadeachange = 1;
					}
				}
				break;
			default: /* shouldn't happen */
				break;

	}

	if (!hasmadeachange) {
		tryct++;
		if (tryct < 100 && rn2(intloss ? 10 : 2)) goto retrytrinsic;
	}

}

#endif /* OVLB */

/*artifact.c*/
