// -*-c++-*-

/*
 *Copyright:

 Copyright (C) Hidehisa AKIYAMA

 This code is free software; you can redistribute it and/or modify
 it under the terms of the GNU General Public License as published by
 the Free Software Foundation; either version 3, or (at your option)
 any later version.

 This code is distributed in the hope that it will be useful,
 but WITHOUT ANY WARRANTY; without even the implied warranty of
 MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 GNU General Public License for more details.

 You should have received a copy of the GNU General Public License
 along with this code; see the file COPYING.  If not, write to
 the Free Software Foundation, 675 Mass Ave, Cambridge, MA 02139, USA.

 *EndCopyright:
 */

/////////////////////////////////////////////////////////////////////

#ifdef HAVE_CONFIG_H
#include <config.h>
#endif

#include "role_goalie.hpp"

#include "bhv_goalie_basic_move.hpp"
#include "bhv_goalie_chase_ball.hpp"
#include "bhv_goalie_free_kick.hpp"

#include "basic_actions/basic_actions.hpp"
#include "basic_actions/neck_scan_field.hpp"
#include "basic_actions/body_clear_ball.hpp"

#include "player_agent.hpp"
#include "iso_common.hpp"
#include "world_model.hpp"

#include "iso_common.hpp"
#include "iso_params.hpp"
#include <rcsc/geom/rect_2d.h>

#include "iso_context.hpp"

namespace lisan_al_gaib::agent::iso {
const std::string RoleGoalie::NAME( "Goalie" );

/*-------------------------------------------------------------------*/
/*!

 */
/*-------------------------------------------------------------------*/
/*!

 */
bool
RoleGoalie::execute( PlayerAgent * agent )
{
    const Rect2D our_penalty( Vector2D( -agent->world().serverParam().pitchHalfLength(),
                                               -agent->world().serverParam().penaltyAreaHalfWidth() + 1.0 ),
                                     Size2D( agent->world().serverParam().penaltyAreaLength() - 1.0,
                                             agent->world().serverParam().penaltyAreaWidth() - 2.0 ) );

    //////////////////////////////////////////////////////////////
    // play_on play

    // catchable
    if ( agent->world().time().cycle()
         > agent->world().self().catchTime().cycle() + agent->world().serverParam().catchBanCycle()
         && agent->world().ball().distFromSelf() < agent->world().serverParam().catchableArea() - 0.05
         && our_penalty.contains( agent->world().ball().pos() ) )
    {
        dlog.addText( Logger::ROLE,
                      __FILE__": catchable. ball dist=%.1f, my_catchable=%.1f",
                      agent->world().ball().distFromSelf(),
                      agent->world().serverParam().catchableArea() );
        agent->doCatch();
        agent->setNeckAction( new Neck_TurnToBall() );
    }
    else if ( agent->world().self().isKickable() )
    {
        doKick( agent );
    }
    else
    {
        doMove( agent );
    }

    return true;
}

/*-------------------------------------------------------------------*/
/*!

 */
void
RoleGoalie::doKick( PlayerAgent * agent )
{
    Body_ClearBall().execute( agent );
    agent->setNeckAction( new Neck_ScanField() );
}

/*-------------------------------------------------------------------*/
/*!

 */
void
RoleGoalie::doMove( PlayerAgent * agent )
{
    if ( Bhv_GoalieChaseBall::is_ball_chase_situation( agent ) )
    {
        Bhv_GoalieChaseBall().execute( agent );
    }
    else
    {
        Bhv_GoalieBasicMove().execute( agent );
    }
}

} // namespace lisan_al_gaib::agent::iso
