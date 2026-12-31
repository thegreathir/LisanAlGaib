// -*-c++-*-

/*!
  \file neck_default_intercept_neck.cpp
  \brief default neck action to use with intercept action
*/

/*
 *Copyright:

 Copyright (C) Hiroki SHIMORA, Hidehisa AKIYAMA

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

#include "neck_default_intercept_neck.hpp"

#include "action_chain_graph.hpp"
#include "action_chain_holder.hpp"
#include "cooperative_action.hpp"

#include "basic_actions/neck_turn_to_point.hpp"
#include "basic_actions/neck_turn_to_ball_and_player.hpp"
#include "basic_actions/neck_turn_to_ball_or_scan.hpp"
#include "basic_actions/view_wide.hpp"
#include "basic_actions/view_normal.hpp"
#include "basic_actions/view_synch.hpp"

#include "player_agent.hpp"
#include "intercept_table.hpp"
#include "iso_common.hpp"
#include "iso_params.hpp"

#include "iso_context.hpp"

namespace lisan_al_gaib::agent::iso {
/*-------------------------------------------------------------------*/
/*!

*/
Neck_DefaultInterceptNeck::~Neck_DefaultInterceptNeck()
{
    if ( M_default_view_act )
    {
        delete M_default_view_act;
        M_default_view_act = static_cast< ViewAction * >( 0 );
    }

    if ( M_default_neck_act )
    {
        delete M_default_neck_act;
        M_default_neck_act = static_cast< NeckAction * >( 0 );
    }
}

/*-------------------------------------------------------------------*/
/*!

*/
bool
Neck_DefaultInterceptNeck::execute( PlayerAgent * agent )
{
    if ( doTurnToReceiver( agent ) )
    {
        return true;
    }

    dlog.addText( Logger::TEAM,
                        __FILE__": Neck_DefaultInterceptNeck. default action" );
    agent->debugClient().addMessage( "InterceptNeck" );

    if ( M_default_view_act )
    {
        M_default_view_act->execute( agent );
        agent->debugClient().addMessage( "IN:DefaultView" );
    }

    if ( M_default_neck_act )
    {
        agent->debugClient().addMessage( "IN:DefaultNeck" );
        M_default_neck_act->execute( agent );
    }
    else
    {
        agent->debugClient().addMessage( "IN:BallOrScan" );
        Neck_TurnToBallOrScan( -1 ).execute( agent );
    }

    return true;
}

/*-------------------------------------------------------------------*/
/*!

*/
bool
Neck_DefaultInterceptNeck::doTurnToReceiver( PlayerAgent * agent )
{
    const WorldModel & wm = agent->world();

    if ( wm.interceptTable().selfStep() >= 2 )
    {
        dlog.addText( Logger::TEAM,
                            __FILE__": (doTurnToReceiver) self reach cycle >= 2 " );
        return false;
    }


    const ActionChainGraph & chain_graph = M_chain_graph ? *M_chain_graph : wm.ctx().action_chain_holder->graph();
    const CooperativeAction & first_action = chain_graph.getFirstAction();

    if ( first_action.category() != CooperativeAction::Pass )
    {
        dlog.addText( Logger::TEAM,
                            __FILE__": (doTurnToReceiver) not a pass type action" );
        return false;
    }

    const AbstractPlayerObject * receiver = wm.ourPlayer( first_action.targetPlayerUnum() );

    if ( ! receiver )
    {
        dlog.addText( Logger::TEAM,
                            __FILE__": (doTurnToReceiver) NULL receiver" );
        return false;

    }

    if ( receiver->posCount() <= 0 )
    {
        dlog.addText( Logger::TEAM,
                      __FILE__": (doTurnToReceiver) receiver[%d] pos_count=%d already seen",
                      receiver->unum(),
                      receiver->posCount() );
        return false;
    }


    View_Synch().execute( agent );

    Vector2D face_point = receiver->pos();
    face_point += receiver->vel();

    if ( receiver->distFromBall() > 5.0
         && receiver->pos().x < 35.0 )
    {
        face_point.x += 3.0;
    }

    const Vector2D next_pos = agent->effector().queuedNextMyPos();
    const AngleDeg next_body = agent->effector().queuedNextMyBody();
    const double next_view_half_width = agent->effector().queuedNextViewWidth().width() * 0.5;

    AngleDeg rel_angle = ( face_point - next_pos ).th() - next_body;

    if ( rel_angle.abs() > wm.serverParam().maxNeckAngle() + next_view_half_width - 5.0 )
    {
        dlog.addText( Logger::TEAM,
                      __FILE__": (duTurnToReceiver) receiver[%d] cannot face to face_point=(%.2f %.2f)",
                      receiver->unum(),
                      face_point.x, face_point.y );
        return false;
    }

    dlog.addText( Logger::TEAM,
                  __FILE__": (doTurnToReceiver) receiver[%d] face_point=(%.2f %.2f)",
                  receiver->unum(),
                  face_point.x, face_point.y );

    agent->debugClient().setTarget( receiver->unum() );
    agent->debugClient().addMessage( "InterceptNeck:toReceiver%d",
                                     receiver->unum() );
    agent->debugClient().addLine( wm.self().pos(), face_point );
    agent->debugClient().addCircle( face_point, 3.0 );

    Neck_TurnToPoint( face_point ).execute( agent );

    return true;
}

/*-------------------------------------------------------------------*/
/*!

*/
NeckAction *
Neck_DefaultInterceptNeck::clone() const
{
    if ( M_chain_graph )
    {
        return new Neck_DefaultInterceptNeck( *M_chain_graph,
                                              ( M_default_view_act
                                                ? M_default_view_act->clone()
                                                : static_cast< ViewAction * >( 0 ) ),
                                              ( M_default_neck_act
                                                ? M_default_neck_act->clone()
                                                : static_cast< NeckAction * >( 0 ) ) );
    }
    return new Neck_DefaultInterceptNeck( ( M_default_view_act
                                            ? M_default_view_act->clone()
                                            : static_cast< ViewAction * >( 0 ) ),
                                          ( M_default_neck_act
                                            ? M_default_neck_act->clone()
                                            : static_cast< NeckAction * >( 0 ) ) );
}

} // namespace lisan_al_gaib::agent::iso
