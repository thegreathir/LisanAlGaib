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

#include "bhv_their_goal_kick_move.hpp"

#include "strategy.hpp"

#include "bhv_set_play.hpp"

#include "basic_actions/body_intercept.hpp"

#include "basic_actions/basic_actions.hpp"
#include "basic_actions/body_go_to_point.hpp"
#include "basic_actions/neck_scan_field.hpp"
#include "basic_actions/neck_turn_to_ball_or_scan.hpp"

#include "player_agent.hpp"
#include "intercept_table.hpp"
#include "iso_common.hpp"

#include "iso_common.hpp"
#include "iso_params.hpp"
#include <rcsc/geom/rect_2d.h>
#include <rcsc/geom/ray_2d.h>

#include "iso_context.hpp"

namespace lisan_al_gaib::agent::iso {
/*-------------------------------------------------------------------*/
/*!

 */
bool
Bhv_TheirGoalKickMove::execute( PlayerAgent * agent )
{
    const Rect2D
        expand_their_penalty
        ( Vector2D( agent->world().serverParam().theirPenaltyAreaLineX() - 0.75,
                    -agent->world().serverParam().penaltyAreaHalfWidth() - 0.75 ),
          Size2D( agent->world().serverParam().penaltyAreaLength() + 0.75,
                  agent->world().serverParam().penaltyAreaWidth() + 1.5 ) );

    const WorldModel & wm = agent->world();

    if ( doChaseBall( agent ) )
    {
        return true;
    }

    Vector2D intersection;

    if ( wm.ball().vel().r() > 0.2 )
    {
        if ( ! expand_their_penalty.contains( wm.ball().pos() )
             || expand_their_penalty.intersection( Ray2D
                                                   ( wm.ball().pos(),
                                                     wm.ball().vel().th() ),
                                                   &intersection, NULL ) != 1
             )
        {
            doNormal( agent );
            return true;
        }
    }
    else
    {
        if ( wm.ball().pos().x > agent->world().serverParam().theirPenaltyAreaLineX() + 7.0
             && wm.ball().pos().absY() < agent->world().serverParam().goalAreaHalfWidth() + 2.0 )
        {
            doNormal( agent );
            return true;
        }

        intersection.x = agent->world().serverParam().theirPenaltyAreaLineX() - 0.76;
        intersection.y = wm.ball().pos().y;
    }


    dlog.addText( Logger::TEAM,
                  __FILE__": penalty area intersection (%.1f %,1f)",
                  intersection.x, intersection.y );

    double min_dist = 100.0;
    wm.getTeammateNearestTo( intersection, 10, &min_dist );
    if ( min_dist < wm.self().pos().dist( intersection ) )
    {
        doNormal( agent );
        return true;
    }

    double dash_power
        = wm.self().getSafetyDashPower( agent->world().serverParam().maxDashPower() * 0.8 );

    if ( intersection.x < agent->world().serverParam().theirPenaltyAreaLineX()
         && wm.self().pos().x > agent->world().serverParam().theirPenaltyAreaLineX() - 0.5 )
    {
        intersection.y = agent->world().serverParam().penaltyAreaHalfWidth() - 0.5;
        if ( wm.self().pos().y < 0.0 ) intersection.y *= -1.0;
    }
    else if ( intersection.y > agent->world().serverParam().penaltyAreaHalfWidth()
              && wm.self().pos().absY() < agent->world().serverParam().penaltyAreaHalfWidth() + 0.5 )
    {
        intersection.y = agent->world().serverParam().penaltyAreaHalfWidth() + 0.5;
        if ( wm.self().pos().y < 0.0 ) intersection.y *= -1.0;
    }

    double dist_thr = wm.ball().distFromSelf() * 0.07;
    if ( dist_thr < 1.0 ) dist_thr = 1.0;

    if ( ! Body_GoToPoint( intersection,
                           dist_thr,
                           dash_power
                           ).execute( agent ) )
    {
        // already there
        Body_TurnToBall().execute( agent );
    }
    agent->setNeckAction( new Neck_ScanField() );
    return true;
}

/*-------------------------------------------------------------------*/
/*!

 */
void
Bhv_TheirGoalKickMove::doNormal( PlayerAgent * agent )
{
    const WorldModel & wm = agent->world();
    double dash_power = Bhv_SetPlay::get_set_play_dash_power( agent );

    Vector2D target_point = (*wm.ctx().strategy).getPosition( wm.self().unum() );

    // attract to ball
    if ( target_point.x > 25.0
         && ( target_point.y * wm.ball().pos().y < 0.0
              || target_point.absY() < 10.0 )
         )
    {
        double ydiff = wm.ball().pos().y - target_point.y;
        target_point.y += ydiff * 0.4;
    }

    // check penalty area
    if ( wm.self().pos().x > agent->world().serverParam().theirPenaltyAreaLineX()
         && target_point.absY() < agent->world().serverParam().penaltyAreaHalfWidth() )
    {
        target_point.y = agent->world().serverParam().penaltyAreaHalfWidth() + 0.5;
        if ( wm.self().pos().y < 0.0 ) target_point.y *= -1.0;
    }

    dlog.addText( Logger::TEAM,
                  __FILE__": doNormal target_point(%.1f %,1f)",
                  target_point.x, target_point.y );

    double dist_thr = wm.ball().distFromSelf() * 0.07;
    if ( dist_thr < 1.0 ) dist_thr = 1.0;
    if ( ! Body_GoToPoint( target_point,
                           dist_thr,
                           dash_power
                           ).execute( agent ) )
    {
        // already there
        Body_TurnToBall().execute( agent );
    }
    agent->setNeckAction( new Neck_TurnToBallOrScan( 0 ) );
}

/*-------------------------------------------------------------------*/
/*!

 */
bool
Bhv_TheirGoalKickMove::doChaseBall( PlayerAgent * agent )
{
    const WorldModel & wm = agent->world();

    if ( wm.ball().vel().r() < 0.2 )
    {
        return false;
    }

    int self_min = wm.interceptTable().selfStep();

    if ( self_min > 10 )
    {
        return false;
    }

    Vector2D get_pos = wm.ball().inertiaPoint( self_min );

    const double pen_x = agent->world().serverParam().theirPenaltyAreaLineX() - 1.0;
    const double pen_y = agent->world().serverParam().penaltyAreaHalfWidth() + 1.0;
    const Rect2D their_penalty
        ( Vector2D( pen_x, -pen_y ),
          Size2D( agent->world().serverParam().penaltyAreaLength() + 1.0,
                  agent->world().serverParam().penaltyAreaWidth() - 2.0 ) );
    if ( their_penalty.contains( get_pos ) )
    {
        return false;
    }

    if ( get_pos.x > pen_x
         && wm.self().pos().x < pen_x
         && wm.self().pos().absY() < pen_y - 0.5 )
    {
        return false;
    }

    dlog.addText( Logger::TEAM,
                  __FILE__": doChaseBall. cycle = %d  get_pos(%.2f %.2f)",
                  self_min, get_pos.x, get_pos.y );

    // can chase !!
    agent->debugClient().addMessage( "GKickGetBall" );
    Body_Intercept().execute( agent );
    agent->setNeckAction( new Neck_TurnToBallOrScan( 0 ) );
    return true;
}

} // namespace lisan_al_gaib::agent::iso
