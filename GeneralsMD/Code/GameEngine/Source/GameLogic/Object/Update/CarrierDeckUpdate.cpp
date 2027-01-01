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

// FILE: CarrierDeckUpdate.cpp /////////////////////////////////////////////////////////////////////
// Added in December 2026 for the modification World Armies by Alaa Talab - Astrovate (GPL v3, like the rest of this engine).
// Desc: The flight deck of an aircraft carrier that sails (see CarrierDeckUpdate.h)
////////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/Player.h"
#include "Common/RandomValue.h"
#include "Common/Team.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameClient/Drawable.h"
#include "GameClient/FXList.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/Weapon.h"
#include "GameLogic/WeaponSet.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/CarrierDeckUpdate.h"
#include "GameLogic/Module/PhysicsUpdate.h"

static const Real FULL_TURN = 2.0f * PI;
static const Int BLEND_FRAMES = 18;					///< to slide from one track onto the next
static const Int BLEND_LANDING = 50;				///< to slide from the free flight onto the way down
static const UnsignedInt IDLE_FRAMES = 12;	///< an idle aircraft looks for enemies by itself; then it gets the next point of its patrol
static const Real STRIKE_RADIUS = 190.0f;	///< an attack on a place is meant for the enemies so near to it
static const Real RUN_DISTANCE = 460.0f;		///< nearer than this it should have shot by now
static const UnsignedInt QUIET_FRAMES = 4 * LOGICFRAMES_PER_SECOND;	///< attacks so long without a shot, then it flies out
static const UnsignedInt RUN_FRAMES = 60;														///< and so long, before it turns in again
static const UnsignedInt STRIKE_LIFE = 90 * LOGICFRAMES_PER_SECOND;

template< typename T > static T larger( T a, T b ) { return a > b ? a : b; }
template< typename T > static T smaller( T a, T b ) { return a < b ? a : b; }
static Real limit( Real low, Real v, Real high ) { return v < low ? low : v > high ? high : v; }

static Real wrap( Real a )				///< 0 .. one full turn
{
	a -= FULL_TURN * (Real)REAL_TO_INT_FLOOR( a / FULL_TURN );
	return a < 0.0f ? 0.0f : a >= FULL_TURN ? 0.0f : a;
}

static Real nearest( Real a )			///< minus half a turn .. half a turn
{
	a = wrap( a );
	return a > PI ? a - FULL_TURN : a;
}

static Real soft( Real u ) { u = limit( 0.0f, u, 1.0f ); return u * u * (3.0f - 2.0f * u); }

//-------------------------------------------------------------------------------------------------
/** The shortest way to a place with a given heading there: a turn, a straight line, a turn (Dubins). All in turn radii.
		It is worked out again in every frame, so it follows a ship that sails and turns. */
struct WayHome
{
	Real first, line, second;		///< angle, length, angle
	Real length;
	Int turn1, turn2;						///< +1 to the left, -1 to the right
};

static Bool curve( Int word, Real d, Real a, Real b, WayHome &w )
{
	const Real sa = Sin( a ), ca = Cos( a ), sb = Sin( b ), cb = Cos( b ), cab = Cos( a - b );
	Real t, p, q, pp;
	switch( word )
	{
		case 0:		// left, straight, left
			pp = 2.0f + d * d - 2.0f * cab + 2.0f * d * (sa - sb);
			if( pp < 0.0f ) return FALSE;
			p = WWMath::Sqrt( pp ); t = WWMath::Atan2( cb - ca, d + sa - sb ); q = wrap( b - t ); t = wrap( t - a );
			w.turn1 = 1; w.turn2 = 1;
			break;
		case 1:		// right, straight, right
			pp = 2.0f + d * d - 2.0f * cab + 2.0f * d * (sb - sa);
			if( pp < 0.0f ) return FALSE;
			p = WWMath::Sqrt( pp ); t = WWMath::Atan2( ca - cb, d - sa + sb ); q = wrap( t - b ); t = wrap( a - t );
			w.turn1 = -1; w.turn2 = -1;
			break;
		case 2:		// left, straight, right
			pp = -2.0f + d * d + 2.0f * cab + 2.0f * d * (sa + sb);
			if( pp < 0.0f ) return FALSE;
			p = WWMath::Sqrt( pp ); t = WWMath::Atan2( -ca - cb, d + sa + sb ) - WWMath::Atan2( -2.0f, p ); q = wrap( t - b ); t = wrap( t - a );
			w.turn1 = 1; w.turn2 = -1;
			break;
		default:	// right, straight, left
			pp = -2.0f + d * d + 2.0f * cab - 2.0f * d * (sa + sb);
			if( pp < 0.0f ) return FALSE;
			p = WWMath::Sqrt( pp ); t = WWMath::Atan2( ca + cb, d - sa - sb ) - WWMath::Atan2( 2.0f, p ); q = wrap( b - t ); t = wrap( a - t );
			w.turn1 = -1; w.turn2 = 1;
			break;
	}
	// a hair less than a full turn is no turn at all: it comes from the last digits of the numbers
	const Real HAIR = 0.06f;
	if( t > FULL_TURN - HAIR ) t = 0.0f;
	if( q > FULL_TURN - HAIR ) q = 0.0f;
	w.first = t; w.line = p; w.second = q; w.length = t + p + q;
	return TRUE;
}

static WayHome wayHome( Real x, Real y, Real h, Real gx, Real gy, Real gh, Real radius, Int &word )
{
	const Real dx = (gx - x) / radius, dy = (gy - y) / radius, d = WWMath::Sqrt( dx * dx + dy * dy ), th = d > 0.0001f ? WWMath::Atan2( dy, dx ) : h;
	WayHome best, w;
	Int which = -1;
	for( Int i = 0; i < 4; ++i )
	{
		// stay with the curve of the last frame unless another one is clearly shorter
		if( curve( i, d, wrap( h - th ), wrap( gh - th ), w ) && (which < 0 || w.length * (i == word ? 0.92f : 1.0f) < best.length * (which == word ? 0.92f : 1.0f)) )
		{
			best = w;
			which = i;
		}
	}
	if( which < 0 )
	{
		best.first = 0.0f; best.line = d; best.second = 0.0f; best.length = d; best.turn1 = best.turn2 = 1;
	}
	word = which;
	return best;
}

//-------------------------------------------------------------------------------------------------
static Real through( Real a, Real b, Real c, Real d, Real u )	///< smooth curve through b and c (Catmull-Rom)
{
	return b + 0.5f * u * (c - a + u * (2.0f * a - 5.0f * b + 4.0f * c - d + u * (3.0f * (b - c) + d - a)));
}

