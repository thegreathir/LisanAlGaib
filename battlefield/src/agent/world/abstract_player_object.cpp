// -*-c++-*-

/*!
  \file abstract_player_object.cpp
  \brief abstract player object class Source File
*/

/*
 *Copyright:

 Copyright (C) Hidehisa AKIYAMA

 This code is free software; you can redistribute it and/or
 modify it under the terms of the GNU Lesser General Public
 License as published by the Free Software Foundation; either
 version 3 of the License, or (at your option) any later version.

 This library is distributed in the hope that it will be useful,
 but WITHOUT ANY WARRANTY; without even the implied warranty of
 MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 Lesser General Public License for more details.

 You should have received a copy of the GNU Lesser General Public
 License along with this library; if not, write to the Free Software
 Foundation, Inc., 59 Temple Place, Suite 330, Boston, MA  02111-1307  USA

 *EndCopyright:
 */

/////////////////////////////////////////////////////////////////////

#ifdef HAVE_CONFIG_H
#include <config.h>
#endif

#include "abstract_player_object.hpp"
#include "iso_context.hpp"
#include "world_model.hpp"

#include "iso_params.hpp"

namespace lisan_al_gaib::agent::iso {

/*-------------------------------------------------------------------*/
/*!

*/
AbstractPlayerObject::AbstractPlayerObject( const int id,
                                            const PlayerRuntimeCtx * ctx )
    : M_ctx( ctx ),
      M_id( id ),
      M_side( NEUTRAL ),
      M_unum( Unum_Unknown ),
      M_unum_count( 1000 ),
      M_goalie( false ),
      M_player_type( nullptr ),
      M_card( NO_CARD ),
      M_pos( Vector2D::INVALIDATED ),
      M_pos_count( 1000 ),
      M_seen_pos( Vector2D::INVALIDATED ),
      M_seen_pos_count( 1000 ),
      M_heard_pos( Vector2D::INVALIDATED ),
      M_heard_pos_count( 1000 ),
      M_vel( 0.0, 0.0 ),
      M_vel_count( 1000 ),
      M_seen_vel( 0.0, 0.0 ),
      M_seen_vel_count( 1000 ),
      M_body( 0.0 ),
      M_body_count( 1000 ),
      M_face( 0.0 ),
      M_face_count( 1000 ),
      M_pointto_angle( 0.0 ),
      M_pointto_count( 1000 ),
      M_kicking( false ),
      M_last_seen_move( Vector2D::INVALIDATED ),
      M_last_seen_move_accuracy( 1000 ),
      M_dist_from_ball( 1000.0 ),
      M_angle_from_ball( 0.0 ),
      M_dist_from_self( 1000.0 ),
      M_angle_from_self( 0.0 ),
      M_ball_reach_step( 1000 )
{

}

/*-------------------------------------------------------------------*/
/*!

*/
AbstractPlayerObject::AbstractPlayerObject( const int id,
                                            const SideID side,
                                            const Localization::PlayerT & p,
                                            const PlayerRuntimeCtx * ctx )
    : M_ctx( ctx ),
      M_id( id ),
      M_side( side ),
      M_unum( p.unum_ ),
      M_unum_count( 1000 ),
      M_goalie( p.goalie_ ),
      M_player_type( nullptr ),
      M_pos( p.pos_ ),
      M_pos_count( 0 ),
      M_seen_pos( p.pos_ ),
      M_seen_pos_count( 0 ),
      M_heard_pos( Vector2D::INVALIDATED ),
      M_heard_pos_count( 1000 ),
      M_vel( 0.0, 0.0 ),
      M_vel_count( 1000 ),
      M_seen_vel( 0.0, 0.0 ),
      M_seen_vel_count( 1000 ),
      M_body( 0.0 ),
      M_body_count( 1000 ),
      M_face( 0.0 ),
      M_face_count( 1000 ),
      M_pointto_angle( 0.0 ),
      M_pointto_count( 1000 ),
      M_kicking( false ),
      M_dist_from_ball( 1000.0 ),
      M_angle_from_ball( 0.0 ),
      M_dist_from_self( 1000.0 ),
      M_angle_from_self( 0.0 ),
      M_ball_reach_step( 1000 )
{
    if ( p.unum_ != Unum_Unknown )
    {
        M_unum_count = 0;
    }
}

/*-------------------------------------------------------------------*/
/*!

*/
void
AbstractPlayerObject::setPlayerType( const int id )
{
    M_player_type = M_ctx ? M_ctx->player_type_set.get( id ) : nullptr;
}

/*-------------------------------------------------------------------*/
/*!

*/
double
AbstractPlayerObject::kickRate() const
{
    AngleDeg rel_dir = M_angle_from_ball.degree() - 180.0 - body().degree();
    return M_player_type->kickRate( M_dist_from_ball, rel_dir.degree() );
}

/*-------------------------------------------------------------------*/
bool
AbstractPlayerObject::isKickable( const double buf ) const
{
    if ( ! M_player_type )
    {
        return distFromBall() < ( M_ctx ? M_ctx->server_param.defaultKickableArea() : 1.085 );
    }

    return distFromBall() < M_player_type->kickableArea() - buf;
}

}
