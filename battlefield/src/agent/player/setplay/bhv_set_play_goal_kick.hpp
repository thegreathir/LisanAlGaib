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

#ifndef BHV_SET_PLAY_GOAL_KICK_H
#define BHV_SET_PLAY_GOAL_KICK_H

#include <rcsc/game_time.h>
#include <rcsc/geom/vector_2d.h>
#include "soccer_action.hpp"

#include "iso_common.hpp"

namespace lisan_al_gaib::agent::iso {

// our goal kick

class Bhv_SetPlayGoalKick
    : public SoccerBehavior {
public:

    Bhv_SetPlayGoalKick()
      { }

    bool execute( PlayerAgent * agent );

private:

    void doKick( PlayerAgent * agent );
    bool doSecondKick( PlayerAgent * agent );
    bool doKickWait( PlayerAgent * agent );
    bool doPass( PlayerAgent * agent );
    bool doKickToFarSide( PlayerAgent * agent );

    bool doIntercept( PlayerAgent * agent );
    void doMove( PlayerAgent * agent );
};

} // namespace lisan_al_gaib::agent::iso
#endif