static DeckPose sample( const DeckTrack &t, Real key )
{
	const Int n = (Int)t.size();
	if( n == 0 )
		return DeckPose();
	if( key < 0.0f && n > 1 )
	{
		// before the beginning: straight on backwards
		DeckPose r = t[ 0 ];
		r.x += (t[ 1 ].x - t[ 0 ].x) * key;
		r.y += (t[ 1 ].y - t[ 0 ].y) * key;
		r.z += (t[ 1 ].z - t[ 0 ].z) * key;
		return r;
	}
	key = limit( 0.0f, key, (Real)(n - 1) );
	const Int i = smaller( (Int)REAL_TO_INT_FLOOR( key ), larger( 0, n - 2 ) );
	const Real u = key - i;
	const DeckPose &a = t[ larger( 0, i - 1 ) ], &b = t[ i ], &c = t[ smaller( n - 1, i + 1 ) ], &d = t[ smaller( n - 1, i + 2 ) ];
	DeckPose r;
	r.x = through( a.x, b.x, c.x, d.x, u );
	r.y = through( a.y, b.y, c.y, d.y, u );
	r.z = through( a.z, b.z, c.z, d.z, u );
	r.yaw = through( a.yaw, b.yaw, c.yaw, d.yaw, u );
	r.pitch = through( a.pitch, b.pitch, c.pitch, d.pitch, u );
	r.roll = through( a.roll, b.roll, c.roll, d.roll, u );
	return r;
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
CarrierDeckUpdateModuleData::CarrierDeckUpdateModuleData()
{
	m_count = 0;
	m_patrol = 1;
	m_keyFrames = 6;
	m_touchFrame = -1;
	m_turnRadius = 85.0f;
	m_patrolRadius = 330.0f;
	m_alertRange = 0.0f;
	m_callRange = 280.0f;
	m_sortieFrames = 60 * LOGICFRAMES_PER_SECOND;
	m_armFrames = 8 * LOGICFRAMES_PER_SECOND;
	m_restFrames = 0;
	m_replaceFrames = 30 * LOGICFRAMES_PER_SECOND;
	m_catapultFrames = LOGICFRAMES_PER_SECOND;
	m_clearFrames = LOGICFRAMES_PER_SECOND;
	m_foldFrames = 0;
	m_launchFX = nullptr;
	m_touchFX = nullptr;
}

//-------------------------------------------------------------------------------------------------
static DeckPose readPose( INI *ini )
{
	DeckPose p;
	p.x = INI::scanReal( ini->getNextToken() );
	p.y = INI::scanReal( ini->getNextToken() );
	p.z = INI::scanReal( ini->getNextToken() );
	p.yaw = INI::scanReal( ini->getNextToken() ) * PI / 180.0f;
	p.pitch = INI::scanReal( ini->getNextToken() ) * PI / 180.0f;
	p.roll = INI::scanReal( ini->getNextToken() ) * PI / 180.0f;
	return p;
}

/// "LandKey = number of the aircraft, x y z yaw pitch roll", in degrees; yaw may go beyond a full turn
void CarrierDeckUpdateModuleData::parseNumberedKey( INI* ini, void *instance, void *store, const void* userData )
{
	const Int i = INI::scanInt( ini->getNextToken() ) - 1;
	if( i < 0 || i >= DECK_MAX_PLANES )
		throw INI_INVALID_DATA;
	((DeckTrack *)store)[ i ].push_back( readPose( ini ) );
}

void CarrierDeckUpdateModuleData::buildFieldParse( MultiIniFieldParse& p )
{
	UpdateModuleData::buildFieldParse( p );
	static const FieldParse dataFieldParse[] =
	{
		{ "Aircraft",					INI::parseAsciiString,					nullptr, offsetof( CarrierDeckUpdateModuleData, m_aircraftName ) },
		{ "Count",						INI::parseInt,									nullptr, offsetof( CarrierDeckUpdateModuleData, m_count ) },
		{ "Patrol",						INI::parseInt,									nullptr, offsetof( CarrierDeckUpdateModuleData, m_patrol ) },
		{ "KeyFrames",				INI::parseInt,									nullptr, offsetof( CarrierDeckUpdateModuleData, m_keyFrames ) },
		{ "TouchFrame",				INI::parseInt,									nullptr, offsetof( CarrierDeckUpdateModuleData, m_touchFrame ) },
		{ "TurnRadius",				INI::parseReal,									nullptr, offsetof( CarrierDeckUpdateModuleData, m_turnRadius ) },
		{ "PatrolRadius",			INI::parseReal,									nullptr, offsetof( CarrierDeckUpdateModuleData, m_patrolRadius ) },
		{ "AlertRange",				INI::parseReal,									nullptr, offsetof( CarrierDeckUpdateModuleData, m_alertRange ) },
		{ "CallRange",				INI::parseReal,									nullptr, offsetof( CarrierDeckUpdateModuleData, m_callRange ) },
		{ "SortieTime",				INI::parseDurationUnsignedInt,	nullptr, offsetof( CarrierDeckUpdateModuleData, m_sortieFrames ) },
		{ "ArmTime",					INI::parseDurationUnsignedInt,	nullptr, offsetof( CarrierDeckUpdateModuleData, m_armFrames ) },
		{ "RestTime",					INI::parseDurationUnsignedInt,	nullptr, offsetof( CarrierDeckUpdateModuleData, m_restFrames ) },
		{ "ReplaceDelay",			INI::parseDurationUnsignedInt,	nullptr, offsetof( CarrierDeckUpdateModuleData, m_replaceFrames ) },
		{ "CatapultTime",			INI::parseDurationUnsignedInt,	nullptr, offsetof( CarrierDeckUpdateModuleData, m_catapultFrames ) },
		{ "ClearTime",				INI::parseDurationUnsignedInt,	nullptr, offsetof( CarrierDeckUpdateModuleData, m_clearFrames ) },
		{ "FoldTime",					INI::parseDurationUnsignedInt,	nullptr, offsetof( CarrierDeckUpdateModuleData, m_foldFrames ) },
		{ "LaunchFX",					INI::parseFXList,								nullptr, offsetof( CarrierDeckUpdateModuleData, m_launchFX ) },
		{ "TouchFX",					INI::parseFXList,								nullptr, offsetof( CarrierDeckUpdateModuleData, m_touchFX ) },
		{ "LandKey",					parseNumberedKey,												nullptr, offsetof( CarrierDeckUpdateModuleData, m_land ) },
		{ "LaunchKey",				parseNumberedKey,												nullptr, offsetof( CarrierDeckUpdateModuleData, m_launch ) },
		{ "ParkKey",					parseNumberedKey,								nullptr, offsetof( CarrierDeckUpdateModuleData, m_park ) },
		{ "LeaveKey",					parseNumberedKey,								nullptr, offsetof( CarrierDeckUpdateModuleData, m_leave ) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add( dataFieldParse );
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
CarrierDeckUpdate::CarrierDeckUpdate( Thing *thing, const ModuleData* moduleData ) : UpdateModule( thing, moduleData )
{
	for( Int i = 0; i < DECK_MAX_PLANES; ++i )
	{
		Plane &p = m_planes[ i ];
		p.m_id = INVALID_ID;
		p.m_state = PLANE_GONE;
		p.m_since = p.m_begun = p.m_air = p.m_idle = 0;
		p.m_blend = BLEND_FRAMES;
		p.m_order = 0;
		p.m_word = -1;
		p.m_angle = p.m_speed = p.m_climb = p.m_turn = p.m_heading = p.m_left = 0.0f;
		p.m_spot.zero();
		p.m_shots = 0;
		p.m_runs = 0;
		p.m_quiet = 0;
		p.m_out = 0;
		p.m_prey = INVALID_ID;
		p.m_final = FALSE;
		p.m_waits = FALSE;
	}
	m_started = FALSE;
	m_busy = -1;
	m_orderType = ORDER_NONE;
	m_orderNumber = 0;
	m_target = INVALID_ID;
	m_position.zero();
	m_shots = NO_MAX_SHOTS_LIMIT;
	m_source = CMD_FROM_AI;
	m_orderFrame = m_alertUntil = m_nextLook = 0;
	setWakeFrame( getObject(), UPDATE_SLEEP_NONE );
}

CarrierDeckUpdate::~CarrierDeckUpdate()
{
}

//-------------------------------------------------------------------------------------------------
Object* CarrierDeckUpdate::plane( Int i ) const
{
	Object *jet = m_planes[ i ].m_state == PLANE_GONE ? nullptr : TheGameLogic->findObjectByID( m_planes[ i ].m_id );
	return jet && !jet->isEffectivelyDead() ? jet : nullptr;
}

Int CarrierDeckUpdate::getSlaveCount() const
{
	Int n = 0;
	for( Int i = 0; i < DECK_MAX_PLANES; ++i )
		n += plane( i ) != nullptr;
	return n;
}

Int CarrierDeckUpdate::inTheAir() const			///< in the air or on the way there
{
	Int n = 0;
	for( Int i = 0; i < DECK_MAX_PLANES; ++i )
		n += m_planes[ i ].m_state >= PLANE_LEAVING && m_planes[ i ].m_state <= PLANE_FLYING;
	return n;
}

const DeckTrack& CarrierDeckUpdate::landing( Int i ) const
{
	const CarrierDeckUpdateModuleData *d = getCarrierDeckUpdateModuleData();
	return d->m_land[ i ].empty() ? d->m_land[ 0 ] : d->m_land[ i ];
}

const DeckTrack& CarrierDeckUpdate::launching( Int i ) const
{
	const CarrierDeckUpdateModuleData *d = getCarrierDeckUpdateModuleData();
	return d->m_launch[ i ].empty() ? d->m_launch[ 0 ] : d->m_launch[ i ];
}

//-------------------------------------------------------------------------------------------------
/// Where the aircraft is now, seen from the ship
DeckPose CarrierDeckUpdate::local( const Object *jet, Real pitch, Real roll ) const
{
	const Coord3D *at = jet->getPosition();
	Vector3 v;
	Matrix3D::Inverse_Transform_Vector( *getObject()->getTransformMatrix(), Vector3( at->x, at->y, at->z ), &v );
	DeckPose p;
	p.x = v.X;
	p.y = v.Y;
	p.z = v.Z;
	p.yaw = nearest( jet->getOrientation() - getObject()->getOrientation() );
	p.pitch = pitch;
	p.roll = roll;
	return p;
}

void CarrierDeckUpdate::place( Object *jet, const DeckPose &pose )
{
	Matrix3D in( 1 ), world;
	in.Set_Translation( Vector3( pose.x, pose.y, pose.z ) );
	in.Rotate_Z( pose.yaw );
	in.Rotate_Y( pose.pitch );
	in.Rotate_X( pose.roll );
	Matrix3D::Multiply( *getObject()->getTransformMatrix(), in, &world );
	jet->setTransformMatrix( &world );
}

/// From now on the ship moves the aircraft
void CarrierDeckUpdate::hold( Object *jet, Bool parked )
{
	AIUpdateInterface *ai = jet->getAIUpdateInterface();
	if( ai )
		ai->aiIdle( CMD_FROM_AI );
	if( jet->getPhysics() )
		jet->getPhysics()->resetDynamicPhysics();		// or it goes on swinging from the speed it had
	jet->setDisabled( DISABLED_HELD );
	jet->setStatus( MAKE_OBJECT_STATUS_MASK2( OBJECT_STATUS_NO_ATTACK, OBJECT_STATUS_NO_COLLISIONS ) );
	if( parked )
		jet->setStatus( MAKE_OBJECT_STATUS_MASK( OBJECT_STATUS_MASKED ) );
}

/// From now on it flies by itself
void CarrierDeckUpdate::release( Object *jet, Real speed )
{
	const Real h = jet->getOrientation();
	Matrix3D m( 1 );
	const Coord3D at = *jet->getPosition();
	m.Set_Translation( Vector3( at.x, at.y, at.z ) );
	m.Rotate_Z( h );
	jet->setTransformMatrix( &m );
	jet->clearDisabled( DISABLED_HELD );
	jet->clearStatus( MAKE_OBJECT_STATUS_MASK3( OBJECT_STATUS_NO_ATTACK, OBJECT_STATUS_NO_COLLISIONS, OBJECT_STATUS_MASKED ) );
	PhysicsBehavior *physics = jet->getPhysics();
	if( physics )
	{
		physics->resetDynamicPhysics();
		Coord3D force;
		force.x = Cos( h ) * speed * physics->getMass();
		force.y = Sin( h ) * speed * physics->getMass();
		force.z = 0.0f;
		physics->applyForce( &force );
	}
}

void CarrierDeckUpdate::look( Object *jet, PlaneLook how )
{
	ModelConditionFlags off, on;
	off.set( MODELCONDITION_DOOR_1_WAITING_TO_CLOSE );
	off.set( MODELCONDITION_DOOR_1_CLOSING );
	off.set( MODELCONDITION_DOOR_1_OPENING );
	off.set( MODELCONDITION_DOOR_1_WAITING_OPEN );
	switch( how )
	{
		case LOOK_FOLDED:		on.set( MODELCONDITION_DOOR_1_WAITING_TO_CLOSE ); break;
		case LOOK_FOLDING:	on.set( MODELCONDITION_DOOR_1_CLOSING ); break;
		case LOOK_OPENING:	on.set( MODELCONDITION_DOOR_1_OPENING ); break;
		case LOOK_WHEELS:		on.set( MODELCONDITION_DOOR_1_WAITING_OPEN ); break;
		default: break;
	}
	jet->clearAndSetModelConditionFlags( off, on );
}

//-------------------------------------------------------------------------------------------------
/// A new aircraft on its place
void CarrierDeckUpdate::make( Int i )
{
	const CarrierDeckUpdateModuleData *d = getCarrierDeckUpdateModuleData();
	const ThingTemplate *kind = TheThingFactory->findTemplate( d->m_aircraftName );
	Object *ship = getObject();
	if( kind == nullptr || d->m_park[ i ].empty() )
		return;
	Team *team = ship->getTeam() ? ship->getTeam() : ship->getControllingPlayer()->getDefaultTeam();
	Object *jet = TheThingFactory->newObject( kind, team );
	if( jet == nullptr )
		return;
	Plane &p = m_planes[ i ];
	jet->setProducer( ship );
	p.m_id = jet->getID();
	p.m_order = 0;
	p.m_waits = FALSE;
	p.m_angle = FULL_TURN * i / larger( 1, d->m_count );
	p.m_off = DeckPose();
	p.m_last = d->m_park[ i ].back();
	hold( jet, TRUE );
	look( jet, LOOK_FOLDED );
	place( jet, p.m_last );
	p.m_state = PLANE_READY;
	p.m_since = TheGameLogic->getFrame();
}

//-------------------------------------------------------------------------------------------------
void CarrierDeckUpdate::begin( Int i, PlaneState state, const DeckTrack *track )
{
	Plane &p = m_planes[ i ];
	p.m_state = state;
	p.m_since = p.m_begun = TheGameLogic->getFrame();
	p.m_blend = BLEND_FRAMES;
	if( track )
	{
		const DeckPose a = sample( *track, 0.0f );
		p.m_off.x = p.m_last.x - a.x;
		p.m_off.y = p.m_last.y - a.y;
		p.m_off.z = p.m_last.z - a.z;
		p.m_off.yaw = nearest( p.m_last.yaw - a.yaw );
		p.m_off.pitch = p.m_last.pitch - a.pitch;
		p.m_off.roll = p.m_last.roll - a.roll;
	}
}

/// One step along a track. TRUE at its end
Bool CarrierDeckUpdate::follow( Int i, Object *jet, const DeckTrack &track )
{
	Plane &p = m_planes[ i ];
	const Int keyFrames = larger( 1, getCarrierDeckUpdateModuleData()->m_keyFrames );
	const Int t = (Int)(TheGameLogic->getFrame() - p.m_since);
	DeckPose a = sample( track, (Real)t / keyFrames );
	const Real k = 1.0f - soft( (Real)(TheGameLogic->getFrame() - p.m_begun) / p.m_blend );
	a.x += p.m_off.x * k;
	a.y += p.m_off.y * k;
	a.z += p.m_off.z * k;
	a.yaw += p.m_off.yaw * k;
	a.pitch += p.m_off.pitch * k;
	a.roll += p.m_off.roll * k;
	place( jet, a );
	p.m_last = a;
	return t >= ((Int)track.size() - 1) * keyFrames;
}

//-------------------------------------------------------------------------------------------------
Bool CarrierDeckUpdate::hasAmmo( const Object *jet ) const
{
	// PRIMARY is the bomb load for a place on the ground, SECONDARY the missile for everything else on the surface
	const Weapon *w = jet->getWeaponInWeaponSlot( m_orderType == ORDER_POSITION ? PRIMARY_WEAPON : SECONDARY_WEAPON );
	return w == nullptr || w->getClipSize() <= 0 || w->getRemainingAmmo() > 0;
}

Bool CarrierDeckUpdate::orderAlive()
{
	if( m_orderType == ORDER_OBJECT )
	{
		const Object *target = TheGameLogic->findObjectByID( m_target );
		if( target == nullptr || target->isEffectivelyDead() )
			m_orderType = ORDER_NONE;
	}
	else if( m_orderType == ORDER_POSITION )
	{
		// every aircraft flies one attack for it, until its bombs are gone
		Bool open = FALSE;
		for( Int i = 0; i < DECK_MAX_PLANES; ++i )
		{
			const Object *jet = plane( i );
			open = open || (jet && (m_planes[ i ].m_order != m_orderNumber || (m_planes[ i ].m_state == PLANE_FLYING && hasAmmo( jet ))));
		}
		if( !open || TheGameLogic->getFrame() > m_orderFrame + STRIKE_LIFE )
			m_orderType = ORDER_NONE;
	}
	return m_orderType != ORDER_NONE;
}

void CarrierDeckUpdate::giveOrder( Int i, Object *jet )
{
	AIUpdateInterface *ai = jet->getAIUpdateInterface();
	Plane &p = m_planes[ i ];
	if( ai == nullptr )
		return;
	p.m_order = m_orderNumber;
	p.m_idle = 0;
	if( m_orderType == ORDER_OBJECT )
	{
		Object *target = TheGameLogic->findObjectByID( m_target );
		if( target )
			ai->aiForceAttackObject( target, m_shots, (CommandSourceType)m_source );
	}
	else if( m_orderType == ORDER_POSITION )
	{
		// The bombs are for the enemies who are there; only if there is nobody they fall on the place itself
		PartitionFilterRelationship enemy( getObject(), PartitionFilterRelationship::ALLOW_ENEMIES );
		PartitionFilterAlive alive;
		PartitionFilterSameMapStatus here( getObject() );
		PartitionFilterStealthedAndUndetected seen( getObject(), FALSE );
		KindOfMaskType no = MAKE_KINDOF_MASK( KINDOF_UNATTACKABLE );
		no.set( KINDOF_PROJECTILE );
		no.set( KINDOF_AIRCRAFT );
		PartitionFilterAcceptByKindOf kind( KINDOFMASK_NONE, no );
		PartitionFilter *filters[] = { &enemy, &alive, &here, &seen, &kind, nullptr };
		SimpleObjectIterator *around = ThePartitionManager->iterateObjectsInRange( &m_position, STRIKE_RADIUS, FROM_CENTER_2D, filters, ITER_SORTED_NEAR_TO_FAR );
		MemoryPoolObjectHolder hold( around );
		Object *marks[ 6 ];
		Int n = 0;
		for( Object *o = around->first(); o && n < 6; o = around->next() )
			marks[ n++ ] = o;
		jet->releaseWeaponLock( LOCKED_TEMPORARILY );
		jet->setWeaponLock( PRIMARY_WEAPON, LOCKED_TEMPORARILY );
		if( n > 0 )
			ai->aiForceAttackObject( marks[ GameLogicRandomValue( 0, n - 1 ) ], NO_MAX_SHOTS_LIMIT, (CommandSourceType)m_source );
		else
			ai->aiAttackPosition( &m_position, NO_MAX_SHOTS_LIMIT, (CommandSourceType)m_source );
	}
}

/// The next point on the circle around the ship
void CarrierDeckUpdate::patrol( Int i, Object *jet )
{
	const CarrierDeckUpdateModuleData *d = getCarrierDeckUpdateModuleData();
	AIUpdateInterface *ai = jet->getAIUpdateInterface();
	Plane &p = m_planes[ i ];
	if( ai == nullptr )
		return;
	p.m_angle = wrap( p.m_angle + FULL_TURN / 6.0f );
	Coord3D to = *getObject()->getPosition();
	to.x += Cos( p.m_angle ) * d->m_patrolRadius;
	to.y += Sin( p.m_angle ) * d->m_patrolRadius;
	ai->aiMoveToPosition( &to, CMD_FROM_AI );
	p.m_idle = 0;
}

//-------------------------------------------------------------------------------------------------
void CarrierDeckUpdate::goHome( Int i, Object *jet )
{
	Plane &p = m_planes[ i ];
	const PhysicsBehavior *physics = jet->getPhysics();
	p.m_speed = physics ? physics->getVelocityMagnitude() : 0.0f;
	p.m_climb = 0.0f;
	p.m_word = -1;
	p.m_waits = FALSE;
	p.m_final = FALSE;
	p.m_state = PLANE_HOMING;
	p.m_since = TheGameLogic->getFrame();
	p.m_last = local( jet, 0.0f, 0.0f );
	p.m_heading = jet->getOrientation();
	p.m_spot = *jet->getPosition();
	p.m_left = 100000.0f;				// not known yet
	hold( jet, FALSE );
}

/// One frame of the way home: around the curve to the beginning of LandKey, slower and lower on the way
void CarrierDeckUpdate::flyHome( Int i, Object *jet )
{
	const CarrierDeckUpdateModuleData *d = getCarrierDeckUpdateModuleData();
	Plane &p = m_planes[ i ];
	const Real perFrame = 1.0f / larger( 1, d->m_keyFrames );
	const DeckPose a = sample( landing( i ), 0.0f ), b = sample( landing( i ), 1.0f );
	const Real goal = WWMath::Sqrt( sqr( b.x - a.x ) + sqr( b.y - a.y ) ) * perFrame;			// speed with which the landing begins
	Vector3 gate;
	Matrix3D::Transform_Vector( *getObject()->getTransformMatrix(), Vector3( a.x, a.y, a.z ), &gate );
	const Real gateHeading = getObject()->getOrientation() + a.yaw;
	const PhysicsBehavior *sails = getObject()->getPhysics();
	const Real meet = goal + (sails ? sails->getVelocityMagnitude() : 0.0f);			// over ground: the deck moves on

	// Its own place and course, not those of the jet: the AI also runs while it is held, and its locomotor keeps turning it on a circle and lifts it to its flying height.
	Coord3D at = p.m_spot;
	Real h = p.m_heading;
	const Real radius = d->m_turnRadius, cg = Cos( gateHeading ), sg = Sin( gateHeading );
	const Real gx = gate.X - at.x, gy = gate.Y - at.y;
	const Real ahead = gx * cg + gy * sg, beside = gy * cg - gx * sg, off = nearest( gateHeading - h );

	// First a curve to a point well behind the ship, then a straight last part with small corrections, as real pilots fly it. An aircraft that had to meet
	// one point exactly would miss it by a hair and fly another circle, again and again. Only one that is still too far beside at the end goes around.
	const Bool mine = m_busy == i;
	if( !p.m_final && mine && ahead > radius * 0.5f && ahead < radius * 2.5f && fabs( beside ) < radius * 0.7f && fabs( off ) < 1.1f )
		p.m_final = TRUE;
	if( p.m_final && ahead <= meet )
	{
		if( mine && fabs( beside ) < 14.0f && fabs( off ) < 0.25f )
		{
			begin( i, PLANE_LANDING, &landing( i ) );
			look( jet, LOOK_WHEELS );
			const DeckPose first = sample( landing( i ), 0.0f );
			p.m_off.x = p.m_last.x - first.x;
			p.m_off.y = p.m_last.y - first.y;
			p.m_off.z = p.m_last.z - first.z;
			p.m_blend = BLEND_LANDING;
			p.m_since -= 1;			// one frame on at once: no picture in which it stands still in the air
			p.m_begun -= 1;
			follow( i, jet, landing( i ) );
			return;
		}
		p.m_final = FALSE;
		p.m_word = -1;
	}
	const WayHome way = wayHome( at.x, at.y, h, gate.X - cg * radius, gate.Y - sg * radius, gateHeading, radius, p.m_word );
	const Real left = p.m_final ? WWMath::Sqrt( ahead * ahead + beside * beside ) : (way.length + 1.0f) * radius;

	p.m_left = left;
	p.m_waits = p.m_waits || left < d->m_callRange + radius;			// once called in it stays so, also when a circle makes its way longer again
	if( left < 260.0f )
		look( jet, LOOK_WHEELS );
	const Bool round = p.m_waits && !mine;			// the deck is not free: another circle

	// how fast
	const Real wish = meet + (larger( p.m_speed, meet * 1.6f ) - meet) * limit( 0.0f, (left - 30.0f) / 320.0f, 1.0f );
	p.m_speed += limit( -goal * 0.03f, wish - p.m_speed, goal * 0.03f );
	const Real go = p.m_speed, most = go / radius;

	// where to
	Real turn = 0.0f;
	if( p.m_final )
		turn = limit( -most * 1.2f, nearest( gateHeading + WWMath::Atan2( beside, radius * 0.4f ) - h ) * 0.14f, most * 1.2f );
	else if( round )
		turn = most;
	else if( way.first > 0.0001f )
		turn = way.turn1 * smaller( way.first, most );
	else if( way.line * radius < go )
		turn = way.turn2 * smaller( way.second, most );
	const Real middle = h + turn * 0.5f;
	at.x += Cos( middle ) * go;
	at.y += Sin( middle ) * go;
	h = nearest( h + turn );
	p.m_heading = h;

	// how high: a slope that ends at the height of the gate, softly
	const Real wanted = round ? larger( at.z, gate.Z + 45.0f ) : gate.Z + smaller( larger( at.z - gate.Z, 0.0f ), larger( 0.0f, left - 25.0f ) * 0.30f );
	const Real climb = limit( -go * 0.36f, (wanted - at.z) * 0.10f, go * 0.30f );
	p.m_climb += limit( -go * 0.012f, climb - p.m_climb, go * 0.012f );
	at.z += p.m_climb;
	p.m_spot = at;

	// how it lies in the air
	const Real pitch = -WWMath::Atan2( p.m_climb, go ) - 0.09f * soft( 1.0f - left / 260.0f );
	const Real roll = -limit( -0.72f, turn * LOGICFRAMES_PER_SECOND * 0.62f, 0.72f );
	const Real newPitch = p.m_last.pitch + (pitch - p.m_last.pitch) * 0.12f, newRoll = p.m_last.roll + limit( -0.065f, (roll - p.m_last.roll) * 0.11f, 0.065f );

	Matrix3D m( 1 );
	m.Set_Translation( Vector3( at.x, at.y, at.z ) );
	m.Rotate_Z( h );
	m.Rotate_Y( newPitch );
	m.Rotate_X( newRoll );
	jet->setTransformMatrix( &m );
	p.m_last = local( jet, newPitch, newRoll );
	p.m_last.yaw = nearest( h - getObject()->getOrientation() );
}

//-------------------------------------------------------------------------------------------------
/// Should this one, ready on its place, take off?
Bool CarrierDeckUpdate::wanted( Int i ) const
{
	const CarrierDeckUpdateModuleData *d = getCarrierDeckUpdateModuleData();
	const UnsignedInt now = TheGameLogic->getFrame();
	if( getObject()->isDisabled() )
		return FALSE;
	if( m_orderType == ORDER_OBJECT || now < m_alertUntil )
		return TRUE;
	if( m_orderType == ORDER_POSITION )
		return m_planes[ i ].m_order != m_orderNumber;
	return inTheAir() < d->m_patrol && now >= m_planes[ i ].m_since + d->m_restFrames;
}

/// Who gets the deck next: first those who come home, then the one that has waited longest
void CarrierDeckUpdate::traffic()
{
	const CarrierDeckUpdateModuleData *d = getCarrierDeckUpdateModuleData();
	if( m_busy >= 0 && plane( m_busy ) == nullptr )
		m_busy = -1;
	if( m_busy >= 0 )
		return;
	Int next = -1;
	for( Int i = 0; i < DECK_MAX_PLANES; ++i )
		if( m_planes[ i ].m_state == PLANE_HOMING && m_planes[ i ].m_waits && plane( i ) && (next < 0 || m_planes[ i ].m_since < m_planes[ next ].m_since) )
			next = i;
	if( next >= 0 )
	{
		m_busy = next;
		return;
	}
	for( Int i = 0; i < DECK_MAX_PLANES; ++i )
		if( m_planes[ i ].m_state == PLANE_READY && plane( i ) && wanted( i ) && (next < 0 || m_planes[ i ].m_since < m_planes[ next ].m_since) )
			next = i;
	if( next >= 0 )
	{
		// no start that would still be under way when somebody who comes home needs the deck
		const Int start = ((Int)d->m_leave[ next ].size() - 1) * d->m_keyFrames + (Int)d->m_catapultFrames + (Int)d->m_clearFrames + 15;
		for( Int i = 0; i < DECK_MAX_PLANES; ++i )
			if( m_planes[ i ].m_state == PLANE_HOMING && plane( i ) && m_planes[ i ].m_left - d->m_callRange < start * larger( m_planes[ i ].m_speed, 2.0f ) )
				return;
		m_busy = next;
		Object *jet = plane( next );
		jet->clearStatus( MAKE_OBJECT_STATUS_MASK( OBJECT_STATUS_MASKED ) );
		if( jet->getDrawable() )
			jet->getDrawable()->enableAmbientSound( TRUE );
		begin( next, PLANE_LEAVING, &d->m_leave[ next ] );
	}
}

//-------------------------------------------------------------------------------------------------
void CarrierDeckUpdate::step( Int i )
{
	const CarrierDeckUpdateModuleData *d = getCarrierDeckUpdateModuleData();
	const UnsignedInt now = TheGameLogic->getFrame();
	Plane &p = m_planes[ i ];

	if( p.m_state == PLANE_GONE )
	{
		if( now >= p.m_since + d->m_replaceFrames && !getObject()->isDisabled() )
			make( i );
		return;
	}

	Object *jet = plane( i );
	if( jet == nullptr )
	{
		// shot down: let it fall
		Object *wreck = TheGameLogic->findObjectByID( p.m_id );
		if( wreck && wreck->isDisabledByType( DISABLED_HELD ) )
			release( wreck, p.m_state == PLANE_HOMING || p.m_state == PLANE_LAUNCH ? p.m_speed : 0.0f );
		if( m_busy == i )
			m_busy = -1;
		p.m_state = PLANE_GONE;
		p.m_since = now;
		p.m_id = INVALID_ID;
		return;
	}

	AIUpdateInterface *ai = jet->getAIUpdateInterface();
	switch( p.m_state )
	{
		case PLANE_ARMING:
		{
			place( jet, p.m_last );
			const Real part = d->m_armFrames ? (Real)(now - p.m_since) / d->m_armFrames : 1.0f;
			if( (now - p.m_since) % 10 == 0 )
				jet->attemptHealing( jet->getBodyModule()->getMaxHealth() * 12.0f / larger( 12u, d->m_armFrames ), getObject() );
			if( part >= 1.0f )
			{
				for( Int s = 0; s < WEAPONSLOT_COUNT; ++s )
				{
					Weapon *w = jet->getWeaponInWeaponSlot( (WeaponSlotType)s );
					if( w )
						w->setClipPercentFull( 1.0f, FALSE );
				}
				p.m_state = PLANE_READY;
				p.m_since = now;
			}
			break;
		}

		case PLANE_READY:
			place( jet, p.m_last );
			break;

		case PLANE_LEAVING:
			if( (Int)(now - p.m_since) == larger( 1, ((Int)d->m_leave[ i ].size() - 1) * d->m_keyFrames - (Int)d->m_foldFrames ) )
				look( jet, LOOK_OPENING );
			if( follow( i, jet, d->m_leave[ i ] ) )
			{
				// an aircraft that starts from its place has had no time for it on the way
				look( jet, ((Int)d->m_leave[ i ].size() - 1) * d->m_keyFrames > (Int)d->m_foldFrames ? LOOK_WHEELS : LOOK_OPENING );
				p.m_state = PLANE_CATAPULT;
				p.m_since = now;
				jet->setModelConditionState( MODELCONDITION_JETEXHAUST );
				jet->setModelConditionState( MODELCONDITION_JETAFTERBURNER );
			}
			break;

		case PLANE_CATAPULT:
			place( jet, p.m_last );
			if( now >= p.m_since + d->m_catapultFrames )
			{
				look( jet, LOOK_WHEELS );
				FXList::doFXObj( d->m_launchFX, jet );
				begin( i, PLANE_LAUNCH, &launching( i ) );
				p.m_air = now;
			}
			break;

		case PLANE_LAUNCH:
		{
			const Coord3D before = *jet->getPosition();
			const Bool done = follow( i, jet, launching( i ) );
			const Coord3D after = *jet->getPosition();
			p.m_speed = WWMath::Sqrt( sqr( after.x - before.x ) + sqr( after.y - before.y ) );
			if( m_busy == i && now >= p.m_since + d->m_clearFrames )
				m_busy = -1;
			if( done )
			{
				if( m_busy == i )
					m_busy = -1;
				release( jet, p.m_speed );
				jet->clearModelConditionState( MODELCONDITION_JETAFTERBURNER );
				look( jet, LOOK_FLIGHT );
				p.m_state = PLANE_FLYING;
				p.m_since = now;
				p.m_idle = 0;
				p.m_turn = 0.0f;
				p.m_heading = jet->getOrientation();
				p.m_quiet = now;
				p.m_out = 0;
				p.m_runs = 0;
				if( orderAlive() )
					giveOrder( i, jet );
				else
					patrol( i, jet );
			}
			break;
		}

		case PLANE_FLYING:
		{
			const Real h = jet->getOrientation();
			p.m_turn += (nearest( h - p.m_heading ) - p.m_turn) * 0.15f;
			p.m_heading = h;
			const Bool idle = ai == nullptr || ai->isIdle();
			p.m_idle = idle ? (p.m_idle ? p.m_idle : now) : 0;
			const Bool order = orderAlive();

			// A target inside its turning circle never comes in front of its nose, so it would circle around it for ever: it flies out and comes in again, as real pilots do
			const Bool fights = jet->testStatus( OBJECT_STATUS_IS_ATTACKING );
			Int shots = 0;
			for( Int s = 0; s < WEAPONSLOT_COUNT; ++s )
				if( const Weapon *w = jet->getWeaponInWeaponSlot( (WeaponSlotType)s ) )
					shots += w->getRemainingAmmo();
			if( shots != p.m_shots )
			{
				p.m_shots = shots;
				p.m_quiet = now;
				p.m_runs = 0;
			}
			if( p.m_out )
			{
				if( now < p.m_out )
					break;
				p.m_out = 0;
				p.m_quiet = now;
				Object *prey = TheGameLogic->findObjectByID( p.m_prey );
				if( order && hasAmmo( jet ) )
				{
					giveOrder( i, jet );
					break;
				}
				if( ai && prey && !prey->isEffectivelyDead() )
				{
					ai->aiAttackObject( prey, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI );
					break;
				}
			}
			const Object *foe = fights && ai ? ai->getCurrentVictim() : nullptr;
			const Coord3D *aim = foe ? foe->getPosition() : m_orderType == ORDER_POSITION ? &m_position : jet->getPosition();
			if( !fights || sqr( aim->x - jet->getPosition()->x ) + sqr( aim->y - jet->getPosition()->y ) > sqr( RUN_DISTANCE ) )		// the way there does not count
				p.m_quiet = now;
			else if( ai && now >= p.m_quiet + QUIET_FRAMES )
			{
				if( ++p.m_runs > 3 )
				{
					goHome( i, jet );
					break;
				}
				const Object *prey = ai->getCurrentVictim();
				p.m_prey = prey ? prey->getID() : INVALID_ID;
				p.m_out = now + RUN_FRAMES;
				Coord3D to = *jet->getPosition();
				to.x += Cos( h ) * 900.0f;
				to.y += Sin( h ) * 900.0f;
				ai->aiMoveToPosition( &to, CMD_FROM_AI );
				break;
			}
			if( order && hasAmmo( jet ) && (p.m_order != m_orderNumber || idle) )
			{
				giveOrder( i, jet );
				break;
			}
			const Bool attacks = jet->testStatus( OBJECT_STATUS_IS_ATTACKING );
			const BodyModuleInterface *body = jet->getBodyModule();
			const Weapon *bombs = jet->getWeaponInWeaponSlot( PRIMARY_WEAPON ), *missiles = jet->getWeaponInWeaponSlot( SECONDARY_WEAPON );
			const Bool empty = (bombs && bombs->getClipSize() > 0 && bombs->getRemainingAmmo() == 0) || (missiles && missiles->getClipSize() > 0 && missiles->getRemainingAmmo() == 0);
			if( empty || body->getHealth() < body->getMaxHealth() * 0.4f || (!attacks && now > p.m_air + d->m_sortieFrames) )
				goHome( i, jet );
			else if( p.m_idle && now >= p.m_idle + IDLE_FRAMES )
				patrol( i, jet );
			break;
		}

		case PLANE_HOMING:
			flyHome( i, jet );
			break;

		case PLANE_LANDING:
			if( (Int)(now - p.m_since) == d->m_touchFrame )
				FXList::doFXObj( d->m_touchFX, jet );
			if( follow( i, jet, landing( i ) ) )
			{
				jet->clearModelConditionState( MODELCONDITION_JETEXHAUST );
				begin( i, PLANE_PARKING, &d->m_park[ i ] );
				look( jet, LOOK_FOLDING );
			}
			break;

		case PLANE_PARKING:
			if( follow( i, jet, d->m_park[ i ] ) )
			{
				if( m_busy == i )
					m_busy = -1;
				p.m_last = d->m_park[ i ].back();
				p.m_state = PLANE_ARMING;
				look( jet, LOOK_FOLDED );
				p.m_since = now;
				jet->setStatus( MAKE_OBJECT_STATUS_MASK( OBJECT_STATUS_MASKED ) );
				if( jet->getDrawable() )
					jet->getDrawable()->enableAmbientSound( FALSE );
			}
			break;
	}
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime CarrierDeckUpdate::update()
{
	const CarrierDeckUpdateModuleData *d = getCarrierDeckUpdateModuleData();
	Object *ship = getObject();
	if( ship->isEffectivelyDead() || d->m_land[ 0 ].empty() || d->m_launch[ 0 ].empty() )
		return UPDATE_SLEEP_NONE;

	const Int count = smaller( d->m_count, (Int)DECK_MAX_PLANES );
	if( !m_started )
	{
		m_started = TRUE;
		for( Int i = 0; i < count; ++i )
			make( i );
	}

	const UnsignedInt now = TheGameLogic->getFrame();
	if( now >= m_nextLook )
	{
		m_nextLook = now + LOGICFRAMES_PER_SECOND;
		if( d->m_alertRange > 0.0f )
		{
			KindOfMaskType no = MAKE_KINDOF_MASK( KINDOF_UNATTACKABLE );
			no.set( KINDOF_PROJECTILE );
			PartitionFilterRelationship enemy( ship, PartitionFilterRelationship::ALLOW_ENEMIES );
			PartitionFilterAlive alive;
			PartitionFilterSameMapStatus here( ship );
			PartitionFilterStealthedAndUndetected seen( ship, FALSE );
			PartitionFilterAcceptByKindOf kind( KINDOFMASK_NONE, no );
			PartitionFilter *filters[] = { &enemy, &alive, &here, &seen, &kind, nullptr };
			if( ThePartitionManager->getClosestObject( ship, d->m_alertRange, FROM_CENTER_2D, filters ) )
				m_alertUntil = now + 8 * LOGICFRAMES_PER_SECOND;
		}
		// Who shoots at the ship gets a visit, and what the ship attacks its aircraft attack too: a click of the player reaches them directly, but not the
		// orders of scripts and of the computer player, nor what the ship finds by itself.
		const Bool free = m_orderType == ORDER_NONE || (m_orderType == ORDER_OBJECT && m_source == CMD_FROM_AI);
		Object *foe = ship->getAIUpdateInterface() ? ship->getAIUpdateInterface()->getCurrentVictim() : nullptr;
		const BodyModuleInterface *body = ship->getBodyModule();
		const DamageInfo *hit = body->getLastDamageInfo();
		const UnsignedInt *when = body->getLastDamageTimestamp();
		if( hit && when && now > 60 && *when + 3 * LOGICFRAMES_PER_SECOND >= now )
		{
			Object *by = TheGameLogic->findObjectByID( hit->in.m_sourceID );
			if( by && !by->isEffectivelyDead() && ship->getRelationship( by ) == ENEMIES )
			{
				m_alertUntil = now + 8 * LOGICFRAMES_PER_SECOND;
				if( foe == nullptr && m_orderType == ORDER_NONE )
					foe = by;
			}
		}
		if( foe && free && foe != ship && !foe->isEffectivelyDead() && !foe->isKindOf( KINDOF_PROJECTILE ) && (m_orderType == ORDER_NONE || foe->getID() != m_target) )
			orderSlavesToAttackTarget( foe, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI );
	}

	orderAlive();
	for( Int i = 0; i < count; ++i )
		step( i );
	traffic();
	return UPDATE_SLEEP_NONE;
}

//-------------------------------------------------------------------------------------------------
/// The ship sinks: what stands on it goes with it, what flies has no place to land
void CarrierDeckUpdate::onDie( const DamageInfo *damageInfo )
{
	for( Int i = 0; i < DECK_MAX_PLANES; ++i )
	{
		Object *jet = plane( i );
		if( jet == nullptr )
			continue;
		const Int state = m_planes[ i ].m_state;
		if( state == PLANE_FLYING )
			jet->kill();
		else if( state == PLANE_HOMING || state == PLANE_LAUNCH )
		{
			release( jet, m_planes[ i ].m_speed );
			jet->kill();
		}
		else
			TheGameLogic->destroyObject( jet );
		m_planes[ i ].m_state = PLANE_GONE;
	}
}

void CarrierDeckUpdate::onDelete()
{
	UpdateModule::onDelete();
	for( Int i = 0; i < DECK_MAX_PLANES; ++i )
	{
		Object *jet = plane( i );
		if( jet )
			TheGameLogic->destroyObject( jet );
		m_planes[ i ].m_state = PLANE_GONE;
	}
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
Object* CarrierDeckUpdate::getClosestSlave( const Coord3D *pos )
{
	Object *best = nullptr;
	Real distance = 0.0f;
	for( Int i = 0; i < DECK_MAX_PLANES; ++i )
	{
		Object *jet = plane( i );
		const Real q = jet ? ThePartitionManager->getDistanceSquared( jet, pos, FROM_CENTER_2D ) : 0.0f;
		if( jet && (best == nullptr || q < distance) )
		{
			best = jet;
			distance = q;
		}
	}
	return best;
}

void CarrierDeckUpdate::orderSlavesToAttackTarget( Object *target, Int maxShotsToFire, CommandSourceType cmdSource )
{
	if( target == nullptr || target == getObject() )
		return;
	m_orderType = ORDER_OBJECT;
	m_target = target->getID();
	m_shots = maxShotsToFire;
	m_source = cmdSource;
	m_orderFrame = TheGameLogic->getFrame();
	++m_orderNumber;
}

void CarrierDeckUpdate::orderSlavesToAttackPosition( const Coord3D *pos, Int maxShotsToFire, CommandSourceType cmdSource )
{
	m_orderType = ORDER_POSITION;
	m_position = *pos;
	m_shots = maxShotsToFire;
	m_source = cmdSource;
	m_orderFrame = TheGameLogic->getFrame();
	++m_orderNumber;
}

void CarrierDeckUpdate::orderSlavesToGoIdle( CommandSourceType cmdSource )
{
	m_orderType = ORDER_NONE;
	for( Int i = 0; i < DECK_MAX_PLANES; ++i )
	{
		Object *jet = m_planes[ i ].m_state == PLANE_FLYING ? plane( i ) : nullptr;
		if( jet && jet->getAIUpdateInterface() )
			jet->getAIUpdateInterface()->aiIdle( cmdSource );
	}
}

CanAttackResult CarrierDeckUpdate::getCanAnySlavesAttackSpecificTarget( AbleToAttackType attackType, const Object *target, CommandSourceType cmdSource )
{
	CanAttackResult result = ATTACKRESULT_NOT_POSSIBLE;
	for( Int i = 0; i < DECK_MAX_PLANES; ++i )
	{
		const Object *jet = plane( i );
		if( jet )
		{
			const CanAttackResult r = jet->getAbleToAttackSpecificObject( attackType, target, cmdSource );
			if( r == ATTACKRESULT_POSSIBLE || r == ATTACKRESULT_POSSIBLE_AFTER_MOVING )
				return r;
			if( r == ATTACKRESULT_INVALID_SHOT )
				result = r;
		}
	}
	return result;
}

CanAttackResult CarrierDeckUpdate::getCanAnySlavesUseWeaponAgainstTarget( AbleToAttackType attackType, const Object *victim, const Coord3D *pos, CommandSourceType cmdSource )
{
	CanAttackResult result = ATTACKRESULT_NOT_POSSIBLE;
	for( Int i = 0; i < DECK_MAX_PLANES; ++i )
	{
		const Object *jet = plane( i );
		if( jet )
		{
			const CanAttackResult r = jet->getAbleToUseWeaponAgainstTarget( attackType, victim, pos, cmdSource );
			if( r == ATTACKRESULT_POSSIBLE || r == ATTACKRESULT_POSSIBLE_AFTER_MOVING )
				return r;
			if( r == ATTACKRESULT_INVALID_SHOT )
				result = r;
		}
	}
	return result;
}

Bool CarrierDeckUpdate::canAnySlavesAttack()
{
	return getSlaveCount() > 0;		// those on deck take off when the order comes
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void CarrierDeckUpdate::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
}

static void xferPose( Xfer *xfer, DeckPose &p )
{
	xfer->xferReal( &p.x );
	xfer->xferReal( &p.y );
	xfer->xferReal( &p.z );
	xfer->xferReal( &p.yaw );
	xfer->xferReal( &p.pitch );
	xfer->xferReal( &p.roll );
}

void CarrierDeckUpdate::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );

	for( Int i = 0; i < DECK_MAX_PLANES; ++i )
	{
		Plane &p = m_planes[ i ];
		xfer->xferObjectID( &p.m_id );
		xfer->xferInt( &p.m_state );
		xfer->xferUnsignedInt( &p.m_since );
		xfer->xferUnsignedInt( &p.m_begun );
		xfer->xferInt( &p.m_blend );
		xfer->xferUnsignedInt( &p.m_air );
		xfer->xferUnsignedInt( &p.m_idle );
		xfer->xferInt( &p.m_order );
		xfer->xferInt( &p.m_word );
		xfer->xferBool( &p.m_final );
		xfer->xferInt( &p.m_shots );
		xfer->xferInt( &p.m_runs );
		xfer->xferUnsignedInt( &p.m_quiet );
		xfer->xferUnsignedInt( &p.m_out );
		xfer->xferObjectID( &p.m_prey );
		xfer->xferReal( &p.m_angle );
		xfer->xferReal( &p.m_speed );
		xfer->xferReal( &p.m_climb );
		xfer->xferReal( &p.m_turn );
		xfer->xferReal( &p.m_heading );
		xfer->xferReal( &p.m_left );
		xfer->xferCoord3D( &p.m_spot );
		xfer->xferBool( &p.m_waits );
		xferPose( xfer, p.m_last );
		xferPose( xfer, p.m_off );
	}
	xfer->xferBool( &m_started );
	xfer->xferInt( &m_busy );
	xfer->xferInt( &m_orderType );
	xfer->xferInt( &m_orderNumber );
	xfer->xferObjectID( &m_target );
	xfer->xferCoord3D( &m_position );
	xfer->xferInt( &m_shots );
	xfer->xferInt( &m_source );
	xfer->xferUnsignedInt( &m_orderFrame );
	xfer->xferUnsignedInt( &m_alertUntil );
	xfer->xferUnsignedInt( &m_nextLook );
}

void CarrierDeckUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}
