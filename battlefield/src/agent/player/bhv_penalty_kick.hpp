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

#ifndef TOKYOTECH_BHV_PENALTY_KICK_H
#define TOKYOTECH_BHV_PENALTY_KICK_H

#include "soccer_action.hpp"
#include <rcsc/geom/vector_2d.h>

#include "iso_common.hpp"

namespace lisan_al_gaib::agent::iso {

class ServerParam;

class Bhv_PenaltyKick
    : public SoccerBehavior {
private:

public:

    bool execute( PlayerAgent * agent );

private:

    bool doKickerWait( PlayerAgent * agent );
    bool doKickerSetup( PlayerAgent * agent );
    bool doKickerReady( PlayerAgent * agent );
    bool doKicker( PlayerAgent * agent );

    // used only for one kick PK
    bool doOneKickShoot( PlayerAgent * agent );
    // used only for multi kick PK
    bool doShoot( PlayerAgent * agent );
    bool getShootTarget( const PlayerAgent * agent,
                         Vector2D * point,
                         double * first_speed );
    bool doDribble( PlayerAgent * agent );


    bool doGoalieWait( PlayerAgent * agent );
    bool doGoalieSetup( PlayerAgent * agent );
    bool doGoalie( PlayerAgent * agent );

    bool doGoalieBasicMove( PlayerAgent * agent );
    Vector2D getGoalieMovePos( const Vector2D & ball_pos,
                                     const Vector2D & my_pos,
                                     const ServerParam & SP );
    bool isGoalieBallChaseSituation();
    bool doGoalieSlideChase( PlayerAgent * agent );
};

} // namespace lisan_al_gaib::agent::iso
#endif
