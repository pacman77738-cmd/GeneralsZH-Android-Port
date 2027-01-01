/*
**	Command & Conquer Generals Zero Hour(tm)
**	Copyright 2025 Electronic Arts Inc.
**
**	This program is free software: you can redistribute it and/or modify
**	it under the terms of the GNU General Public License as published by
**	the Free Software Foundation, either version 3 of the License, or
**	(at your option) any later version.
**
**	This program is distributed in the hope that it will be useful,
**	but WITHOUT ANY WARRANTY; without even the implied warranty of
**	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
**	GNU General Public License for more details.
**
**	You should have received a copy of the GNU General Public License
**	along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/

// FILE: CarrierDeckUpdate.h ////////////////////////////////////////////////////////////////////////
// Added in December 2026 for the modification World Armies by Alaa Talab - Astrovate (GPL v3, like the rest of this engine).
// Desc: The flight deck of an aircraft carrier that sails. Every aircraft has its own place on the ship; it rolls to the catapult, takes off, flies by
//       its own AI, comes home, lands, rolls back and loads. On deck an aircraft is moved in the space of the ship, so everything fits at any speed and in any turn.
////////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#include "GameLogic/Module/UpdateModule.h"
#include "GameLogic/Module/DieModule.h"
#include "GameLogic/Module/SpawnBehavior.h"

class FXList;
class ThingTemplate;

enum { DECK_MAX_PLANES = 8 };

/// Where an aircraft is in the space of the ship: place, and turns round z, y and x in this order.
struct DeckPose
{
	Real x, y, z, yaw, pitch, roll;
	DeckPose() : x(0.0f), y(0.0f), z(0.0f), yaw(0.0f), pitch(0.0f), roll(0.0f) { }
};
typedef std::vector<DeckPose> DeckTrack;	///< one pose every KeyFrames frames

//-------------------------------------------------------------------------------------------------
class CarrierDeckUpdateModuleData : public UpdateModuleData
{
public:
	AsciiString m_aircraftName;
	Int m_count;											///< aircraft that live on the ship
	Int m_patrol;											///< how many of them are in the air when nothing happens
	Int m_keyFrames;									///< frames between two poses of a track
	Int m_touchFrame;									///< frame of LandKey in which the wheels touch the deck
	Real m_turnRadius;								///< of an aircraft on its way home
	Real m_patrolRadius;
	Real m_alertRange;								///< an enemy so near sends all aircraft up
	Real m_callRange;									///< length of the way home at which the deck is kept free for the landing
	UnsignedInt m_sortieFrames;				///< time in the air without a target
	UnsignedInt m_armFrames;					///< to load and repair
	UnsignedInt m_restFrames;					///< on deck between two patrols
	UnsignedInt m_replaceFrames;			///< until a lost aircraft is replaced
	UnsignedInt m_catapultFrames;			///< on the catapult before the take-off
	UnsignedInt m_clearFrames;				///< after the take-off begins, until the next one may roll
	const FXList* m_launchFX;
	const FXList* m_touchFX;
	UnsignedInt m_foldFrames;					///< the wings unfold in the last moments of the way to the catapult
	DeckTrack m_land[DECK_MAX_PLANES];		///< from the last turn to the end of the braking; empty: like the first
	DeckTrack m_launch[DECK_MAX_PLANES];	///< from the catapult into the air; empty: like the first
	DeckTrack m_park[DECK_MAX_PLANES];	///< from the end of m_land to the place of this aircraft
	DeckTrack m_leave[DECK_MAX_PLANES];	///< from its place to the catapult

	CarrierDeckUpdateModuleData();
	static void buildFieldParse(MultiIniFieldParse& p);
	static void parseNumberedKey( INI* ini, void *instance, void *store, const void* userData );
};

//-------------------------------------------------------------------------------------------------
class CarrierDeckUpdate : public UpdateModule,
													public SpawnBehaviorInterface,
													public DieModuleInterface
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( CarrierDeckUpdate, "CarrierDeckUpdate" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( CarrierDeckUpdate, CarrierDeckUpdateModuleData )

public:
	CarrierDeckUpdate( Thing *thing, const ModuleData* moduleData );

	static Int getInterfaceMask() { return UpdateModule::getInterfaceMask() | (MODULEINTERFACE_DIE); }
	virtual DieModuleInterface *getDie() override { return this; }
	virtual SpawnBehaviorInterface* getSpawnBehaviorInterface() override { return this; }
	virtual void onDelete() override;
	virtual void onDie( const DamageInfo *damageInfo ) override;
	virtual UpdateSleepTime update() override;
	virtual DisabledMaskType getDisabledTypesToProcess() const override { return DISABLEDMASK_ALL; }	///< the aircraft on deck go on moving with the ship
	virtual SleepyUpdatePhase getUpdatePhase() const override { return PHASE_FINAL; }										///< after the ship has moved

	// SpawnBehaviorInterface: the way the engine hands an order for the ship on to its aircraft
	virtual Bool maySpawnSelfTaskAI( Real maxSelfTaskersRatio ) override { return FALSE; }
	virtual void onSpawnDeath( ObjectID deadSpawn, DamageInfo *damageInfo ) override { }
	virtual Object* getClosestSlave( const Coord3D *pos ) override;
	virtual void orderSlavesToAttackTarget( Object *target, Int maxShotsToFire, CommandSourceType cmdSource ) override;
	virtual void orderSlavesToAttackPosition( const Coord3D *pos, Int maxShotsToFire, CommandSourceType cmdSource ) override;
	virtual CanAttackResult getCanAnySlavesAttackSpecificTarget( AbleToAttackType attackType, const Object *target, CommandSourceType cmdSource ) override;
	virtual CanAttackResult getCanAnySlavesUseWeaponAgainstTarget( AbleToAttackType attackType, const Object *victim, const Coord3D *pos, CommandSourceType cmdSource ) override;
	virtual Bool canAnySlavesAttack() override;
	virtual void orderSlavesToGoIdle( CommandSourceType cmdSource ) override;
	virtual void orderSlavesDisabledUntil( DisabledType type, UnsignedInt frame ) override { }
	virtual void orderSlavesToClearDisabled( DisabledType type ) override { }
	virtual void giveSlavesStealthUpgrade( Bool grantStealth ) override { }
	virtual Bool areAllSlavesStealthed() const override { return FALSE; }
	virtual void revealSlaves() override { }
	virtual Bool doSlavesHaveFreedom() const override { return FALSE; }
	virtual Int getSlaveCount() const override;

private:
	enum PlaneState CPP_11(: Int)
	{
		PLANE_GONE,			///< shot down, a new one is on its way
		PLANE_ARMING,		///< on its place, loads and is repaired
		PLANE_READY,		///< on its place, ready
		PLANE_LEAVING,	///< rolls to the catapult
		PLANE_CATAPULT,	///< stands on the catapult, engines up
		PLANE_LAUNCH,		///< takes off
		PLANE_FLYING,		///< flies by its own AI
		PLANE_HOMING,		///< on its way home
		PLANE_LANDING,
		PLANE_PARKING		///< rolls to its place
	};

	/// What the aircraft looks like; the model conditions of door 1 stand for it
	enum PlaneLook CPP_11(: Int)
	{
		LOOK_FLIGHT,		///< none of them: wheels up
		LOOK_FOLDED,		///< DOOR_1_WAITING_TO_CLOSE
		LOOK_FOLDING,		///< DOOR_1_CLOSING
		LOOK_OPENING,		///< DOOR_1_OPENING
		LOOK_WHEELS			///< DOOR_1_WAITING_OPEN: wings spread, wheels down
	};

	enum OrderType CPP_11(: Int) { ORDER_NONE, ORDER_OBJECT, ORDER_POSITION };

	struct Plane
	{
		ObjectID m_id;
		Int m_state;
		UnsignedInt m_since;				///< frame in which the state began; on a track the frame of its first pose (a landing may begin before it)
		UnsignedInt m_begun;				///< frame in which it came onto the track
		Int m_blend;								///< frames in which the difference to the track goes away
		UnsignedInt m_air;					///< frame of the last take-off
		UnsignedInt m_idle;					///< frame since which it has nothing to do in the air, 0 = busy
		Int m_order;								///< number of the last order it was given
		Int m_word;									///< kind of curve it flies home on
		Bool m_final;								///< on the straight last part behind the ship
		Real m_angle;								///< place on the patrol circle
		Real m_speed;								///< a frame, on the way home
		Real m_climb;								///< a frame, on the way home
		Real m_turn;								///< how fast its heading changes, smoothed: for the bank of the first moments
		Real m_heading;							///< its own course on the way home
		Real m_left;								///< of the way home
		Coord3D m_spot;							///< where it is on the way home
		Int m_shots;								///< bombs and missiles left when it was looked at last
		Int m_runs;									///< attack runs since its last shot
		UnsignedInt m_quiet;				///< frame of its last shot, or since which it attacks
		UnsignedInt m_out;					///< until this frame it flies away from its target, to come in again
		ObjectID m_prey;						///< whom it comes back for
		Bool m_waits;								///< near enough to land, waits for the deck
		DeckPose m_last;						///< in the space of the ship
		DeckPose m_off;							///< what is left of the difference to the track
	};

	const DeckTrack& landing( Int i ) const;
	const DeckTrack& launching( Int i ) const;
	void make( Int i );
	void hold( Object *jet, Bool parked );
	void release( Object *jet, Real speed );
	void begin( Int i, PlaneState state, const DeckTrack *track );
	Bool follow( Int i, Object *jet, const DeckTrack &track );
	void place( Object *jet, const DeckPose &pose );
	DeckPose local( const Object *jet, Real pitch, Real roll ) const;
	void goHome( Int i, Object *jet );
	void flyHome( Int i, Object *jet );
	void patrol( Int i, Object *jet );
	void giveOrder( Int i, Object *jet );
	void traffic();
	void step( Int i );
	Bool orderAlive();
	Bool wanted( Int i ) const;
	Object* plane( Int i ) const;
	Int inTheAir() const;
	Bool hasAmmo( const Object *jet ) const;
	void look( Object *jet, PlaneLook how );

	Plane m_planes[ DECK_MAX_PLANES ];
	Bool m_started;
	Int m_busy;									///< the aircraft that has the deck for itself, -1 = nobody
	Int m_orderType;
	Int m_orderNumber;
	ObjectID m_target;
	Coord3D m_position;
	Int m_shots;
	Int m_source;
	UnsignedInt m_orderFrame;
	UnsignedInt m_alertUntil;
	UnsignedInt m_nextLook;
};
