// -*-c++-*-

/*!
  \file bhv_pass_kick_find_receiver.h
  \brief search the pass receiver player and perform pass kick if possible
*/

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

#ifndef BHV_PASS_KICK_FIND_RECEIVER_H
#define BHV_PASS_KICK_FIND_RECEIVER_H

#include "soccer_action.hpp"
#include <rcsc/geom/vector_2d.h>

#include "iso_common.hpp"

namespace lisan_al_gaib::agent::iso {


class WorldModel;


class ActionChainGraph;
class CooperativeAction;

/*!
  \class Bhv_PassKickFindReceiver
  \brief search specified player and perform pass kick if possible
*/
class Bhv_PassKickFindReceiver
    : public SoccerBehavior {

private:
    const ActionChainGraph & M_chain_graph;

public:

    Bhv_PassKickFindReceiver( const ActionChainGraph & chain_graph );

    bool execute( PlayerAgent * agent );

private:

    int kickStep( const WorldModel & wm,
                  const CooperativeAction & pass );

    bool doPassKick( PlayerAgent * agent,
                     const CooperativeAction & pass );

    bool doCheckReceiver( PlayerAgent * agent,
                          const CooperativeAction & pass );

    bool doKeepBall( PlayerAgent * agent,
                     const CooperativeAction & pass );

    Vector2D getKeepBallVel( const WorldModel & wm );

    bool doTurnBodyNeckToReceiver( PlayerAgent * agent,
                                   const CooperativeAction & pass );

    void doSayPass( PlayerAgent * agent,
                    const CooperativeAction & pass );

};

} // namespace lisan_al_gaib::agent::iso
#endif
